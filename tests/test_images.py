"""Synthetic tests for the picture tools (no Nintendo data).  Run: python -I -m unittest discover -s tests"""
import struct
import sys
import unittest
import zlib
from pathlib import Path

from PIL import Image, ImageDraw

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
sys.path.insert(0, str(Path(__file__).resolve().parent))
from sarcfix import make_sarc  # noqa: E402  (순수 파이썬 SARC 작성기: oead 없이 돈다)
import container  # noqa: E402
import texture  # noqa: E402


def make_oma(files: dict[str, bytes]) -> bytes:
    """bundle in the NWF .oma layout: files at 0x2000-aligned offsets, directory, zlib, footer"""
    body, ents = bytearray(), []
    for name, data in files.items():
        body += bytes(-len(body) % 0x2000)
        ents.append((name, len(body), len(data)))
        body += data
    body += bytes(-len(body) % 0x2000)
    doff = len(body)
    names = b""
    d = struct.pack(">I", len(ents))
    for name, off, size in ents:
        nb = name.encode() + b"\0"
        d += struct.pack(">IIII", len(nb), len(names), off, size)
        names += nb
    plain = bytes(body) + d + names
    comp = zlib.compress(plain, 6)
    pad = -(len(comp) + 8) % 0x40
    foot = bytearray(0x40)
    struct.pack_into("<III", foot, 0x34, len(comp) + pad + 8, 0x2000, doff)
    return comp + bytes(pad) + struct.pack("<II", len(comp), len(plain)) + bytes(foot)


class ContainerTest(unittest.TestCase):
    def test_oma_sarc_roundtrip(self):
        inner = make_sarc({"timg/a.bin": b"A" * 300, "timg/b.bin": b"B" * 500})
        oma = make_oma({"x/msg.bin": b"hello", "layouts/Boot.arc": inner})
        self.assertEqual(set(container.members(oma)), {"x/msg.bin", "layouts/Boot.arc"})
        chain = ["layouts/Boot.arc", "timg/b.bin"]
        self.assertEqual(container.get(oma, chain), b"B" * 500)
        self.assertEqual(container.put(oma, chain, b"B" * 500), oma)  # unchanged -> identical
        new = container.put(oma, chain, b"C" * 500)                 # same size, in place
        self.assertEqual(container.get(new, chain), b"C" * 500)
        self.assertEqual(container.get(new, ["layouts/Boot.arc", "timg/a.bin"]), b"A" * 300)
        self.assertEqual(container.get(new, ["x/msg.bin"]), b"hello")
        self.assertEqual(len(new) % 0x40, 0)

    def test_zlib_wrapped_sarc_grows(self):
        arc = zlib.compress(make_sarc({"timg/t.bin": b"T" * 64}))
        outer = make_sarc({"JPN_ja_texture.arc": arc, "other.bin": b"O" * 10})
        new = container.put(outer, ["JPN_ja_texture.arc", "timg/t.bin"], b"U" * 64)
        self.assertEqual(container.get(new, ["JPN_ja_texture.arc", "timg/t.bin"]), b"U" * 64)
        self.assertEqual(container.get(new, ["other.bin"]), b"O" * 10)


