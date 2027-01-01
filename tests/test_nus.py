"""End to end: the engine CLI gets originals from a stand-in of Nintendo's server (engine/src/nus.c, engine/net/).

The server holds synthetic titles in the real layouts (TMD, ticket, FST, plain and hashed contents, encrypted with
Cryptodome), the package is made by tools/kpkg.py, and "another patch" is files overwritten with other bytes.
Needs gcc, make and pycryptodomex; skipped without them.
"""
from __future__ import annotations

import hashlib
import random
import shutil
import struct
import subprocess
import sys
import tempfile
import threading
import unittest
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]
CLI = REPO / "engine" / "build" / "kopatch"
try:
    from Cryptodome.Cipher import AES
except ImportError:
    AES = None

COMMON = bytes(range(16, 32))  # stand-in for the console's common key
MENU = "sys/title/00050010/10047000/content/JpJapanese/Message/AllMessage.szs"
META = "sys/title/00050010/10047000/meta/meta.xml"
STD = "sys/title/0005001b/10042400/content/CafeStd.ttf"
KR = "sys/title/0005001b/10042400/content/CafeKr.ttf"
VERSION = 96


def cbc(key: bytes, iv: bytes, data: bytes) -> bytes:
    return AES.new(key, AES.MODE_CBC, iv).encrypt(data)


def pad(data: bytes, n: int) -> bytes:
    return data + b"\0" * (-len(data) % n)


def hashed(data: bytes, key: bytes, index: int) -> bytes:
    data = pad(data, 0xFC00)
    blocks = [data[i:i + 0xFC00] for i in range(0, len(data), 0xFC00)]
    out = bytearray()
    for b, blk in enumerate(blocks):
        first = b - b % 16
        table = pad(b"".join(hashlib.sha1(x).digest() for x in blocks[first:first + 16]), 0x400)
        sub = b % 16
        iv = bytearray(table[0x14 * sub:0x14 * sub + 16])
        if sub == 0:
            iv[1] ^= index
        out += cbc(key, bytes([0, index]) + b"\0" * 14, table) + cbc(key, bytes(iv), blk)
    return bytes(out)


