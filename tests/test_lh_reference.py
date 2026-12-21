"""lh.compress checked against a separate, deliberately plain LH decoder written from the format notes in
tools/lh.py's docstring (bit by bit, walking the tree table for every symbol; it shares no code with
lh.decompress). Fixed seeds, synthetic data only, no oead.  Run: python -I -m unittest discover -s tests"""
import random
import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import lh  # noqa: E402


def ref_decompress(raw: bytes) -> bytes:
    pos = 0  # bit position

    def bit() -> int:
        nonlocal pos
        b = (raw[pos >> 3] >> (7 - (pos & 7))) & 1      # IndexError if the stream runs out
        pos += 1
        return b

    def bits(k: int) -> int:
        v = 0
        for _ in range(k):
            v = v * 2 + bit()
        return v

    def table(start: int, w: int, head: int):
        n = int.from_bytes(raw[start:start + head], "little")
        size = (n + 1) * 4
        nonlocal pos
        pos = (start + head) * 8
        nodes = [None] + [bits(w) for _ in range((size - head) * 8 // w)]
        return nodes, start + size

    def symbol(nodes: list, w: int) -> int:
        i = 1
        for _ in range(64):
            node = nodes[i]
            b = bit()
            child = (i & ~1) + 2 * (node & ((1 << (w - 2)) - 1)) + 2 + b
            if node & (1 << (w - 1 - b)):           # bit w-1: left is a leaf, bit w-2: right is a leaf
                return nodes[child]
            i = child
        raise ValueError("code too long")

    header = struct.unpack_from("<I", raw, 0)[0]
    assert header & 0xFF == 0x40
    size = header >> 8
    ta, p = table(4, 9, 2)
    tb, p = table(p, 5, 1)
    pos = p * 8
    out = bytearray()
    while len(out) < size:
        s = symbol(ta, 9)
        if s < 0x100:
            out.append(s)
            continue
        length = s - 0x100 + 3
        n = symbol(tb, 5)
        dist = n if n < 2 else (1 << (n - 1)) | bits(n - 1)
        for _ in range(length):
            out.append(out[len(out) - dist - 1])
    assert len(out) == size, "copy past the plain size"
    return bytes(out)


def samples():
    rnd = random.Random(20261212)
    yield b"A"
    yield b"AB"
    yield bytes(300)
    yield b"abc" * 1000
    yield bytes(rnd.randrange(256) for _ in range(2000))
    yield bytes(rnd.randrange(4) for _ in range(5000))                          # skewed: long codes
    words = [b"SARC", b"FLYT", b"txt1", b"\x00\x00\x00\x01", b"N_Root", b"timg/"]
    yield b"".join(rnd.choice(words) + bytes([rnd.randrange(256)]) for _ in range(3000))
    far = bytes(rnd.randrange(256) for _ in range(500))
    yield far + bytes(rnd.randrange(256) for _ in range(32000)) + far           # distance just under the 32 KiB window
    fib = bytearray()                                                           # Fibonacci-like counts: deep tree
    a, b = 1, 1
    for sym in range(22):
        fib += bytes([sym * 11]) * a
        a, b = b, a + b
    rnd.shuffle(fib)
    yield bytes(fib)
    for _ in range(30):
        n = rnd.randrange(1, 1500)
        alpha = rnd.randrange(1, 257)
        yield bytes(rnd.randrange(alpha) for _ in range(n))


class LHReference(unittest.TestCase):
    def test_compress_matches_reference_decoder(self):
        for i, data in enumerate(samples()):
            c = lh.compress(data)
            self.assertEqual(ref_decompress(c), data, i)
            self.assertEqual(lh.decompress(c), data, i)
            self.assertTrue(lh.looks_like(c), i)

    def test_frozen_vector(self):
        """the vector test_lh_gtx freezes decodes with the reference decoder too"""
        vec = bytes.fromhex("400d0000030000602026231c1b0058308000000000c00400e3580000")
        self.assertEqual(ref_decompress(vec), b"abcabcabcabcX")

    def test_size_limits(self):
        with self.assertRaises(lh.LHError):
            lh.compress(b"")
        with self.assertRaises(lh.LHError):
            lh.decompress(b"\x40\x00\x00\x00" + bytes(12))          # size 0 (extended header) refused
        with self.assertRaises(lh.LHError):
            lh.plain_size(b"\x10\x05\x00\x00" + bytes(4))           # other compression type


if __name__ == "__main__":
    unittest.main()