class TextureTest(unittest.TestCase):
    def _flim(self, fmt: int, w: int, h: int, tilemode: int, size: int) -> bytes:
        data = bytes((i * 37) & 0xFF for i in range(size))
        hdr = b"FLIM" + b"\xfe\xff" + struct.pack(">HIIHH", 0x14, 0x02020000, size + 0x28, 1, 0)
        img = b"imag" + struct.pack(">IHHHBBI", 0x10, w, h, 0x200, fmt, tilemode | (1 << 5), size)
        return data + hdr + img

    def test_rgba8_roundtrip_identical(self):
        raw = self._flim(0x09, 64, 32, 4, 64 * 32 * 4)
        im, _ = texture.decode_flim(raw)
        self.assertEqual(texture.encode_flim_like(raw, im), raw)

    def test_bc3_unchanged_blocks_kept(self):
        size = 64 * 64  # 16x16 blocks * 16 bytes
        raw = self._flim(0x0E, 64, 64, 4, size)
        im, _ = texture.decode_flim(raw)
        self.assertEqual(texture.encode_flim_like(raw, im), raw)  # nothing changed -> same bytes
        im2 = im.copy()
        ImageDraw.Draw(im2).rectangle((0, 0, 7, 7), fill=(255, 0, 0, 255))
        new = texture.encode_flim_like(raw, im2)
        self.assertEqual(len(new), len(raw))
        back, _ = texture.decode_flim(new)
        self.assertEqual(back.getpixel((3, 3)), (255, 0, 0, 255))
        self.assertEqual(back.crop((16, 16, 64, 64)).tobytes(), im.crop((16, 16, 64, 64)).tobytes())

    def _fres(self, w: int, h: int) -> tuple[bytes, int]:
        """minimal BFRES-like buffer holding one BC3 FTEX (2D tiled) named 'cap_JpJa', data after the names"""
        size = 32 * 16 * 16  # pitch 32 blocks x 16 rows of blocks x 16 bytes (64x64 BC3, 2D tiling)
        head = bytearray(b"FRES" + bytes(0x3C))
        ftex = bytearray(texture.FTEX_HDR)
        ftex[:4] = b"FTEX"
        struct.pack_into(">16I", ftex, 4, 1, w, h, 1, 1, 0x33, 0, 1, size, 0, 0, 0, 4, 0xD0000, 0x200, 32)
        ftex[0x88:0x8C] = bytes([0, 1, 2, 3])
        pos = len(head)
        name_at = pos + len(ftex)
        names = b"cap_JpJa\0" + bytes(7)
        data_at = name_at + len(names)
        struct.pack_into(">i", ftex, 0xA8, name_at - (pos + 0xA8))
        struct.pack_into(">i", ftex, 0xB0, data_at - (pos + 0xB0))
        data = bytes((i * 29 + 7) & 0xFF for i in range(size))
        return bytes(head + ftex + names) + data + b"TAIL", data_at

    def test_ftex_roundtrip_and_write(self):
        fres, data_at = self._fres(64, 64)
        outer = make_sarc({"gsys.bfres": fres, "other.bin": b"O" * 8})
        blob = container.get(outer, ["gsys.bfres", "cap_JpJa"])
        self.assertEqual(blob[:4], b"FTEX")
        im = texture.decode_any(blob)
        self.assertEqual(im.size, (64, 64))
        self.assertEqual(texture.encode_like(blob, im), blob)  # nothing changed -> same bytes
        im2 = im.copy()
        ImageDraw.Draw(im2).rectangle((0, 0, 7, 7), fill=(0, 255, 0, 255))
        enc = texture.encode_like(blob, im2)
        self.assertEqual(len(enc), len(blob))
        new = container.put_many(outer, [(["gsys.bfres", "cap_JpJa"], enc)])
        nf = container.get(new, ["gsys.bfres"])
        self.assertEqual(len(nf), len(fres))
        self.assertEqual(nf[:data_at], fres[:data_at])          # header, names untouched
        self.assertEqual(nf[-4:], b"TAIL")
        back = texture.decode_any(container.get(new, ["gsys.bfres", "cap_JpJa"]))
        self.assertEqual(back.getpixel((3, 3)), (0, 255, 0, 255))
        self.assertEqual(back.crop((16, 16, 64, 64)).tobytes(), im.crop((16, 16, 64, 64)).tobytes())
        self.assertEqual(container.get(new, ["other.bin"]), b"O" * 8)
        bad = bytearray(enc); bad[8] ^= 1                         # header change refused
        with self.assertRaises(ValueError):
            container.put_many(outer, [(["gsys.bfres", "cap_JpJa"], bytes(bad))])

    def test_xor_diff(self):
        sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
        import build_images
        import image_diff
        orig = Image.new("RGBA", (16, 8), (10, 20, 30, 255))
        fin = orig.copy()
        ImageDraw.Draw(fin).rectangle((2, 2, 5, 5), fill=(200, 0, 0, 255))
        diff, sha = image_diff.make(orig, fin, keep_alpha=True)
        import tempfile
        with tempfile.TemporaryDirectory() as d:
            Path(d, "x.xor.z").write_bytes(diff)
            out = build_images.op_xor(orig, {"data": "x.xor.z", "sha1": sha}, Path(d))
        self.assertEqual(out.tobytes(), fin.tobytes())

    def test_tga_roundtrip(self):
        w, h = 8, 4
        hdr = bytes([0, 0, 2]) + bytes(9) + struct.pack("<HHBB", w, h, 24, 0)
        raw = hdr + bytes(range(w * h * 3)) + b"TRUEVISION-XFILE.\0"
        im = texture.decode_tga(raw)
        self.assertEqual(texture.encode_tga_like(raw, im), raw)

    def test_master_restore(self):
        """a master comes back pixel-identical from its diff and the original; an edited master file is used as is"""
        import hashlib
        import tempfile
        import zlib
        sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
        import build_images
        w, h = 8, 4
        raw = bytes([0, 0, 2]) + bytes(9) + struct.pack("<HHBB", w, h, 32, 8) + bytes(range(w * h * 4)) + b"TRUEVISION-XFILE.\0"
        orig = texture.decode_tga(raw).convert("RGBA")
        master = orig.copy()
        ImageDraw.Draw(master).rectangle((1, 1, 3, 2), fill=(250, 10, 10, 255))
        sha = hashlib.sha1(master.tobytes()).hexdigest()
        with tempfile.TemporaryDirectory() as d:
            d = Path(d)
            (d / "src/00050010/10062000/meta").mkdir(parents=True)
            (d / "src/00050010/10062000/meta/bootTvTex.tga").write_bytes(raw)
            (d / "diff").mkdir()
            (d / "diff/m.xor.z").write_bytes(zlib.compress(build_images.xor_bytes(orig.tobytes(), master.tobytes())))
            spec = {"id": "t", "master": "app/m.png", "master_sha1": sha, "size": [w, h], "_file": "meta/bootTvTex.tga",
                    "bases": [{"title": "{T}", "file": "meta/bootTvTex.tga", "source": [],
                               "diffs": {hashlib.sha1(raw).hexdigest(): "diff/m.xor.z"}}]}
            out = build_images.master_picture(spec, "00050010-10062000", [d / "src"], None, d, {})
            self.assertEqual(out.tobytes(), master.tobytes())
            (d / "masters/app").mkdir(parents=True)
            edited = master.copy()
            edited.putpixel((0, 0), (1, 2, 3, 255))
            edited.save(d / "masters/app/m.png")
            out = build_images.master_picture(spec, "00050010-10062000", [d / "src"], d / "masters", d, {})
            self.assertEqual(out.tobytes(), edited.tobytes())
            self.assertTrue(out.info.get("edited"))


if __name__ == "__main__":
    unittest.main()
