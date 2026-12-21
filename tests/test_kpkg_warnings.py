"""Build-report warnings of tools/kpkg.py build: they must fire (and --strict must refuse to write a
package) when ADD carries long stretches of Nintendo original bytes that are not the file's own
sources, when an unknown compressed wrapper falls back to 'none', and when ADD >= 50% of the
original; and they must stay quiet for an ordinary small edit. Synthetic data only.
Run: python -I -m unittest discover -s tests -p 'test_kpkg*'"""
import random
import sys
import tempfile
import unittest
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
sys.path.insert(0, str(Path(__file__).resolve().parent))
import kpkg  # noqa: E402
import kpkg_wrap as kw  # noqa: E402
from test_kpkg import FONT, HBM, MSG_J, World, put, run, sarc, texts, korean  # noqa: E402

PLAIN = "sys/title/00050010/10047000/content/Common/Data/plain.bin"
LOOSE = "sys/title/00050010/10047000/content/Common/Data/not_patched.bin"
LOOSE_SZS = "sys/title/00050010/10047000/content/Common/Data/not_patched.szs"
SAME_SZS = "sys/title/00050010/10047000/content/Common/Data/same.szs"


def warns(log: str) -> list[str]:
    return [ln for ln in log.splitlines() if ln.startswith("WARN")]


