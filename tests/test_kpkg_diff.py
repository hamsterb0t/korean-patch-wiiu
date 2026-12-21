"""Synthetic tests for the KDF1 diff (tools/kpkg_diff.py) — no Nintendo data.
Run: python -I -m unittest discover -s tests"""
import hashlib
import random
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import kpkg_diff as kd  # noqa: E402


def raw_diff(target_size: int, n_src: int, ops: bytes, result: bytes, tail: bytes = b"") -> bytes:
    return (b"KDF1" + kd.varint(target_size) + kd.varint(n_src) + ops + b"\x00"
            + hashlib.sha1(result).digest() + tail)


class VarintTest(unittest.TestCase):
    def test_edge_values(self):
        for v, enc in [(0, "00"), (1, "01"), (0x7F, "7f"), (0x80, "8001"), (0x3FFF, "ff7f"), (0x4000, "808001"),
                       (0x0FFFFFFF, "ffffff7f"), (0x10000000, "8080808001"), (0xFFFFFFFF, "ffffffff0f")]:
            self.assertEqual(kd.varint(v).hex(), enc)
            self.assertEqual(kd.get_varint(bytes.fromhex(enc) + b"\xaa", 0), (v, len(enc) // 2))

    def test_out_of_range(self):
        with self.assertRaises(kd.KdfError):
            kd.varint(0x100000000)
        with self.assertRaises(kd.KdfError):
            kd.varint(-1)

    def test_bad_reads(self):
        for enc in ["", "80", "ffffffff", "ffffffff10", "ffffffff7f", "8080808080", "808080808001"]:
            with self.assertRaises(kd.KdfError, msg=enc):
                kd.get_varint(bytes.fromhex(enc), 0)

    def test_overlong_accepted(self):
        self.assertEqual(kd.get_varint(bytes.fromhex("8000"), 0), (0, 2))


class RoundTripTest(unittest.TestCase):
    def rt(self, target: bytes, sources: list, block: int = 16) -> dict:
        d = kd.make_diff(target, sources, block)
        self.assertEqual(kd.apply_diff(d, sources), target)
        st = kd.stats(d)
        self.assertEqual(st["copy_bytes"] + st["add_bytes"] + st["fill_bytes"], len(target))
        self.assertEqual(st["source_count"], len(sources))
        return st

    def test_random(self):
        rnd = random.Random(1)
        for n in (0, 1, 7, 8, 15, 16, 17, 100, 5000):
            self.rt(rnd.randbytes(n), [rnd.randbytes(rnd.randrange(0, 300))])

    def test_empty_target(self):
        d = kd.make_diff(b"", [b"abc"])
        self.assertEqual(d, b"KDF1\x00\x01\x00" + hashlib.sha1(b"").digest())
        self.assertEqual(kd.apply_diff(d, [b"abc"]), b"")

    def test_empty_source(self):
        st = self.rt(b"hello world" * 10, [b""])
        self.assertEqual(st["copy_bytes"], 0)

    def test_identical(self):
        src = random.Random(2).randbytes(100000)
        st = self.rt(src, [src])
        self.assertEqual((st["copy_ops"], st["add_bytes"]), (1, 0))

    def test_edits_shift(self):
        rnd = random.Random(3)
        src = rnd.randbytes(200000)
        t = bytearray(src)
        for _ in range(60):
            pos = rnd.randrange(len(t))
            k = rnd.randrange(3)
            if k == 0:
                t[pos:pos + 10] = rnd.randbytes(10)            # same-length edit
            elif k == 1:
                t[pos:pos] = rnd.randbytes(rnd.randrange(1, 50))  # insert
            else:
                del t[pos:pos + rnd.randrange(1, 50)]          # delete
        st = self.rt(bytes(t), [src])
        self.assertLess(st["add_bytes"], 60 * 60)
        self.assertGreater(st["copy_bytes"], 190000)

    def test_small_edits_between_short_matches(self):
        # 1-byte edits every 12 bytes: only the continuation finds these short matches
        rnd = random.Random(4)
        src = rnd.randbytes(12000)
        t = bytearray(src)
        for p in range(5, len(t), 12):
            t[p] ^= 0xFF
        st = self.rt(bytes(t), [src])
        self.assertLess(st["add_bytes"], len(t) // 2)

    def test_multi_source(self):
        rnd = random.Random(5)
        a, b, c = rnd.randbytes(30000), rnd.randbytes(30000), rnd.randbytes(5000)
        target = b[1000:9000] + a[:20000] + c + b[20000:] + a[25000:26000]
        st = self.rt(target, [a, b])
        self.assertEqual(st["add_bytes"], len(c))
        self.assertGreater(st["copy_bytes_by_source"][1], 0)
        self.assertGreater(st["copy_bytes_by_source"][0], 0)

    def test_fill(self):
        rnd = random.Random(6)
        src = rnd.randbytes(5000)
        target = src[:2000] + b"\xff" * 1000 + rnd.randbytes(30) + b"\x00" * 40 + src[2000:] + b"\x07" * 17
        st = self.rt(target, [src])
        self.assertEqual(st["fill_bytes"], 1000 + 40 + 17)
        self.assertEqual(st["add_bytes"], 30)

    def test_fill_past_source_run(self):
        # the source has a short zero run; the target's long run must become one FILL, not many COPYs
        rnd = random.Random(7)
        src = rnd.randbytes(1000) + bytes(64) + rnd.randbytes(1000)
        target = src[:1000] + bytes(100000) + src[1064:]
        st = self.rt(target, [src])
        self.assertEqual(st["fill_ops"], 1)
        self.assertLess(st["diff_size"], 100)

    def test_short_runs_stay_add(self):
        st = self.rt(b"ab" + b"\x00" * 15 + b"cd", [b""])
        self.assertEqual((st["fill_bytes"], st["add_ops"]), (0, 1))

    def test_index_hit_at_source_start(self):
        # the only match is at source offset 0, found through the index (not the continuation)
        rnd = random.Random(11)
        src = rnd.randbytes(64) + rnd.randbytes(2000)
        target = rnd.randbytes(500) + src[:64] + rnd.randbytes(500)
        st = self.rt(target, [src])
        self.assertEqual(st["copy_bytes"], 64)

    def test_repetitive(self):
        src = b"abcdefgh" * 5000
        target = b"abcdefgh" * 3000 + b"XYZ" + b"abcdefgh" * 3000
        st = self.rt(target, [src])
        self.assertEqual(st["add_bytes"], 3)

    def test_blocks(self):
        rnd = random.Random(8)
        src = rnd.randbytes(20000)
        t = src[:5000] + rnd.randbytes(100) + src[5003:]
        for block in (8, 16, 32, 64):
            self.rt(t, [src], block)
        with self.assertRaises(ValueError):
            kd.make_diff(t, [src], 4)

    def test_deterministic(self):
        rnd = random.Random(9)
        src = rnd.randbytes(50000)
        t = src[100:30000] + rnd.randbytes(200) + src[:100]
        self.assertEqual(kd.make_diff(t, [src]), kd.make_diff(t, [src]))

    def test_add_runs(self):
        rnd = random.Random(10)
        src = rnd.randbytes(3000)
        new = rnd.randbytes(100)
        d = kd.make_diff(src[:1000] + new + src[1000:], [src])
        self.assertEqual(list(kd.add_runs(d, 64)), [(1000, new)])
        self.assertEqual(list(kd.add_runs(d, 101)), [])


class MalformedTest(unittest.TestCase):
    SRC = [b"0123456789abcdef"]

    def bad(self, diff: bytes, sources=None):
        with self.assertRaises(kd.KdfError):
            kd.apply_diff(diff, self.SRC if sources is None else sources)

    def test_good_handwritten(self):
        ops = b"\x01\x00\x02\x04" + b"\x02\x02XY" + b"\x03\x03Z"
        d = raw_diff(9, 1, ops, b"2345XYZZZ")
        self.assertEqual(kd.apply_diff(d, self.SRC), b"2345XYZZZ")

    def test_magic(self):
        self.bad(b"KDF2" + raw_diff(0, 1, b"", b"")[4:])

    def test_truncated(self):
        d = raw_diff(9, 1, b"\x01\x00\x02\x04\x02\x02XY\x03\x03Z", b"2345XYZZZ")
        for n in range(len(d)):
            self.bad(d[:n])

    def test_bad_src_index(self):
        self.bad(raw_diff(4, 1, b"\x01\x01\x00\x04", b"0123"))
        self.bad(raw_diff(4, 2, b"\x01\x00\x00\x04", b"0123"))          # source_count != sources given
        self.bad(raw_diff(0, 0, b"", b""))                              # source_count 0

    def test_overrun(self):
        self.bad(raw_diff(4, 1, b"\x01\x00\x0e\x04", b"ef\x00\x00"))     # COPY past the source
        self.bad(raw_diff(2, 1, b"\x02\x03abc", b"abc"))                 # longer than target_size
        self.bad(raw_diff(2, 1, b"\x03\x03a", b"aaa"))
        self.bad(raw_diff(5, 1, b"\x02\x10ab", b"ab"))                   # ADD past the end of the diff

    def test_short_result(self):
        self.bad(raw_diff(5, 1, b"\x02\x02ab", b"ab"))

    def test_zero_length(self):
        self.bad(raw_diff(0, 1, b"\x02\x00", b""))
        self.bad(raw_diff(0, 1, b"\x01\x00\x00\x00", b""))
        self.bad(raw_diff(0, 1, b"\x03\x00a", b""))

    def test_unknown_op(self):
        self.bad(raw_diff(1, 1, b"\x04\x01a", b"a"))

    def test_trailing_bytes(self):
        self.bad(raw_diff(2, 1, b"\x02\x02ab", b"ab", tail=b"\x00"))

    def test_bad_sha1(self):
        self.bad(raw_diff(2, 1, b"\x02\x02ab", b"ac"))

    def test_missing_end(self):
        self.bad(b"KDF1\x02\x01\x02\x02ab")


if __name__ == "__main__":
    unittest.main()
