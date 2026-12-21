"""Synthetic tests for the package wrappers (tools/kpkg_wrap.py: Yaz0, zlib, size+zlib, bfttf) — no
Nintendo data; every compressed stream is made at test time. Run: python -I -m unittest discover -s tests"""
import random
import struct
import sys
import unittest
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import kpkg_wrap as kw  # noqa: E402
import lh  # noqa: E402

KEY = 0x5A3C9617          # made-up test key


def words_data(seed: int, n: int) -> bytes:
    rnd = random.Random(seed)
    words = [rnd.randbytes(rnd.randrange(2, 10)) for _ in range(50)]
    return b"".join(rnd.choice(words) for _ in range(n))


def yaz0_refs(stream: bytes) -> tuple[int, int]:
    """(back-references, longest) in a Yaz0 stream — to check the compressor really uses them"""
    size = struct.unpack_from(">I", stream, 4)[0]
    p, done, refs, longest = 16, 0, 0, 0
    while done < size:
        code = stream[p]
        p += 1
        for bit in range(7, -1, -1):
            if done >= size:
                break
            if code >> bit & 1:
                p += 1
                done += 1
            else:
                n = stream[p] >> 4
                ln = n + 2 if n else stream[p + 2] + 0x12
                p += 2 if n else 3
                done += ln
                refs += 1
                longest = max(longest, ln)
    return refs, longest