def make_title(root: Path, tid: str, files: dict[str, bytes]) -> None:
    """files: path inside the title -> bytes. Content 1 is plain, content 2 hashed; files alternate between them."""
    title_id = bytes.fromhex(tid)
    title_key = hashlib.sha1(title_id).digest()[:16]
    tree: dict = {}
    for path, data in files.items():
        node = tree
        *dirs, name = path.split("/")
        for d in dirs:
            node = node.setdefault(d, {})
        node[name] = data
    blobs = {1: bytearray(b"\x11" * 0x30), 2: bytearray(b"\x22" * 0x1F0C0)}  # files do not start at 0
    entries: list[list[int]] = [[1 << 24, 0, 0, 0, 0]]
    names = bytearray(b"\0")
    count = [0]

    def walk(node: dict, parent: int):
        for name, value in node.items():
            offset = len(names)
            names.extend(name.encode() + b"\0")
            i = len(entries)
            if isinstance(value, dict):
                entries.append([1 << 24 | offset, parent, 0, 0, 0])
                walk(value, i)
                entries[i][2] = len(entries)
            else:
                content = 1 + count[0] % 2
                count[0] += 1
                blob = blobs[content]
                blob.extend(b"\0" * (-len(blob) % 0x20))
                entries.append([offset, len(blob) // 0x20, len(value), 0, content])
                blob.extend(value)

    walk(tree, 0)
    entries[0][2] = len(entries)
    fst = b"FST\0" + struct.pack(">II", 0x20, 0) + b"\0" * 20
    fst += b"".join(struct.pack(">IIIHH", *e) for e in entries) + names
    fst = pad(bytes(fst), 0x8000)
    plain = [(0, 0x2001, fst), (1, 0x2001, pad(bytes(blobs[1]), 0x8000))]
    d = root / tid.upper()
    d.mkdir(parents=True)
    records = b""
    for index, kind, data in plain:
        enc = cbc(title_key, bytes([0, index]) + b"\0" * 14, data)
        (d / f"{0x100 + index:08x}").write_bytes(enc)
        records += struct.pack(">IHHQ", 0x100 + index, index, kind, len(data)) + hashlib.sha1(data).digest() + b"\0" * 12
    enc = hashed(bytes(blobs[2]), title_key, 2)
    (d / "00000102").write_bytes(enc)
    records += struct.pack(">IHHQ", 0x102, 2, 0x2003, len(enc)) + b"\0" * 32
    tmd = bytearray(0xB04)
    tmd[:4] = struct.pack(">I", 0x10004)
    tmd[0x18C:0x194] = title_id
    tmd[0x1DC:0x1E0] = struct.pack(">HH", VERSION, 3)
    (d / f"tmd.{VERSION}").write_bytes(bytes(tmd) + records)
    cetk = bytearray(0x350)
    cetk[0x1BF:0x1CF] = cbc(COMMON, title_id + b"\0" * 8, title_key)
    (d / "cetk").write_bytes(bytes(cetk))


class Server(ThreadingHTTPServer):
    root: Path
    ranges = True
    log: list[str]


class Handler(BaseHTTPRequestHandler):
    def log_message(self, *a):
        pass

    def do_GET(self):
        rel = self.path.removeprefix("/ccs/download/")
        self.server.log.append(rel)
        p = self.server.root / rel
        if not p.is_file():
            self.send_error(404)
            return
        data, status, extra = p.read_bytes(), 200, None
        want = self.headers.get("Range")
        if want and self.server.ranges:
            a, b = (int(x) for x in want.removeprefix("bytes=").split("-"))
            extra = f"bytes {a}-{min(b, len(data) - 1)}/{len(data)}"
            data, status = data[a:b + 1], 206
        self.send_response(status)
        if extra:
            self.send_header("Content-Range", extra)
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        try:
            self.wfile.write(data)
        except (BrokenPipeError, ConnectionResetError):
            pass


@unittest.skipUnless(AES and shutil.which("gcc") and shutil.which("make") and sys.platform != "win32",
                     "needs pycryptodomex, gcc, make and sockets")
class NusTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        subprocess.run(["make", "-s", "-C", str(REPO / "engine"), "build/kopatch"], check=True, capture_output=True)
        cls.tmp = Path(tempfile.mkdtemp())
        rnd = random.Random(1)
        cls.orig = {MENU: rnd.randbytes(300_007), META: rnd.randbytes(5_003),
                    STD: rnd.randbytes(1_500_001), KR: rnd.randbytes(200_002)}
        cls.new = {k: v[:100] + b"KOREAN" + v[100:] for k, v in cls.orig.items() if k != KR}
        cdn = cls.tmp / "cdn"
        for tid, prefix in (("0005001010047000", "sys/title/00050010/10047000/"), ("0005001B10042400", "sys/title/0005001b/10042400/")):
            files = {k[len(prefix):]: v for k, v in cls.orig.items() if k.startswith(prefix)}
            make_title(cdn, tid, files)
        for name, files in (("orig", cls.orig), ("result", cls.new)):
            for rel, data in files.items():
                p = cls.tmp / name / rel
                p.parent.mkdir(parents=True, exist_ok=True)
                p.write_bytes(data)
        subprocess.run([sys.executable, "-I", str(REPO / "tools" / "kpkg.py"), "build", "--result", str(cls.tmp / "result"),
                        "--orig", str(cls.tmp / "orig"), "--out", str(cls.tmp / "pkg"), "--version", "1.0"],
                       check=True, capture_output=True)
        (cls.tmp / "key.txt").write_text("common key: " + COMMON.hex() + "\n")
        cls.server = Server(("127.0.0.1", 0), Handler)
        cls.server.root = cdn
        threading.Thread(target=cls.server.serve_forever, daemon=True).start()
        cls.url = f"http://127.0.0.1:{cls.server.server_port}/ccs/download"

    @classmethod
    def tearDownClass(cls):
        cls.server.shutdown()
        cls.server.server_close()
        shutil.rmtree(cls.tmp)

    def setUp(self):
        self.server.log = []
        self.server.ranges = True
        self.dir = Path(tempfile.mkdtemp(dir=self.tmp))
        self.mlc = self.dir / "mlc"
        shutil.copytree(self.tmp / "orig", self.mlc)
        for tid in ("00050010/10047000", "0005001b/10042400"):  # the installed version, read from code/title.tmd
            p = self.mlc / "sys/title" / tid / "code/title.tmd"
            p.parent.mkdir(parents=True)
            p.write_bytes(b"\0" * 0x1DC + struct.pack(">H", VERSION) + b"\0" * 0x20)

    def run_cli(self, op: str, originals: bool = True, url: str | None = None, extra=()):
        args = [str(CLI), op, "--mlc", str(self.mlc), "--pkg", str(self.tmp / "pkg"), "--backup", str(self.dir / "backup"),
                "--other", str(self.dir / "other"), *extra]
        if originals:
            args += ["--originals", str(self.tmp / "key.txt"), "--server", url or self.url]
        return subprocess.run(args, capture_output=True, text=True, env={"PATH": "/usr/bin:/bin"}, timeout=120)

    def other_patch(self, *rels):
        for rel in rels:
            (self.mlc / rel).write_bytes(b"another Korean patch " + rel.encode())

    def state(self, rels, files):
        for rel in rels:
            self.assertEqual((self.mlc / rel).read_bytes(), files[rel], rel)

    def kept(self, *rels):
        for rel in rels:
            self.assertEqual((self.dir / "other" / rel).read_bytes(), b"another Korean patch " + rel.encode())

    def test_install_over_another_patch(self):
        self.other_patch(MENU, META, STD)
        r = self.run_cli("apply")
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.state((MENU, META, STD), self.new)
        self.kept(MENU, META, STD)
        for rel in (MENU, META, STD):
            self.assertEqual((self.dir / "backup" / rel).read_bytes(), self.orig[rel])
        self.assertIn(f"0005001010047000/tmd.{VERSION}", self.server.log)
        # and back: from the SD card, without the server
        self.server.log = []
        r = self.run_cli("restore", originals=False)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.state((MENU, META, STD, KR), self.orig)

    def test_restore_without_backup(self):
        self.other_patch(MENU, META, STD, KR)
        r = self.run_cli("restore")
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.state((MENU, META, STD, KR), self.orig)
        self.kept(MENU, META, STD, KR)

    def test_restore_our_patch_after_backup_is_lost(self):
        self.assertEqual(self.run_cli("apply", originals=False).returncode, 0)
        shutil.rmtree(self.dir / "backup")
        r = self.run_cli("restore")
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.state((MENU, META, STD), self.orig)

    def test_without_originals_nothing_is_installed_but_a_copy_is_kept(self):
        self.other_patch(MENU)
        r = self.run_cli("apply", originals=False)
        self.assertEqual(r.returncode, 1, r.stdout + r.stderr)
        self.kept(MENU)
        self.assertEqual((self.mlc / MENU).read_bytes(), b"another Korean patch " + MENU.encode())
        self.state((META, STD), self.orig)
        self.assertEqual(self.server.log, [])

    def test_server_unreachable(self):
        self.other_patch(MENU, META)
        r = self.run_cli("apply", url="http://127.0.0.1:1/ccs/download")
        self.assertEqual(r.returncode, 1, r.stdout + r.stderr)
        self.assertIn("cannot reach the server", r.stdout)
        self.state((STD,), self.orig)
        self.kept(MENU, META)
        for rel in (MENU, META):
            self.assertEqual((self.mlc / rel).read_bytes(), b"another Korean patch " + rel.encode())

    def test_server_has_another_version(self):
        p = self.server.root / "0005001010047000" / "00000101"
        good = p.read_bytes()
        try:
            p.write_bytes(bytes(len(good)))  # content 1 now decrypts to something else
            self.other_patch(MENU, META)
            r = self.run_cli("restore")
            self.assertEqual(r.returncode, 1, r.stdout + r.stderr)
            self.assertIn("not an original", r.stdout)
            left = [rel for rel in (MENU, META) if (self.mlc / rel).read_bytes().startswith(b"another")]
            self.assertEqual(len(left), 1)  # the file of the hashed content came back
        finally:
            p.write_bytes(good)

    def test_server_ignores_range(self):
        self.server.ranges = False
        self.other_patch(MENU, META, STD, KR)
        r = self.run_cli("restore")
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.state((MENU, META, STD, KR), self.orig)

    def test_interrupted_restore_of_the_korean_font(self):
        """power cut between the two renames of CafeKr.ttf: the next run puts it back"""
        (self.mlc / KR).rename(self.mlc / (KR + ".kpold"))
        r = self.run_cli("status", originals=False)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        r = self.run_cli("recover", originals=False)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.state((KR,), self.orig)
        self.assertFalse((self.mlc / (KR + ".kpold")).exists())

    def test_dry_run_writes_nothing(self):
        self.other_patch(MENU)
        r = self.run_cli("apply", extra=("--dry-run",))
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertFalse((self.dir / "backup").exists())
        self.assertFalse((self.dir / "other").exists())
        self.assertEqual((self.mlc / MENU).read_bytes(), b"another Korean patch " + MENU.encode())


if __name__ == "__main__":
    unittest.main()
