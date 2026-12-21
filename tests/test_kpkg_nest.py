"""Nested compressed parts (tools/kpkg_nest.py), the KDF2 diff (tools/kpkg_diff.py) and the builder's
fatal check for whole Nintendo members in ADD data. Synthetic data only.
Run: python -I -m unittest discover -s tests"""
import hashlib
import random
import struct
import sys
import tempfile
import unittest
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
sys.path.insert(0, str(Path(__file__).resolve().parent))
import kpkg  # noqa: E402
import kpkg_diff as kd  # noqa: E402
import kpkg_nest as kn  # noqa: E402
import kpkg_wrap as kw  # noqa: E402
import lh  # noqa: E402
from sarcfix import make_sarc  # noqa: E402
from test_kpkg import World, run, put  # noqa: E402


def sha1(b: bytes) -> str:
    return hashlib.sha1(b).hexdigest()


def gen(n: int, seed: int, kind: int) -> bytes:
    """same generator as engine/tests/test_nested.c"""
    x, out = seed, bytearray()
    for i in range(n):
        x = (x * 1103515245 + 12345) & 0x7FFFFFFF
        out.append(b"abcdefgh \n"[(x >> 16) % 10] if kind == 0 else
                   ((x >> 16) & 0xFF if (i % 64 < 8 or i < 48) else out[i - 48]))
    return bytes(out)


def text(rnd: random.Random, n: int) -> bytes:
    words = [b"Wii", b"U", b"menu", b"settings", b"system", b"data", b"\x00\x41", b"user"]
    out = bytearray()
    while len(out) < n:
        out += rnd.choice(words) + b" "
    return bytes(out[:n])


class GoldenTest(unittest.TestCase):
    """the encoders the console engine must match (same constants in engine/tests/test_nested.c)"""
    V = [(1, 1, 0, "1bfab2fa8d2a0163eba9f3541590ee2a3854b417", "2bf507c97643244b8fb02ad9c99a03e80b0eee82",
          "489a3f999e57c084d8650d68a26690fcd4bb0477", "2b4ae236b4083a608752fc4a3a106c61e0019ee5"),
         (100, 2, 0, "d2af20d628fcd347a6dda23b14f9d4bb229f2e47", "aaec644f8fcf32fece505c72cb6fc5f3c2895721",
          "3a8a5b9abaa7a3da207afb506be75ed83332ab59", "724b6f5a2b18828c299716234afa722ab190eac5"),
         (5000, 3, 0, "b98c6307702a933579d427e651e2c77f48d49285", "656f0cb1ce2c846516fbbd8d345ea83adb096212",
          "6fa596eaafba01a7105270916f4cc72375b9d4c9", "9c4af2690c0ce3bfc9520f70bfd14c26c1020d31"),
         (70000, 4, 1, "f676c63ca2e04dfa4b55c8b5663b1101eb6c998e", "7adb57c7fcb1fee8856e8a4593b928f829cd225e",
          "d2db9a3d906f22f58b564cd12be350f9d90f801a", "627bdff611c62c00954d288d54d538d43767e17e")]

    def test_vectors(self):
        for n, seed, kind, y, h, z6, z9 in self.V:
            g = gen(n, seed, kind)
            self.assertEqual(sha1(kw.yaz0_compress_kp(g, 0x80)), y)
            self.assertEqual(sha1(lh.compress(g)), h)
            self.assertEqual(sha1(zlib.compress(g, 6)), z6)
            self.assertEqual(sha1(zlib.compress(g, 9)), z9)
            self.assertEqual(kw.yaz0_decompress(kw.yaz0_compress_kp(g, 0x80)), g)

    def test_yaz0_kp_round_trip(self):
        rnd = random.Random(3)
        for data in [b"", b"a", bytes(20000), text(rnd, 30000), rnd.randbytes(3000), b"ab" * 5000]:
            c = kw.yaz0_compress_kp(data, 0x2000)
            self.assertEqual(struct.unpack(">II", c[4:12]), (len(data), 0x2000))
            self.assertEqual(kw.yaz0_decompress(c), data)


def bfma_like(rnd: random.Random, change: bool, level: int = 6):
    """a manual-like archive: SARC of zlib .arc members, each a SARC of text and 'jpeg' members"""
    jpg = [rnd.randbytes(6000) for _ in range(3)]
    tx = [text(rnd, 3000) for _ in range(3)]
    o_arcs = {f"g{i}.arc": zlib.compress(make_sarc({"a.txt": tx[i], "b.jpg": jpg[i]}), 9) for i in range(3)}
    r_arcs = dict(o_arcs)
    if change:
        r_arcs["g1.arc"] = zlib.compress(make_sarc({"a.txt": "한국어".encode("utf-16-be") * 50 + tx[1][:2000],
                                                    "b.jpg": jpg[1]}), level)
    return make_sarc(o_arcs), make_sarc(r_arcs), jpg[1]