class Yaz0Test(unittest.TestCase):
    def rt(self, data: bytes, align: int = 0) -> bytes:
        c = kw.yaz0_compress(data, align)
        self.assertEqual(c[:4], b"Yaz0")
        self.assertEqual(struct.unpack_from(">III", c, 4), (len(data), align, 0))
        self.assertEqual(kw.yaz0_decompress(c), data)
        return c

    def test_empty_and_tiny(self):
        for d in (b"", b"a", b"ab", b"abc", b"abcd"):
            self.rt(d)

    def test_random_incompressible(self):
        self.rt(random.Random(1).randbytes(5000))

    def test_text_uses_back_references(self):
        d = words_data(2, 20000)
        c = self.rt(d, 0x80)
        refs, _ = yaz0_refs(c)
        self.assertGreater(refs, 1000)
        self.assertLess(len(c), len(d) // 2)

    def test_long_runs_max_length(self):
        d = bytes(10000) + b"\x01" * 300 + b"ab" * 1000
        c = self.rt(d)
        _, longest = yaz0_refs(c)
        self.assertEqual(longest, 0x111)

    def test_lengths_around_form_switch(self):
        # 2-byte form up to 0x11, 3-byte form from 0x12
        for n in (3, 4, 0x11, 0x12, 0x13, 0x110, 0x111, 0x112, 0x200):
            self.rt(b"xyz" + bytes(n) + b"q" + random.Random(n).randbytes(20) + bytes(n))

    def test_window_limit(self):
        rnd = random.Random(3)
        block = rnd.randbytes(64)
        self.rt(block + rnd.randbytes(5000) + block)          # repeat farther than 4096: still valid

    def test_handwritten_stream(self):
        # 'abc' literals, copy dist 3 len 6 (2-byte form), copy dist 1 len 20 (3-byte form), literal 'Z'
        stream = bytes([0b11100100]) + b"abc" + bytes([0x40, 0x02]) + bytes([0x00, 0x00, 20 - 0x12]) + b"Z"
        raw = b"Yaz0" + struct.pack(">III", 30, 0, 0) + stream
        self.assertEqual(kw.yaz0_decompress(raw), b"abcabcabc" + b"c" * 20 + b"Z")

    def test_handwritten_all_literals_fast_path(self):
        raw = b"Yaz0" + struct.pack(">III", 10, 0, 0) + b"\xff" + b"01234567" + b"\xc0" + b"89" + b"\x00" * 4
        self.assertEqual(kw.yaz0_decompress(raw), b"0123456789")

    def test_bad_streams(self):
        good = kw.yaz0_compress(words_data(4, 500))
        for bad in (b"Yaz1" + good[4:], good[:10], good[:len(good) // 2],
                    b"Yaz0" + struct.pack(">III", 5, 0, 0) + bytes([0x00, 0x10, 0x00]),       # ref before start
                    b"Yaz0" + struct.pack(">III", 4, 0, 0) + bytes([0x80]) + b"a" + bytes([0x40, 0x00])):  # past size
            with self.assertRaises(kw.WrapError):
                kw.yaz0_decompress(bad)


class ZlibBfttfTest(unittest.TestCase):
    def test_zlib(self):
        d = words_data(5, 3000)
        for lv in (0, 1, 6, 9):
            raw = zlib.compress(d, lv)
            w = kw.detect(raw)
            self.assertEqual(w.kind, "zlib")
            self.assertIsNone(w.warning)
            self.assertEqual(zlib.compress(d, w.arg), raw)     # level that reproduces the stream
            self.assertEqual(kw.unwrap(raw, w), d)
            self.assertEqual(kw.unwrap(kw.rewrap(d, w), w), d)

    def test_szlib(self):
        d = words_data(6, 3000)
        raw = struct.pack(">I", len(d)) + zlib.compress(d, 9)
        w = kw.detect(raw)
        self.assertEqual((w.kind, w.arg), ("szlib", 9))
        self.assertEqual(kw.unwrap(raw, w), d)
        self.assertEqual(kw.rewrap(d, w), raw)
        with self.assertRaises(kw.WrapError):
            kw.unwrap(struct.pack(">I", len(d) + 1) + raw[4:], w)

    def test_zlib_trailing_and_size_mismatch_fall_back(self):
        d = words_data(7, 500)
        w = kw.detect(zlib.compress(d) + b"\x00" * 4)
        self.assertEqual(w.kind, "none")
        self.assertIn("after the zlib stream", w.warning)
        w = kw.detect(struct.pack(">I", 3) + zlib.compress(d))
        self.assertEqual(w.kind, "none")
        self.assertIsNotNone(w.warning)
        with self.assertRaises(kw.WrapError):
            kw.unwrap(zlib.compress(d) + b"x", kw.Wrap("zlib", 6))

    def test_bfttf(self):
        ttf = b"\x00\x01\x00\x00" + random.Random(8).randbytes(1001)     # length not a multiple of 4
        raw = kw.bfttf_encrypt(ttf, KEY, 0x1A2B3C4D)
        self.assertEqual(struct.unpack_from(">II", raw), (0x1A2B3C4D ^ KEY, len(ttf) ^ KEY))
        self.assertEqual(raw[8:12], bytes(a ^ b for a, b in zip(ttf[:4], KEY.to_bytes(4, "big"))))
        self.assertEqual(raw[-1], ttf[-1] ^ KEY.to_bytes(4, "big")[0])   # tail: the key's first byte
        w = kw.detect(raw, "Font.bfttf", KEY)
        self.assertEqual(w.text(), "bfttf 1a2b3c4d")
        self.assertEqual(kw.unwrap(raw, w, KEY), ttf)
        self.assertEqual(kw.rewrap(ttf, w, KEY), raw)
        with self.assertRaises(kw.WrapError):
            kw.detect(raw, "Font.bfttf")                    # no key
        with self.assertRaises(kw.WrapError):
            kw.detect(raw, "Font.bfttf", KEY ^ 1)           # wrong key: size check fails
        with self.assertRaises(kw.WrapError):
            kw.unwrap(raw, kw.Wrap("bfttf", 0x1A2B3C4E), KEY)
        self.assertEqual(kw.bfttf_decrypt(kw.bfttf_encrypt(b"", KEY, 1), KEY), (1, b""))

    def test_key_file(self):
        import tempfile
        with tempfile.TemporaryDirectory() as t:
            p = Path(t) / "k.txt"
            p.write_text("5a3c9617\n")
            self.assertEqual(kw.read_key_file(p), KEY)
            p.write_text("5a3c961")
            with self.assertRaises(kw.WrapError):
                kw.read_key_file(p)


class DetectTest(unittest.TestCase):
    def test_yaz0_any_name(self):
        raw = kw.yaz0_compress(b"SARC" + words_data(9, 500), 0x2000)
        w = kw.detect(raw, "foo.bin")
        self.assertEqual(w.text(), "yaz0 8192")
        with self.assertRaises(kw.WrapError):
            kw.detect(raw[:12], "x.szs")                    # claims Yaz0, header cut
        w = kw.detect(raw[:20], "x.szs")
        with self.assertRaises(kw.WrapError):
            kw.unwrap(raw[:20], w)                          # stream cut

    def test_plain(self):
        for d in (b"", b"SARC" + bytes(100), b"\x78\x00abc", b"\x78\x9c\x00\x00 not zlib"):
            w = kw.detect(d)
            self.assertEqual(w.kind, "none")
        self.assertIsNotNone(kw.detect(b"\x78\x9c\x00\x00 not zlib").warning)
        self.assertIsNone(kw.detect(b"SARC" + bytes(100)).warning)

    def test_lh_is_unknown(self):
        raw = lh.compress(words_data(10, 2000))
        w = kw.detect(raw, "a.arc.lh")
        self.assertEqual(w.kind, "none")
        self.assertIn("LH", w.warning)

    def test_oma_is_unknown(self):
        comp = zlib.compress(words_data(11, 1000))
        pad = -(len(comp) + 8) % 0x40
        foot = bytearray(0x40)
        foot[0x34:0x38] = struct.pack("<I", len(comp) + pad + 8)
        raw = comp + bytes(pad) + struct.pack("<II", len(comp), 1000) + bytes(foot)
        w = kw.detect(raw, "initial.oma")
        self.assertEqual(w.kind, "none")
        self.assertIn("oma", w.warning)

    def test_parse_wrap(self):
        for t in ("none", "yaz0 0", "yaz0 8192", "zlib 0", "szlib 9", "bfttf 0000abcd"):
            self.assertEqual(kw.parse_wrap(t.split()).text(), t)
        for t in ("", "lz 1", "none 0", "yaz0", "yaz0 -1", "yaz0 0x10", "yaz0 4294967296", "zlib 10",
                  "zlib 6 7", "bfttf 123", "bfttf 12345678 9", "bfttf xyzxyzxy"):
            with self.assertRaises(kw.WrapError, msg=t):
                kw.parse_wrap(t.split())


if __name__ == "__main__":
    unittest.main()