class WarningTest(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.tmp = Path(self._tmp.name)
        self.w = World(self.tmp)
        rnd = random.Random(9077)
        # one more plain (uncompressed) file that the release edits a little
        self.plain = rnd.randbytes(20000)
        put(self.w.origA, PLAIN, self.plain)
        self.res_plain = self.plain[:9000] + "번역된 문자열".encode("utf-16-be") + self.plain[9100:]
        put(self.w.distA, PLAIN, self.res_plain)

    def tearDown(self):
        self._tmp.cleanup()

    def build(self, name: str, *extra: str) -> tuple[int, str]:
        return run(*self.w.build_args(self.tmp / name, *extra))

    def assert_strict_refuses(self):
        rc, log = self.build("strict", "--strict")
        self.assertEqual(rc, 2, log)
        self.assertIn("--strict", log)
        self.assertFalse((self.tmp / "strict" / "manifest.txt").exists())

    def assert_stolen(self, log: str, nbytes: int, source: str):
        hit = [w for w in warns(log) if w.startswith(f"WARN {PLAIN} (") and "Nintendo originals" in w]
        self.assertEqual(len(hit), 1, log)
        self.assertIn(f"ADD carries {nbytes} bytes", hit[0])
        self.assertIn(source, hit[0])

    def steal(self, data: bytes, at: int = 5000) -> None:
        """the PLAIN result additionally embeds `data` (bytes of some other original)"""
        put(self.w.distA, PLAIN, self.res_plain[:at] + data + self.res_plain[at:])

    # ---------------------------------------------------------------- quiet for a normal edit
    def test_small_edit_is_quiet(self):
        rc, log = self.build("pkg")
        self.assertEqual(rc, 0, log)
        self.assertEqual(warns(log), [], log)
        rc, log = self.build("pkg_strict", "--strict")
        self.assertEqual(rc, 0, log)
        self.assertTrue((self.tmp / "pkg_strict" / "manifest.txt").exists())
        report = (self.tmp / "pkg_strict" / "build-report.txt").read_text(encoding="utf-8")
        self.assertIn(", 0 warning(s)", report)

    def test_low_entropy_padding_is_quiet(self):
        # new UTF-16 space padding in the result that also happens to occur in another original
        pad = "  ".encode("utf-16-be") * 100                  # 00 20 00 20 ..., 400 bytes
        put(self.w.origA, HBM, self.w.hbm_a[:1000] + pad + self.w.hbm_a[1000:])
        put(self.w.distA, HBM, self.w.res_hbm_a[:1000] + pad + self.w.res_hbm_a[1000:])
        self.steal(pad)
        rc, log = self.build("pkg")
        self.assertEqual(rc, 0, log)
        self.assertEqual(warns(log), [], log)

    # ---------------------------------------------------------------- original bytes in ADD
    def test_8k_from_another_patched_original(self):
        stolen = self.w.font[30000:38192]                    # 8 KB of CafeStd.ttf's original
        self.steal(stolen)
        rc, log = self.build("pkg")
        self.assertEqual(rc, 0, log)
        self.assert_stolen(log, 8192, FONT)
        self.assert_strict_refuses()

    def test_8k_from_a_ref_original(self):
        stolen = self.w.font_kr[2000:10192]                  # CafeKr.ttf: only a ref of CafeStd.ttf
        self.steal(stolen)
        rc, log = self.build("pkg")
        self.assertEqual(rc, 0, log)
        self.assert_stolen(log, 8192, "CafeKr.ttf")

    def test_8k_from_an_unpacked_yaz0_original(self):
        inner = kw.yaz0_decompress(self.w.msg_j)
        self.steal(inner[100:100 + 4000])                    # unpacked bytes of AllMessage.szs
        rc, log = self.build("pkg")
        self.assertEqual(rc, 0, log)
        self.assert_stolen(log, 4000, MSG_J)

    def test_8k_from_an_unchanged_original(self):
        data = random.Random(9008).randbytes(12000)
        put(self.w.origA, LOOSE, data)
        put(self.w.distA, LOOSE, data)                       # in the release, unchanged
        self.steal(data[1000:9192])
        rc, log = self.build("pkg")
        self.assertEqual(rc, 0, log)
        self.assert_stolen(log, 8192, LOOSE)

    def test_8k_from_an_unchanged_yaz0_original(self):
        inner = sarc(9060, texts(9061, 120)) + random.Random(9009).randbytes(9000)
        packed = kw.yaz0_compress(inner, 0x80)
        put(self.w.origA, SAME_SZS, packed)
        put(self.w.distA, SAME_SZS, packed)                  # unchanged, byte for byte
        self.steal(inner[-8192:])
        rc, log = self.build("pkg")
        self.assertEqual(rc, 0, log)
        self.assert_stolen(log, 8192, SAME_SZS)

    def test_8k_from_an_original_not_in_the_release(self):
        # a file of the same title that the release does not touch at all, given only through --orig
        data = random.Random(9010).randbytes(12000)
        put(self.w.origA, LOOSE, data)
        inner = random.Random(9011).randbytes(9000)
        put(self.w.origA, LOOSE_SZS, kw.yaz0_compress(inner, 0))
        self.steal(data[500:8692] + inner[0:4000])
        rc, log = self.build("pkg")
        self.assertEqual(rc, 0, log)
        self.assert_stolen(log, 8192 + 4000, LOOSE)
        self.assert_strict_refuses()

    def test_own_source_bytes_are_not_reported(self):
        # long stretches of the file's own original (and its ref) are COPY, never ADD: no warning
        put(self.w.distA, PLAIN, self.res_plain + self.plain[0:8192])
        rc, log = self.build("pkg")
        self.assertEqual(rc, 0, log)
        self.assertEqual(warns(log), [], log)

    # ---------------------------------------------------------------- wrappers
    @staticmethod
    def _oma(payload: bytes, our_zlib: bool = True) -> bytes:
        if our_zlib:
            body = zlib.compress(payload, 9)
        else:                                   # a deflate our level search does not reproduce
            c = zlib.compressobj(9, zlib.DEFLATED, 15, 8, zlib.Z_HUFFMAN_ONLY)
            body = c.compress(payload) + c.flush()
        body += bytes(-len(body) % 0x40)
        foot = bytearray(0x40)
        foot[0x34:0x38] = len(body).to_bytes(4, "little")
        return body + bytes(foot)

    def test_oma_rebuilt_on_console(self):
        """the zlib payload of an .oma made by zlib.compress: a KDF2 group, no warning, tiny ADD"""
        rel = "sys/title/00050010/10047000/content/Common/Sound/bgm.oma"
        base = random.Random(9012).randbytes(6000)
        put(self.w.origA, rel, self._oma(base))
        put(self.w.distA, rel, self._oma(base[:3000] + b"KO" + base[3000:]))
        rc, log = self.build("pkg")
        self.assertEqual(rc, 0, log)
        self.assertFalse(any(w.startswith(f"WARN {rel}") for w in warns(log)), log)
        self.assertIn("KDF2 groups 1", (self.tmp / "pkg" / "build-report.txt").read_text(encoding="utf-8"))

    def test_unknown_wrapper_oma(self):
        rel = "sys/title/00050010/10047000/content/Common/Sound/bgm.oma"
        rnd = random.Random(9012)
        base = b" ".join(rnd.choice([b"alpha", b"beta", b"gamma", b"delta"]) for _ in range(1500))
        put(self.w.origA, rel, self._oma(base, False))
        put(self.w.distA, rel, self._oma(base[:3000] + b"KO" + base[3000:], False))
        rc, log = self.build("pkg")
        self.assertEqual(rc, 0, log)
        self.assertTrue(any(w.startswith(f"WARN {rel}: NWF .oma compression") for w in warns(log)), log)
        self.assertTrue(any(w.startswith(f"WARN {rel}: nested zlib part") for w in warns(log)), log)
        self.assert_strict_refuses()

    def test_broken_zlib_falls_back(self):
        rel = "sys/title/00050010/10047000/content/Common/Data/broken.zlb"
        bad = b"\x78\x9c" + random.Random(9013).randbytes(3000)
        put(self.w.origA, rel, bad)
        put(self.w.distA, rel, bad[:1000] + b"KO" + bad[1000:])
        rc, log = self.build("pkg")
        self.assertEqual(rc, 0, log)
        self.assertTrue(any(w.startswith(f"WARN {rel}: looks like zlib") for w in warns(log)), log)
        self.assert_strict_refuses()

    # ---------------------------------------------------------------- big ADD
    def test_add_half_of_original(self):
        new = random.Random(9014).randbytes(10000)             # half of the 20000-byte original is new
        put(self.w.distA, PLAIN, self.plain[:10000] + new)
        rc, log = self.build("pkg")
        self.assertEqual(rc, 0, log)
        hit = [w for w in warns(log) if w.startswith(f"WARN {PLAIN} (") and ">= 50%" in w]
        self.assertEqual(len(hit), 1, log)
        self.assert_strict_refuses()

    def test_add_just_below_half_is_quiet(self):
        new = random.Random(9015).randbytes(9900)
        put(self.w.distA, PLAIN, self.plain[:10100] + new)
        rc, log = self.build("pkg")
        self.assertEqual(rc, 0, log)
        self.assertEqual(warns(log), [], log)

    def test_whole_new_translation_of_message_archive(self):
        # every string translated and the archive grown: ADD well above half of the original
        tj = texts(1, 60)
        inner = sarc(10, [("한" * 40).encode("utf-16-be") + t for t in korean(30, tj)])
        put(self.w.distA, MSG_J, kw.yaz0_compress(random.Random(9016).randbytes(len(inner)), 0x80))
        rc, log = self.build("pkg")
        self.assertEqual(rc, 0, log)
        self.assertTrue(any(w.startswith(f"WARN {MSG_J} (") and ">= 50%" in w for w in warns(log)), log)


class PeriodicScanTest(unittest.TestCase):
    def test_periodic_stretches_are_not_reported(self):
        rnd = random.Random(9100)
        pad = b"\x00\x20" * 300
        real = rnd.randbytes(3000)
        origs = [("a", rnd.randbytes(500) + pad + real + bytes(500))]
        self.assertEqual(kpkg.scan_original_bytes([(0, [(0, rnd.randbytes(50) + pad + rnd.randbytes(50))])], origs), {})
        self.assertEqual(kpkg.scan_original_bytes([(0, [(0, bytes(4000))])], origs), {})
        res = kpkg.scan_original_bytes([(0, [(0, rnd.randbytes(50) + real[:1000] + rnd.randbytes(50))])], origs)
        self.assertEqual(res[0]["bytes"], 1000)
        res = kpkg.scan_original_bytes([(0, [(0, pad[:200] + real[:1000])])], origs)
        self.assertIn(res[0]["bytes"], (1000, 1200))         # the real bytes next to padding are still reported
        self.assertTrue(kpkg._periodic(b"ABCD" * 20) and kpkg._periodic(b"\xff" * 70))
        self.assertFalse(kpkg._periodic(bytes(range(64))) or kpkg._periodic(b"A" * 40 + b"B" * 40))


if __name__ == "__main__":
    unittest.main()