class NestTest(unittest.TestCase):
    def test_find(self):
        rnd = random.Random(1)
        inner = make_sarc({"m.msbt": text(rnd, 2000)})
        oma_body = zlib.compress(inner, 6)
        oma_pad = bytes(-(len(oma_body) + 8) % 0x40)
        foot = bytearray(0x40)
        struct.pack_into("<I", foot, 0x34, len(oma_body) + len(oma_pad) + 8)
        oma = oma_body + oma_pad + struct.pack("<II", len(oma_body), len(inner)) + bytes(foot)
        data = make_sarc({"x.szs": kw.yaz0_compress_kp(inner, 0x80), "y.szs": kw.yaz0_compress(inner, 0x80),
                          "z.zlb": struct.pack(">I", len(inner)) + zlib.compress(inner, 9),
                          "w.lh": lh.compress(inner), "v.oma": oma, "plain.bin": text(rnd, 500)})
        got = {s.label: s for s in kn.find(data)}
        self.assertEqual(sorted(got), ["v.oma", "w.lh", "x.szs", "y.szs", "z.zlb"])
        self.assertEqual([(got[k].kind, got[k].exact) for k in sorted(got)],
                         [("zlib", True), ("lh", True), ("yaz0", True), ("yaz0", False), ("zlib", True)])
        self.assertEqual(got["z.zlb"].arg, 9)
        self.assertEqual(got["x.szs"].arg, 0x80)
        for s in got.values():
            self.assertEqual(s.plain, inner)
            self.assertEqual(sha1(data[s.start:s.end]), s.packed)
        self.assertEqual(kn.find(kw.yaz0_compress_kp(inner, 0)), [])      # a whole-file Yaz0 is the wrap

    def test_kdf2_copies_unchanged_members(self):
        rnd = random.Random(2)
        orig, res, jpg = bfma_like(rnd, True)
        so, sr = kn.find(orig), kn.find(res)
        op = {s.packed for s in kn.walk(so)}
        d1 = kd.make_diff(res, [orig])
        d2 = kd.make_diff_nested(res, [orig], so, sr, lambda s: s.packed not in op and s.exact)
        self.assertEqual(d2[:4], b"KDF2")
        self.assertEqual(kd.apply_diff(d2, [orig]), res)
        st1, st2 = kd.stats(d1), kd.stats(d2)
        self.assertGreater(st1["add_bytes"], 6000)                # KDF1 carries the re-compressed .arc
        self.assertLess(st2["add_bytes"], 400)                    # KDF2: only the changed text
        self.assertEqual(st2["groups"], 1)                        # the one changed part
        self.assertLess(st2["derived"], 3)                         # parts no COPY uses are left out
        self.assertNotIn(jpg[:64], d2)                            # the unchanged member is not in the diff
        for _t, data in kd.add_runs(d2, 1):
            self.assertNotIn(jpg[:32], data)

    def test_kdf2_errors(self):
        rnd = random.Random(4)
        orig, res, _ = bfma_like(rnd, True)
        so, sr = kn.find(orig), kn.find(res)
        op = {s.packed for s in kn.walk(so)}
        d = kd.make_diff_nested(res, [orig], so, sr, lambda s: s.packed not in op and s.exact)
        with self.assertRaises(kd.KdfError):
            kd.apply_diff(d, [orig, orig])                         # source count
        with self.assertRaises(kd.KdfError):
            kd.apply_diff(d[:-1] + bytes([d[-1] ^ 1]), [orig])     # sha1
        with self.assertRaises(kd.KdfError):
            kd.apply_diff(d, [orig[:-100]])                        # derived part outside the source
        bad = b"KDF1" + d[4:]
        with self.assertRaises(kd.KdfError):
            list(kd.iter_ops(bad))                                 # GROUP / derived list in a KDF1 diff
        derived, p = kd.parse_derived(d)
        k, par, off, ln, ps = derived[0]
        hdr = d[:d.index(bytes([k]), 4 + 2)]                       # up to the first derived entry
        for kind, parent, plain in [(9, par, ps), (k, 1, ps), (k, par, ps + 1)]:
            entry = bytes([kind]) + kd.varint(parent) + kd.varint(off) + kd.varint(ln) + kd.varint(plain)
            with self.assertRaises(kd.KdfError):
                kd.apply_diff(hdr + entry + d[p:], [orig])

    def test_group_in_group(self):
        rnd = random.Random(5)
        a = text(rnd, 4000)
        o_in = make_sarc({"t.txt": a, "pic": rnd.randbytes(5000)})
        r_in = make_sarc({"t.txt": a[:1000] + b"KOREAN" + a[1000:], "pic": kn._sarc_members(o_in)[1] and
                          o_in[kn._sarc_members(o_in)[1][1]:kn._sarc_members(o_in)[1][1] + 5000]})
        orig = make_sarc({"pack.szs": kw.yaz0_compress(make_sarc({"m.zlb": zlib.compress(o_in, 9)}), 0x80)})
        res = make_sarc({"pack.szs": kw.yaz0_compress_kp(make_sarc({"m.zlb": zlib.compress(r_in, 6)}), 0x80)})
        so, sr = kn.find(orig), kn.find(res)
        op = {s.packed for s in kn.walk(so)}
        d = kd.make_diff_nested(res, [orig], so, sr, lambda s: s.packed not in op and s.exact)
        self.assertEqual(kd.apply_diff(d, [orig]), res)
        st = kd.stats(d)
        self.assertEqual((st["groups"], st["derived"]), (2, 2))
        self.assertLess(st["add_bytes"], 300)


