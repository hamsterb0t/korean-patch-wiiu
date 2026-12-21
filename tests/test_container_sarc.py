"""Archive rewriting without oead: SARC (build_pack.repack, container.put/put_many), OMA, SA01 and the
zlib wrappers on synthetic archives, fixed-seed property tests and malformed input. The SARCs come from
tests/sarcfix.py; when oead is installed it must read them the same way (and container must read oead's).
Run: python -I -m unittest discover -s tests"""
import random
import struct
import sys
import unittest
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
sys.path.insert(0, str(Path(__file__).resolve().parent))
import build_pack  # noqa: E402
import container  # noqa: E402
from sarcfix import HAVE_OEAD, NEED_OEAD, make_sarc, oead, sarc_hash  # noqa: E402
from test_apps import Sa01Test  # noqa: E402
from test_images import make_oma  # noqa: E402


def contents(raw: bytes) -> dict:
    return {k: container.get(raw, [k]) for k in container.members(raw)}


def own_align(off: int) -> int:
    a = 1
    while a < 0x2000 and off % (a * 2) == 0:
        a *= 2
    return a


def rand_files(rnd: random.Random, n: int, maxlen: int = 400) -> dict:
    return {f"d{i}/f{rnd.randrange(1000)}.bin": bytes(rnd.randrange(256) for _ in range(rnd.randrange(0, maxlen)))
            for i in range(n)}


class SarcFixture(unittest.TestCase):
    def test_hash(self):
        self.assertEqual(sarc_hash(""), 0)
        self.assertEqual(sarc_hash("a"), 0x61)
        self.assertEqual(sarc_hash("ab"), 0x61 * 0x65 + 0x62)

    def test_members_read_back(self):
        rnd = random.Random(1)
        for be in (True, False):
            for _ in range(40):
                files = rand_files(rnd, rnd.randrange(1, 6))
                raw = make_sarc(files, align=rnd.choice([4, 0x20, 0x80, 0x2000]), big_endian=be)
                self.assertEqual(contents(raw), files)
                self.assertEqual(struct.unpack((">" if be else "<") + "I", raw[8:12])[0], len(raw))

    @unittest.skipUnless(HAVE_OEAD, NEED_OEAD)
    def test_oead_agrees(self):
        rnd = random.Random(2)
        for _ in range(20):
            files = rand_files(rnd, rnd.randrange(1, 6))
            mine = make_sarc(files)
            self.assertEqual({f.name: bytes(f.data) for f in oead.Sarc(mine).get_files()}, files)
            w = oead.SarcWriter(oead.Endianness.Big)
            for k, v in files.items():
                w.files[k] = v
            self.assertEqual(contents(bytes(w.write()[1])), files)


class Repack(unittest.TestCase):
    def test_unchanged_is_identical(self):
        raw = make_sarc({"a.bin": b"A" * 10, "b.bin": b"", "c.bin": b"C" * 0x100})
        self.assertEqual(build_pack.repack(raw, {}), raw)
        self.assertEqual(container.put(raw, ["c.bin"], b"C" * 0x100), raw)
        self.assertEqual(container.put_many(raw, []), raw)

    def test_property_replace_one(self):
        """random archives and a random new size: every member reads back, the header size is the file size,
        every member keeps the alignment its original offset had (textures stay aligned)"""
        rnd = random.Random(20261212)
        for i in range(150):
            files = rand_files(rnd, rnd.randrange(1, 6))
            raw = make_sarc(files, align=rnd.choice([4, 0x80, 0x2000]))
            before = container.sarc_members(raw)
            k = rnd.choice(list(files))
            new = bytes(rnd.randrange(256) for _ in range(rnd.randrange(0, 600)))
            out = build_pack.repack(raw, {k: new})
            want = dict(files, **{k: new})
            self.assertEqual(contents(out), want, i)
            self.assertEqual(struct.unpack(">I", out[8:12])[0], len(out))
            for name, (off, _) in container.sarc_members(out).items():
                self.assertEqual(off % own_align(before[name][0]), 0, (i, name))
            self.assertEqual(out[:8], raw[:8])                                # magic, header size, BOM
            self.assertEqual(contents(container.put(raw, [k], new)), want, i)

    def test_put_many_two_levels(self):
        rnd = random.Random(4)
        for i in range(40):
            inner_files = rand_files(rnd, 3, 200)
            inner = make_sarc(inner_files)
            wrapped = zlib.compress(inner) if i % 2 else struct.pack(">I", len(inner)) + zlib.compress(inner)
            outer_files = {"x.arc": wrapped, "y.bin": b"Y" * rnd.randrange(1, 50)}
            outer = make_sarc(outer_files)
            ks = rnd.sample(list(inner_files), 2)
            items = [(["x.arc", k], bytes([i]) * rnd.randrange(0, 300)) for k in ks] + [(["y.bin"], b"new")]
            out = container.put_many(outer, items)
            self.assertEqual(container.get(out, ["y.bin"]), b"new")
            got = {k: container.get(out, ["x.arc", k]) for k in inner_files}
            self.assertEqual(got, dict(inner_files, **{c[1]: d for c, d in items[:2]}), i)
            kind = container.unwrap(container.get(out, ["x.arc"]))[0]
            self.assertEqual(kind, "zlib" if i % 2 else "szlib")             # wrapper form kept

    def test_zlib_trailing_bytes_kept(self):
        inner = make_sarc({"t.bin": b"T" * 32})
        arc = zlib.compress(inner) + b"\0\0PAD!"
        outer = make_sarc({"a.arc": arc})
        out = container.put(outer, ["a.arc", "t.bin"], b"U" * 40)
        self.assertTrue(container.get(out, ["a.arc"]).endswith(b"\0\0PAD!"))
        self.assertEqual(container.get(out, ["a.arc", "t.bin"]), b"U" * 40)


