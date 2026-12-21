"""Python builder (tools/kpkg.py) -> C engine CLI (engine/build/kopatch) on a synthetic mlc01 tree.
No Nintendo data: every file is generated here. Skips when gcc/make or zlib headers are missing.
Run: python -I -m unittest discover -s tests"""
import hashlib
import os
import random
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import kpkg_wrap  # noqa: E402
import lh  # noqa: E402
sys.path.insert(0, str(ROOT / "tests"))
from sarcfix import make_sarc  # noqa: E402

KOPATCH = ROOT / "engine" / "build" / ("kopatch.exe" if os.name == "nt" else "kopatch")  # gcc adds .exe on Windows
if os.environ.get("KOPATCH_CLI"):            # an engine CLI built elsewhere (e.g. make BUILD=<folder> on Windows)
    KOPATCH = Path(os.environ["KOPATCH_CLI"])


def sha1(b: bytes) -> str:
    return hashlib.sha1(b).hexdigest()


def build_engine() -> bool:
    if KOPATCH.exists():
        return True
    if not shutil.which("make") or not shutil.which("gcc"):
        return False
    r = subprocess.run(["make", "-C", str(ROOT / "engine")], capture_output=True)
    return r.returncode == 0 and KOPATCH.exists()


def fake_sarc(rng: random.Random, n: int) -> bytes:
    """SARC-looking bytes (header word + UTF-16 text blocks), never written to the repo"""
    body = bytearray()
    for i in range(n):
        body += ("メッセージ%04d 本体設定\0" % i).encode("utf-16-be")
        body += bytes(rng.randrange(256) for _ in range(rng.randrange(4, 40)))
    return b"SARC" + struct.pack(">I", len(body)) + bytes(body)


def korean(data: bytes) -> bytes:
    return data.replace("本体設定".encode("utf-16-be"), "본체 설정".encode("utf-16-be"))


