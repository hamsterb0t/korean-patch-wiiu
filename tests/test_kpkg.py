"""End-to-end tests for the package builder (tools/kpkg.py build / verify / info) on synthetic mlc and
CDN trees made at test time — no Nintendo data, no committed binaries, no oead.
Run: python -I -m unittest discover -s tests"""
import contextlib
import io
import random
import shutil
import struct
import sys
import tempfile
import unittest
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import kpkg  # noqa: E402
import kpkg_diff as kd  # noqa: E402
import kpkg_manifest as km  # noqa: E402
import kpkg_wrap as kw  # noqa: E402
import lh  # noqa: E402

MSG_J = "sys/title/00050010/10047000/content/Common/Message/AllMessage.szs"
MSG_U = "sys/title/00050010/10047100/content/Common/Message/AllMessage.szs"
FONT = "sys/title/0005001b/10042400/content/CafeStd.ttf"
FONT_KR = "sys/title/0005001b/10042400/content/CafeKr.ttf"
HBM = "sys/title/00050030/1001000a/content/Common/Package/Hbm.pack"
ZLB = "sys/title/00050010/10047000/content/Common/Data/table.zlb"
CMP = "sys/title/00050010/10047000/content/Common/Data/list.cmp"
SAME = "sys/title/00050010/10047000/content/Common/Data/unchanged.bin"
REPACK = "sys/title/00050010/10047000/content/Common/Data/repacked.szs"
OLD_ONLY = "sys/title/00050010/10047000/content/Common/Data/old_only.bin"


def sarc(seed: int, texts: list[bytes]) -> bytes:
    """SARC-like archive: header, a node table, a random 'layout' blob and UTF-16 strings"""
    rnd = random.Random(seed)
    body = rnd.randbytes(3000) + b"".join(struct.pack(">I", len(t)) + t for t in texts) + rnd.randbytes(2000)
    return b"SARC" + struct.pack(">HHII", 0x14, 0xFEFF, 0x14 + len(body), 0x14) + bytes(4) + body


def texts(seed: int, n: int) -> list[bytes]:
    rnd = random.Random(seed)
    return [rnd.randbytes(rnd.randrange(10, 80)) for _ in range(n)]


def korean(seed: int, base: list[bytes]) -> list[bytes]:
    """'translate' every 3rd string (new random bytes of another length)"""
    rnd = random.Random(seed)
    return [("한국어".encode("utf-16-be") + rnd.randbytes(rnd.randrange(4, 60))) if i % 3 == 0 else t
            for i, t in enumerate(base)]


def put(root: Path, rel: str, data: bytes, layout: str = "mlc") -> None:
    if layout == "cdn":
        parts = rel.split("/")
        p = root.joinpath((parts[2] + parts[3]).upper(), "files", *parts[4:])
    else:
        p = root / rel
    p.parent.mkdir(parents=True, exist_ok=True)
    p.write_bytes(data)


def run(*argv: str) -> tuple[int, str]:
    out, err = io.StringIO(), io.StringIO()
    with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
        rc = kpkg.main(list(argv))
    return rc, out.getvalue() + err.getvalue()