class BuildCheckTest(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.tmp = Path(self._tmp.name)
        self.w = World(self.tmp)

    def tearDown(self):
        self._tmp.cleanup()

    def test_nested_build_and_verify(self):
        rel = "sys/title/00050010/1004a000/meta/Manual.bfma"
        orig, res, jpg = bfma_like(random.Random(6), True)
        put(self.w.origA, rel, orig)
        put(self.w.distA, rel, res)
        rc, log = run(*self.w.build_args(self.tmp / "pkg"))
        self.assertEqual(rc, 0, log)
        m = kpkg.load_package(self.tmp / "pkg")
        self.assertEqual(m.format, 2)
        self.assertTrue((self.tmp / "pkg" / "manifest.txt").read_text(encoding="utf-8").startswith("KOPATCH 2\n"))
        v = next(f for f in m.files if f.path == rel).variants[0]
        self.assertEqual(v.wrap.kind, "none")
        diff = (self.tmp / "pkg" / v.diff).read_bytes()
        self.assertEqual(diff[:4], b"KDF2")
        self.assertNotIn(jpg[:64], diff)
        rc, log = run("verify", "--pkg", str(self.tmp / "pkg"), "--orig", str(self.w.origA), "--orig", str(self.w.origB),
                      "--result", str(self.w.distA))
        self.assertEqual(rc, 0, log)

    def test_whole_member_in_add_is_fatal(self):
        """a changed part our encoder cannot rebuild carries an unchanged member: no package"""
        rel = "sys/title/00050010/1004a000/meta/Manual.bfma"
        rnd = random.Random(7)
        jpg = rnd.randbytes(6000)
        tx = text(rnd, 3000)
        o_arc = make_sarc({"a.txt": tx, "b.jpg": jpg})
        r_arc = make_sarc({"a.txt": tx[:1000] + "한국어".encode("utf-16-be") + tx[1000:], "b.jpg": jpg})
        c = zlib.compressobj(9, zlib.DEFLATED, 15, 8, zlib.Z_HUFFMAN_ONLY)        # no level of ours gives this
        put(self.w.origA, rel, make_sarc({"g.arc": zlib.compress(o_arc, 9)}))
        put(self.w.distA, rel, make_sarc({"g.arc": c.compress(r_arc) + c.flush()}))
        rc, log = run(*self.w.build_args(self.tmp / "pkg"))
        self.assertEqual(rc, 2, log)
        self.assertIn("whole Nintendo member", log)
        self.assertIn("carried compressed", log)
        self.assertFalse((self.tmp / "pkg" / "manifest.txt").exists())
        self.assertIn("FATAL", (self.tmp / "pkg" / "build-report.txt").read_text(encoding="utf-8"))

    def test_member_of_another_file_is_fatal(self):
        """a result that embeds an unchanged file of the same title (not a COPY source) fails the build"""
        rnd = random.Random(8)
        other = "sys/title/00050010/1004a000/content/other.bin"
        rel = "sys/title/00050010/1004a000/content/new.arc"
        blob = rnd.randbytes(4000)
        put(self.w.origA, other, blob)
        put(self.w.origA, rel, make_sarc({"x": text(rnd, 500)}))
        put(self.w.distA, rel, make_sarc({"x": text(rnd, 500), "copy": blob}))
        rc, log = run(*self.w.build_args(self.tmp / "pkg"))
        self.assertEqual(rc, 2, log)
        self.assertIn("other.bin", log)


if __name__ == "__main__":
    unittest.main()