class Interop(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not build_engine():
            raise unittest.SkipTest("engine CLI not built (needs gcc, make, zlib headers)")

    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp(prefix="kpkg-interop-"))
        rng = random.Random(1234)
        self.orig = self.tmp / "orig_mlc01"
        self.dist = self.tmp / "dist" / "storage_mlc"
        files = {}
        sarc = fake_sarc(rng, 1500)
        files["sys/title/00050010/10047000/content/Common/Message/AllMessage.szs"] = (
            kpkg_wrap.yaz0_compress(sarc, align=0x80), kpkg_wrap.yaz0_compress(korean(sarc), align=0x80))
        msbt = fake_sarc(rng, 200)
        files["sys/title/00050010/1004a000/content/msg/app.msbt.zlb"] = (
            struct.pack(">I", len(msbt)) + zlib.compress(msbt, 6),
            struct.pack(">I", len(korean(msbt))) + zlib.compress(korean(msbt), 6))
        std = bytes(rng.randrange(256) for _ in range(60000))
        kr = bytes(rng.randrange(256) for _ in range(40000))
        files["sys/title/0005001b/10042400/content/CafeStd.ttf"] = (std, std[:30000] + kr[1000:21000] + std[30000:])
        files["sys/title/0005001b/10042400/content/CafeKr.ttf"] = (kr, kr)  # unchanged ref
        # nested compressed parts (KDF2): zlib .arc members of a manual, a Yaz0 member of a .pack, a whole LH file
        self.pics = pics = [bytes(rng.randrange(256) for _ in range(5000)) for _ in range(3)]
        arcs = [make_sarc({"t.msbt": fake_sarc(rng, 40), "p.jpg": pics[i]}) for i in range(3)]
        arcs_ko = [arcs[0], make_sarc({"t.msbt": korean(fake_sarc(random.Random(7), 40)), "p.jpg": pics[1]}), arcs[2]]
        files["sys/title/00050010/1004a000/meta/Manual.bfma"] = (
            make_sarc({f"g{i}.arc": zlib.compress(a, 9) for i, a in enumerate(arcs)}),
            make_sarc({f"g{i}.arc": zlib.compress(a, 9 if a is arcs[i] else 6) for i, a in enumerate(arcs_ko)}))
        lay = make_sarc({"msg.msbt": fake_sarc(rng, 60), "tex.bflim": pics[0]})
        lay_ko = make_sarc({"msg.msbt": korean(fake_sarc(random.Random(8), 60)), "tex.bflim": pics[0]})
        files["sys/title/00050030/1001000a/content/Common/Package/Hbm.pack"] = (
            make_sarc({"Message/HBMMessage.szs": kpkg_wrap.yaz0_compress(lay, 0x80), "other.bin": pics[2]}),
            make_sarc({"Message/HBMMessage.szs": kpkg_wrap.yaz0_compress_kp(lay_ko, 0x80), "other.bin": pics[2]}))
        files["sys/title/00050030/1001300a/content/layouts/unified_lyt.arc.lh"] = (lh.compress(lay), lh.compress(lay_ko))
        meta = b'<?xml version="1.0"?><menu><longname_ja>\xe6\x9c\xac\xe4\xbd\x93\xe8\xa8\xad\xe5\xae\x9a</longname_ja></menu>'
        files["sys/title/00050010/10047000/meta/meta.xml"] = (meta, meta.replace(b"<longname_ja>", b"<longname_ja>KO "))
        self.files = files
        for rel, (o, r) in files.items():
            (self.orig / rel).parent.mkdir(parents=True, exist_ok=True)
            (self.orig / rel).write_bytes(o)
            (self.dist / rel).parent.mkdir(parents=True, exist_ok=True)
            (self.dist / rel).write_bytes(r)
        self.pkg = self.tmp / "pkg"
        self.run_py("build", "--result", str(self.dist), "--orig", str(self.orig), "--out", str(self.pkg),
                    "--version", "2.4.0", "--created", "2026-01-01")
        self.mlc = self.tmp / "console_mlc01"
        shutil.copytree(self.orig, self.mlc)
        self.backup = self.tmp / "backup"

    def tearDown(self):
        shutil.rmtree(self.tmp, ignore_errors=True)

    def run_py(self, *args):
        r = subprocess.run([sys.executable, "-I", str(ROOT / "tools/kpkg.py"), *args], capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        return r.stdout

    def cli(self, cmd, expect=0):
        r = subprocess.run([str(KOPATCH), cmd, "--mlc", str(self.mlc), "--pkg", str(self.pkg),
                            "--backup", str(self.backup), "--log", str(self.tmp / "log.txt")],
                           capture_output=True, text=True)
        self.assertEqual(r.returncode, expect, r.stdout + r.stderr)
        return r.stdout

    def unpacked(self, raw: bytes) -> bytes:
        w = kpkg_wrap.detect(raw)
        return kpkg_wrap.unwrap(raw, w)

    def test_apply_restore_round_trip(self):
        self.run_py("verify", "--pkg", str(self.pkg), "--orig", str(self.orig))
        self.cli("status")
        self.cli("apply")
        for rel, (o, r) in self.files.items():
            got = (self.mlc / rel).read_bytes()
            self.assertEqual(sha1(self.unpacked(got)), sha1(self.unpacked(r)), rel)
            if o != r:
                self.assertEqual((self.backup / rel).read_bytes(), o, rel)
        leftovers = [p for p in self.mlc.rglob("*") if p.suffix in (".kptmp", ".kpold")]
        self.assertEqual(leftovers, [])
        out = self.cli("apply")  # second run: everything already applied
        self.assertIn("summary: applied 0, updated 0, already 7", out)
        self.cli("restore")
        for rel, (o, _r) in self.files.items():
            self.assertEqual((self.mlc / rel).read_bytes(), o, rel)

    def test_nested_parts_are_kdf2(self):
        m = (self.pkg / "manifest.txt").read_text(encoding="utf-8")
        self.assertTrue(m.startswith("KOPATCH 2\n"))
        kdf2 = [p for p in (self.pkg / "diffs").glob("*.kdf") if p.read_bytes()[:4] == b"KDF2"]
        self.assertEqual(len(kdf2), 3)
        for p in kdf2:                       # no unchanged picture travels in the package
            d = p.read_bytes()
            for pic in self.pics:
                self.assertNotIn(pic[:64], d, p.name)
            self.assertLess(len(d), 3000, p.name)

    def test_unknown_file_left_alone(self):
        rel = "sys/title/0005001b/10042400/content/CafeStd.ttf"
        (self.mlc / rel).write_bytes(b"someone else's font")
        out = self.cli("apply", expect=1)  # a skipped file makes the run "not fully done"
        self.assertIn("skip-mismatch", out)
        self.assertEqual((self.mlc / rel).read_bytes(), b"someone else's font")
        self.assertFalse((self.backup / rel).exists())

    def test_tampered_diff_refused(self):
        d = sorted((self.pkg / "diffs").glob("*.kdf"))[0]
        b = bytearray(d.read_bytes())
        b[len(b) // 2] ^= 0xFF
        d.write_bytes(bytes(b))
        before = {rel: (self.mlc / rel).read_bytes() for rel in self.files}
        self.cli("apply", expect=1)
        changed = [rel for rel in self.files if (self.mlc / rel).read_bytes() != before[rel]]
        # the other files may be patched; the tampered one must stay original
        for rel in changed:
            self.assertEqual(sha1(self.unpacked((self.mlc / rel).read_bytes())),
                             sha1(self.unpacked(self.files[rel][1])), rel)


if __name__ == "__main__":
    unittest.main()