class World:
    """two consoles: A = mlc01 tree (JPN-like), B = CDN cache (USA-like); results built 'by hand'"""

    def __init__(self, tmp: Path):
        rnd = random.Random(100)
        self.tmp = tmp
        self.origA, self.origB = tmp / "mlc01", tmp / "cdn"
        self.distA, self.distB, self.distOld = tmp / "distA" / "storage_mlc", tmp / "distB" / "storage_mlc", tmp / "old"
        tj, tu = texts(1, 60), texts(2, 60)
        self.msg_j = kw.yaz0_compress(sarc(10, tj), 0x80)
        self.msg_u = kw.yaz0_compress(sarc(11, tu), 0x80)
        self.res_msg_j_inner = sarc(10, korean(20, tj))
        self.res_msg_j = kw.yaz0_compress(self.res_msg_j_inner, 0x80)
        self.res_msg_u = kw.yaz0_compress(sarc(11, korean(21, tu)), 0x80)
        # font: the result takes a long stretch of the console's own CafeKr.ttf
        self.font = b"\x00\x01\x00\x00" + rnd.randbytes(60000)
        self.font_kr = b"\x00\x01\x00\x00" + rnd.randbytes(50000)
        self.res_font = self.font[:20000] + rnd.randbytes(100) + self.font_kr[1000:41000] + self.font[20000:]
        # Hbm.pack differs between the two consoles (two variants of one path)
        self.hbm_a, self.hbm_b = sarc(30, texts(3, 40)), sarc(31, texts(4, 40))
        self.res_hbm_a, self.res_hbm_b = sarc(30, korean(22, texts(3, 40))), sarc(31, korean(23, texts(4, 40)))
        d = sarc(40, texts(5, 30))
        self.zlb, self.res_zlb = zlib.compress(d, 9), zlib.compress(sarc(40, korean(24, texts(5, 30))), 6)
        self.cmp = struct.pack(">I", len(d)) + zlib.compress(d, 6)
        rd = sarc(40, korean(25, texts(5, 30)))
        self.res_cmp = struct.pack(">I", len(rd)) + zlib.compress(rd, 6)
        self.same = rnd.randbytes(500)
        self.repack_inner = sarc(42, texts(6, 10))
        for rel, data in [(MSG_J, self.msg_j), (FONT, self.font), (FONT_KR, self.font_kr), (HBM, self.hbm_a),
                          (ZLB, self.zlb), (CMP, self.cmp), (SAME, self.same),
                          (REPACK, kw.yaz0_compress(self.repack_inner, 0))]:
            put(self.origA, rel, data)
        for rel, data in [(MSG_U, self.msg_u), (FONT, self.font), (FONT_KR, self.font_kr), (HBM, self.hbm_b)]:
            put(self.origB, rel, data, "cdn")
        for rel, data in [(MSG_J, self.res_msg_j), (FONT, self.res_font), (HBM, self.res_hbm_a), (ZLB, self.res_zlb),
                          (CMP, self.res_cmp), (SAME, self.same),
                          (REPACK, kw.yaz0_compress(self.repack_inner, 0x80))]:  # other bytes, same content
            put(self.distA, rel, data)
        for rel, data in [(MSG_U, self.res_msg_u), (FONT, self.res_font), (HBM, self.res_hbm_b)]:
            put(self.distB, rel, data)
        self.old_msg_j_inner = sarc(10, korean(99, tj))
        put(self.distOld, MSG_J, kw.yaz0_compress(self.old_msg_j_inner, 0x80))
        put(self.distOld, OLD_ONLY, b"x")

    def build_args(self, out: Path, *extra: str) -> list[str]:
        return ["build", "--result", str(self.distA), "--result", str(self.distB.parent),
                "--orig", str(self.origA), "--orig", str(self.origB), "--out", str(out),
                "--version", "2.4.0", "--prev-version", "2.3.0", "--created", "2026-01-01", *extra]


class BuildTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls._tmp = tempfile.TemporaryDirectory()
        cls.tmp = Path(cls._tmp.name)
        cls.w = World(cls.tmp)
        cls.pkg = cls.tmp / "pkg"
        cls.rc, cls.log = run(*cls.w.build_args(cls.pkg, "--prev-result", str(cls.w.distOld)))

    @classmethod
    def tearDownClass(cls):
        cls._tmp.cleanup()

    def manifest(self, pkg=None) -> km.Manifest:
        return km.parse((pkg or self.pkg).joinpath("manifest.txt").read_bytes())

    def variants(self, path: str) -> list:
        return next(f.variants for f in self.manifest().files if f.path == path)

    def test_build_ok(self):
        self.assertEqual(self.rc, 0, self.log)
        m = self.manifest()
        self.assertEqual((m.package, m.version, m.prev_versions, m.created),
                         ("korean-patch-wiiu", "2.4.0", ["2.3.0"], "2026-01-01"))
        # the font comes first: an interrupted install must not leave Korean text without Korean glyphs
        self.assertEqual([f.path for f in m.files], [FONT] + sorted([MSG_J, MSG_U, HBM, ZLB, CMP]))
        self.assertEqual(sum(len(f.variants) for f in m.files), 7)
        self.assertTrue((self.pkg / "build-report.txt").is_file())

    def test_skipped(self):
        report = (self.pkg / "build-report.txt").read_text(encoding="utf-8")
        self.assertIn(f"same    {SAME}", report)
        self.assertIn(f"same    {REPACK}", report)          # only the Yaz0 bytes differ

    def test_variant_fields(self):
        w = self.w
        v, = self.variants(MSG_J)
        self.assertEqual(v.wrap.text(), "yaz0 128")
        self.assertEqual(v.orig_sha1, kpkg.sha1(w.msg_j))
        self.assertEqual(v.orig_size, len(w.msg_j))
        self.assertEqual(v.result_sha1, kpkg.sha1(w.res_msg_j_inner))
        self.assertEqual(v.result_size, len(w.res_msg_j_inner))
        self.assertEqual(v.packed_sha1, kpkg.sha1(w.res_msg_j))
        self.assertEqual(v.prev_result_sha1, [kpkg.sha1(w.old_msg_j_inner)])
        self.assertEqual(self.variants(ZLB)[0].wrap.text(), "zlib 9")
        self.assertEqual(self.variants(CMP)[0].wrap.text(), "szlib 6")
        self.assertEqual(self.variants(HBM)[0].wrap.text(), "none")
        self.assertEqual(sorted(v.orig_sha1 for v in self.variants(HBM)),
                         sorted([kpkg.sha1(w.hbm_a), kpkg.sha1(w.hbm_b)]))

    def test_font_ref(self):
        v, = self.variants(FONT)                    # same original on both consoles: one variant
        self.assertEqual(v.refs, [(FONT_KR, kpkg.sha1(self.w.font_kr))])
        st = kd.stats((self.pkg / v.diff).read_bytes())
        self.assertGreaterEqual(st["copy_bytes_by_source"][1], 40000)
        self.assertLess(st["add_bytes"], 200)

    def test_diffs_apply(self):
        for f in self.manifest().files:
            for v in f.variants:
                d = (self.pkg / v.diff).read_bytes()
                self.assertEqual(kpkg.sha1(d), v.diff_sha1)
                self.assertEqual(d[-20:].hex(), v.result_sha1)

    def test_prev_only_warning(self):
        self.assertIn(f"WARN {OLD_ONLY}", self.log)

    def test_only_expected_warnings(self):
        warns = [ln for ln in self.log.splitlines() if ln.startswith("WARN")]
        self.assertEqual(warns, [f"WARN {OLD_ONLY}: in --prev-result but not in this version: "
                                 "the installer will leave the old patch there"])

    def test_deterministic(self):
        out = self.tmp / "pkg2"
        rc, log = run(*self.w.build_args(out, "--prev-result", str(self.w.distOld)))
        self.assertEqual(rc, 0, log)
        names = sorted(p.relative_to(self.pkg).as_posix() for p in self.pkg.rglob("*") if p.is_file())
        self.assertEqual(names, sorted(p.relative_to(out).as_posix() for p in out.rglob("*") if p.is_file()))
        for n in names:
            self.assertEqual((self.pkg / n).read_bytes(), (out / n).read_bytes(), n)

    def test_out_not_empty(self):
        rc, log = run(*self.w.build_args(self.pkg))
        self.assertEqual(rc, 2)
        self.assertIn("not empty", log)

    def test_force(self):
        out = self.tmp / "pkg_force"
        shutil.copytree(self.pkg, out)
        (out / "diffs" / "9999.kdf").write_bytes(b"stale")
        rc, log = run(*self.w.build_args(out, "--force", "--no-default-refs"))
        self.assertEqual(rc, 0, log)
        self.assertFalse((out / "diffs" / "9999.kdf").exists())
        v, = next(f.variants for f in self.manifest(out).files if f.path == FONT)
        self.assertEqual(v.refs, [])

    def test_verify(self):
        rc, log = run("verify", "--pkg", str(self.pkg), "--orig", str(self.w.origA), "--orig", str(self.w.origB),
                      "--result", str(self.w.distA), "--result", str(self.w.distB), "--rewrap", "--require-all")
        self.assertEqual(rc, 0, log)
        self.assertIn("7 ok, 0 without original, 0 failed", log)

    def test_verify_partial_roots(self):
        rc, log = run("verify", "--pkg", str(self.pkg), "--orig", str(self.w.origA))
        self.assertEqual(rc, 0, log)
        self.assertIn("5 ok, 2 without original", log)
        rc, _ = run("verify", "--pkg", str(self.pkg), "--orig", str(self.w.origA), "--require-all")
        self.assertEqual(rc, 1)

    def test_verify_detects_tampering(self):
        roots = ["--orig", str(self.w.origA), "--orig", str(self.w.origB)]
        v, = self.variants(MSG_J)
        # 1) a changed diff byte (diff-sha1 no longer matches)
        bad = self.tmp / "bad1"
        shutil.copytree(self.pkg, bad)
        d = bytearray((bad / v.diff).read_bytes())
        d[len(d) // 2] ^= 1
        (bad / v.diff).write_bytes(bytes(d))
        rc, log = run("verify", "--pkg", str(bad), *roots)
        self.assertEqual(rc, 1)
        self.assertIn("diff-sha1", log)
        # 2) diff-sha1 updated too: the result sha1 at the end of the diff no longer holds
        text = (bad / "manifest.txt").read_text().replace(v.diff_sha1, kpkg.sha1(bytes(d)))
        (bad / "manifest.txt").write_text(text)
        rc, log = run("verify", "--pkg", str(bad), *roots)
        self.assertEqual(rc, 1, log)
        # 3) a wrong result-sha1 in the manifest
        bad = self.tmp / "bad3"
        shutil.copytree(self.pkg, bad)
        text = (bad / "manifest.txt").read_text().replace(f"result-sha1 {v.result_sha1}", "result-sha1 " + "0" * 40)
        (bad / "manifest.txt").write_text(text)
        rc, log = run("verify", "--pkg", str(bad), *roots)
        self.assertEqual(rc, 1)
        # 4) a missing diff, 5) a result folder that does not match
        bad = self.tmp / "bad4"
        shutil.copytree(self.pkg, bad)
        (bad / v.diff).unlink()
        rc, log = run("verify", "--pkg", str(bad), *roots)
        self.assertEqual(rc, 1)
        self.assertIn("missing", log)
        rc, log = run("verify", "--pkg", str(self.pkg), *roots, "--result", str(self.w.distOld.parent / "old"))
        self.assertEqual(rc, 1)
        self.assertIn("not the result of any variant", log)

    def test_info(self):
        rc, log = run("info", "--pkg", str(self.pkg), "--files")
        self.assertEqual(rc, 0, log)
        self.assertIn("6 files, 7 variants", log)
        self.assertIn("korean-patch-wiiu 2.4.0", log)


class BuildErrorTest(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.tmp = Path(self._tmp.name)
        self.w = World(self.tmp)

    def tearDown(self):
        self._tmp.cleanup()

    def test_missing_original(self):
        put(self.w.distA, "sys/title/00050010/10047000/content/new.bin", b"brand new file")
        out = self.tmp / "pkg"
        rc, log = run(*self.w.build_args(out))
        self.assertEqual(rc, 2)
        self.assertIn("no original", log)
        self.assertFalse((out / "manifest.txt").exists())

    def test_results_differ_without_pairs(self):
        out = self.tmp / "pkg"
        rc, log = run("build", "--result", str(self.w.distA), "--result", str(self.w.distB),
                      "--orig", str(self.w.origA), "--out", str(out), "--version", "1")
        self.assertEqual(rc, 2)
        self.assertIn("in pairs", log)

    def test_result_not_wrapped_like_original(self):
        put(self.w.distA, ZLB, b"plain bytes, not zlib")
        rc, log = run(*self.w.build_args(self.tmp / "pkg"))
        self.assertEqual(rc, 2)
        self.assertIn("is not zlib like the original", log)

    def test_broken_yaz0_original(self):
        put(self.w.origA, MSG_J, self.w.msg_j[:200])
        rc, log = run(*self.w.build_args(self.tmp / "pkg"))
        self.assertEqual(rc, 2)
        self.assertIn(f"{MSG_J}: Yaz0 stream truncated", log)

    def test_bad_root(self):
        (self.tmp / "empty").mkdir()
        rc, log = run("build", "--result", str(self.w.distA), "--orig", str(self.tmp / "empty"),
                      "--out", str(self.tmp / "pkg"), "--version", "1")
        self.assertEqual(rc, 2)
        self.assertIn("neither an mlc01 tree", log)

    def test_original_bytes_in_add(self):
        # the USA result carries a 3000-byte stretch of the JPN message archive (not one of its own sources)
        inner = kw.yaz0_decompress(self.w.res_msg_u)
        stolen = kw.yaz0_decompress(self.w.msg_j)[500:3500]
        put(self.w.distB, MSG_U, kw.yaz0_compress(inner[:4000] + stolen + inner[4000:], 0x80))
        out = self.tmp / "pkg"
        rc, log = run(*self.w.build_args(out))
        self.assertEqual(rc, 0, log)
        self.assertIn("exist in Nintendo originals", log)
        self.assertIn(MSG_J, log.split("exist in Nintendo originals")[1].splitlines()[0])
        report = (out / "build-report.txt").read_text(encoding="utf-8")
        self.assertIn("ADD carries 3000 bytes", report)
        rc, log = run(*self.w.build_args(self.tmp / "pkg_strict", "--strict"))
        self.assertEqual(rc, 2)
        self.assertIn("--strict", log)
        self.assertFalse((self.tmp / "pkg_strict" / "manifest.txt").exists())
        self.assertTrue((self.tmp / "pkg_strict" / "build-report.txt").exists())

    def test_big_add_and_unknown_wrapper(self):
        rel = "sys/title/00050010/10047000/content/layout.arc.lh"
        rnd = random.Random(5)
        put(self.w.origA, rel, lh.compress(sarc(50, texts(7, 20))))
        put(self.w.distA, rel, lh.compress(sarc(50, korean(26, texts(7, 20))) + rnd.randbytes(100)))
        rc, log = run(*self.w.build_args(self.tmp / "pkg"))
        self.assertEqual(rc, 0, log)
        # LH made by tools/lh.py: rebuilt on the console (KDF2 GROUP lh), so no wrap warning and a small ADD
        self.assertNotIn(f"WARN {rel}", log)
        m = kpkg.load_package(self.tmp / "pkg")
        self.assertEqual(m.format, 2)
        v = next(f for f in m.files if f.path == rel).variants[0]
        diff = (self.tmp / "pkg" / v.diff).read_bytes()
        self.assertEqual(diff[:4], b"KDF2")
        self.assertLess(kd.stats(diff)["add_bytes"], 1000)
        rc, log = run("verify", "--pkg", str(self.tmp / "pkg"), "--orig", str(self.w.origA), "--orig", str(self.w.origB))
        self.assertEqual(rc, 0, log)

    def test_lh_not_ours(self):
        """an LH that our encoder does not reproduce stays raw bytes, with the wrap warning"""
        rel = "sys/title/00050010/10047000/content/layout.arc.lh"
        put(self.w.origA, rel, lh.compress(sarc(50, texts(7, 20))))
        put(self.w.distA, rel, lh.compress(sarc(50, korean(26, texts(7, 20)))) + bytes(8))
        rc, log = run(*self.w.build_args(self.tmp / "pkg"))
        self.assertEqual(rc, 0, log)
        self.assertIn(f"WARN {rel}: LH compression", log)
        self.assertIn(f"WARN {rel}: nested lh part", log)

    def test_bfttf(self):
        key = 0x11223344                                  # made-up test key
        rel = "sys/title/0005001b/10042400/content/Font.bfttf"
        ttf = b"\x00\x01\x00\x00" + random.Random(6).randbytes(5000)
        new = ttf[:3000] + "한글".encode() * 30 + ttf[3000:]
        put(self.w.origA, rel, kw.bfttf_encrypt(ttf, key, 0xCAFE0001))
        put(self.w.distA, rel, kw.bfttf_encrypt(new, key, 0xCAFE0001))
        rc, log = run(*self.w.build_args(self.tmp / "pkg"))
        self.assertEqual(rc, 2)
        self.assertIn("bfttf needs the key", log)
        kf = self.tmp / "key.txt"
        kf.write_text("11223344")
        out = self.tmp / "pkg2"
        rc, log = run(*self.w.build_args(out, "--bfttf-key-file", str(kf)))
        self.assertEqual(rc, 0, log)
        v, = next(f.variants for f in km.parse((out / "manifest.txt").read_bytes()).files if f.path == rel)
        self.assertEqual((v.wrap.text(), v.result_sha1), ("bfttf cafe0001", kpkg.sha1(new)))
        for p in out.rglob("*.txt"):                     # the key is never written to the package
            self.assertNotIn("11223344", p.read_text(encoding="utf-8"))
        rc, log = run("verify", "--pkg", str(out), "--orig", str(self.w.origA), "--orig", str(self.w.origB),
                      "--bfttf-key-file", str(kf), "--rewrap")
        self.assertEqual(rc, 0, log)

    def test_one_result_many_originals(self):
        # the same result for two different originals (no pairs needed): refused unless asked for
        args = ("build", "--result", str(self.w.distA), "--orig", str(self.w.origA), "--orig", str(self.w.origB),
                      "--out", str(self.tmp / "pkg"), "--version", "1", "--created", "2026-01-01")
        rc, log = run(*args)
        self.assertNotEqual(rc, 0, log)
        self.assertIn("one result for 2 different originals", log)
        self.assertFalse((self.tmp / "pkg" / "manifest.txt").exists())
        rc, log = run(*args, "--force", "--allow-shared-result")
        self.assertEqual(rc, 0, log)
        self.assertIn("one result for 2 different originals", log)
        m = km.parse((self.tmp / "pkg" / "manifest.txt").read_bytes())
        self.assertEqual(len(next(f.variants for f in m.files if f.path == HBM)), 2)

    def test_same_result_from_each_original(self):
        """판마다 자기 원본으로 만든 결과가 우연히 같은 것은 오류가 아니다"""
        pairs = kpkg._pair("p", [(0, b"r"), (1, b"r")], [(0, b"a"), (1, b"b")], 2, 2, self.fail)
        self.assertEqual(len(pairs), 2)

    def test_cut_manifest_refused(self):
        rc, log = run(*self.w.build_args(self.tmp / "pkg"))
        self.assertEqual(rc, 0, log)
        text = (self.tmp / "pkg" / "manifest.txt").read_text(encoding="utf-8")
        km.parse(text)
        for bad in (text[:text.index("\nend\n") + 5], text[:-4], text + "file x\n", text.replace("total ", "total 9", 1)):
            with self.assertRaises(km.ManifestError):
                km.parse(bad)
        old = text.replace("\neof\n", "\n")
        old = "\n".join(l for l in old.split("\n") if not l.startswith("total "))
        self.assertEqual(km.parse(old).files, km.parse(text).files)      # packages from before total/eof

    def test_same_diff_kept_once(self):
        """본체 설정과 Wii U 메뉴처럼 같은 파일이 두 타이틀에 있으면 차분은 하나만 싣고 함께 가리킨다"""
        twin = MSG_J.replace("/00050010/", "/00050030/")
        self.assertNotEqual(twin, MSG_J)
        put(self.w.origA, twin, self.w.msg_j)
        put(self.w.distA, twin, self.w.res_msg_j)
        out = self.tmp / "pkg"
        rc, log = run(*self.w.build_args(out))
        self.assertEqual(rc, 0, log)
        v = {f.path: f.variants[0] for f in km.parse((out / "manifest.txt").read_bytes()).files}
        self.assertEqual((v[twin].diff, v[twin].diff_sha1), (v[MSG_J].diff, v[MSG_J].diff_sha1))
        n = sum(len(f.variants) for f in km.parse((out / "manifest.txt").read_bytes()).files)
        self.assertEqual(len(list((out / "diffs").glob("*.kdf"))), n - 1)
        rc, log = run("verify", "--pkg", str(out), "--orig", str(self.w.origA), "--orig", str(self.w.origB))
        self.assertEqual(rc, 0, log)

    def test_ref_rule_option(self):
        rel = "sys/title/00050010/10047000/content/Common/Data/blob.bin"
        rnd = random.Random(7)
        donor = rnd.randbytes(20000)
        put(self.w.origA, rel, rnd.randbytes(3000))
        put(self.w.distA, rel, donor[2000:18000])
        out = self.tmp / "pkg"
        rc, log = run(*self.w.build_args(out, "--ref-rule", f"*/blob.bin={ZLB}"))
        self.assertEqual(rc, 0, log)   # ZLB's raw bytes are not the donor: no COPY, but the ref is listed
        v, = next(f.variants for f in km.parse((out / "manifest.txt").read_bytes()).files if f.path == rel)
        self.assertEqual(v.refs, [(ZLB, kpkg.sha1(self.w.zlb))])
        rc, log = run(*self.w.build_args(self.tmp / "pkg2", "--ref-rule", "no-equals-sign"))
        self.assertEqual(rc, 2)


class RootTest(unittest.TestCase):
    def test_layouts(self):
        with tempfile.TemporaryDirectory() as t:
            t = Path(t)
            put(t / "m", FONT, b"1")
            put(t / "d" / "storage_mlc", FONT, b"2")
            put(t / "c", FONT, b"3", "cdn")
            put(t / "u", "sys/title/0005001B/10042400/content/CafeStd.ttf", b"4")   # upper-case title folders
            for name, want in [("m", b"1"), ("d", b"2"), ("c", b"3")]:
                r = kpkg.Root(t / name)
                self.assertEqual(r.find(FONT).read_bytes(), want)
                self.assertIsNone(r.find(FONT_KR))
            self.assertEqual(kpkg.Root(t / "u").find(FONT).read_bytes(), b"4")
            self.assertEqual(kpkg.Root(t / "c").kind, "cdn")
            self.assertEqual(list(kpkg.result_files(t / "u")), [FONT])

    def test_norm_rel(self):
        self.assertEqual(kpkg.norm_rel("sys/title/0005001B/10042400/content/A.ttf"),
                         "sys/title/0005001b/10042400/content/A.ttf")
        for bad in ("content/a", "sys/title/x/y/z", "sys/title/0005001b/10042400/../a"):
            with self.assertRaises(kpkg.BuildError):
                kpkg.norm_rel(bad)


class ScanTest(unittest.TestCase):
    def test_scan_finds_every_long_stretch(self):
        rnd = random.Random(8)
        origs = [("a", rnd.randbytes(10000)), ("b", rnd.randbytes(10000))]
        for start in range(0, 40):           # any alignment against the 32-byte index
            add = rnd.randbytes(100) + origs[1][1][start + 300:start + 364] + rnd.randbytes(100)
            res = kpkg.scan_original_bytes([(0, [(0, add)])], origs)
            self.assertEqual(res[0]["bytes"], 64, start)
            self.assertEqual(res[0]["by"], {"b": 64})
        add = rnd.randbytes(100) + origs[0][1][:63] + rnd.randbytes(100)
        self.assertEqual(kpkg.scan_original_bytes([(0, [(0, add)])], origs), {})
        self.assertEqual(kpkg.scan_original_bytes([(0, [(0, rnd.randbytes(5000))])], origs), {})


if __name__ == "__main__":
    unittest.main()