class OmaSa01(unittest.TestCase):
    def test_oma_property(self):
        rnd = random.Random(8)
        for i in range(60):
            files = {f"m{j}/x.bin": bytes(rnd.randrange(1, 256) for _ in range(rnd.randrange(1, 3000)))
                     for j in range(rnd.randrange(1, 4))}
            oma = make_oma(files)
            k = rnd.choice(list(files))
            new = bytes(rnd.randrange(256) for _ in range(rnd.randrange(1, 9000)))
            out = container.put(oma, [k], new)
            self.assertEqual(contents(out), dict(files, **{k: new}), i)
            self.assertEqual(len(out) % 0x40, 0)
            self.assertIsNotNone(container._oma_footer(out))
            self.assertEqual(container.put(out, [k], new), out)

    def test_sa01_property(self):
        mk = Sa01Test().make
        rnd = random.Random(9)
        for i in range(60):
            fl = [(f"a{j}.bin", bytes([65 + j]) * rnd.randrange(1, 0x3000)) for j in range(rnd.randrange(1, 4))]
            d = mk(fl, align=0x2000, base=0x100)
            self.assertEqual(container.sa01_repack(d, {}), d)
            k = rnd.choice(fl)[0]
            new = b"Z" * rnd.randrange(1, 0x5000)
            out = container.put(d, [k], new)
            self.assertEqual(contents(out), {n: (new if n == k else v) for n, v in fl}, i)
            for _, (off, _) in container.sa01_members(out).items():
                self.assertEqual((off - 0x100) % 0x2000, 0)


class Malformed(unittest.TestCase):
    def test_errors(self):
        raw = make_sarc({"a.bin": b"A"})
        with self.assertRaises(KeyError):
            container.get(raw, ["missing.bin"])
        with self.assertRaises(ValueError):
            container.members(b"JUNKJUNKJUNK")
        with self.assertRaises(ValueError):
            container.put_many(raw, [([], b"whole"), (["a.bin"], b"B")])
        self.assertEqual(container.put_many(raw, [([], b"whole")]), b"whole")
        self.assertEqual(container.put(raw, [], b"whole"), b"whole")

    def test_szlib_size_mismatch_is_not_unwrapped(self):
        body = zlib.compress(b"hello")
        self.assertEqual(container.unwrap(struct.pack(">I", 5) + body)[:2], ("szlib", b"hello"))
        self.assertIsNone(container.unwrap(struct.pack(">I", 6) + body))

    def test_lh_lookalike_falls_through(self):
        """bytes that pass lh.looks_like but do not decode are not taken for LH"""
        raw = make_sarc({"a.bin": b"A" * 64})
        fake = bytes([0x40, 0x10, 0, 0, 1, 0]) + bytes(26)
        self.assertIsNone(container.unwrap(fake))
        self.assertEqual(contents(raw), {"a.bin": b"A" * 64})


if __name__ == "__main__":
    unittest.main()
