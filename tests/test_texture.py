"""GX2 texture encode/decode on synthetic surfaces (tools/texture.py) — needs only Pillow, no oead and
no Nintendo data.  Run: python -I -m unittest discover -s tests"""
import random
import struct
import sys
import unittest
from pathlib import Path

from PIL import Image, ImageDraw

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import texture  # noqa: E402

LINEAR = {0x01: "L", 0x02: "LA", 0x07: "LA", 0x08: "RGBA", 0x0A: "RGBA", 0x0B: "RGBA",
          0x19: "RGBA", 0x1A: "RGBA"}
BLOCK = {0x31: "RGBA", 0x32: "RGBA", 0x33: "RGBA", 0x34: "L", 0x35: "LA"}
TILEMODES = (1, 2, 4)


def surface(fmt, w, h, tm, seed):
    """random bytes of the size the layout needs = a valid surface of any content"""
    _, ew, eh, pitch, ah, bpp, _ = texture.surface_layout(fmt, w, h, tm)
    rnd = random.Random(seed)
    return bytes(rnd.randrange(256) for _ in range(pitch * ah * bpp // 8))


def px(im: Image.Image) -> list:
    b = im.convert("RGBA").tobytes()
    return [tuple(b[i:i + 4]) for i in range(0, len(b), 4)]


def mixed(a: Image.Image, b: Image.Image, x: int) -> Image.Image:
    """left of x from a, the rest from b"""
    out = a.copy()
    out.paste(b.crop((x, 0, b.width, b.height)), (x, 0))
    return out


class LayoutTest(unittest.TestCase):
    def test_swizzle_inverts_deswizzle(self):
        for fmt in list(LINEAR) + list(BLOCK):
            for tm in TILEMODES:
                for swz in (0, 0x100, 0x500):
                    w, h = 40, 24
                    data = surface(fmt, w, h, tm, fmt * 7 + tm)
                    lin = texture.deswizzle(fmt, w, h, tm, swz, data)[0]
                    back = texture.swizzle(fmt, w, h, tm, swz, lin, len(data), base=data)
                    self.assertEqual(back, data, (hex(fmt), tm, swz))

    def test_addresses_are_distinct(self):
        for fmt in (0x01, 0x1A, 0x31, 0x33):
            for tm in TILEMODES:
                tmode, ew, eh, p, ah, bpp, _ = texture.surface_layout(fmt, 64, 64, tm)
                a = texture._addrs(tmode, bpp, p, 0, ew, eh)
                self.assertEqual(len(set(a)), len(a), (hex(fmt), tm))
                self.assertLessEqual(max(a) + bpp // 8, p * ah * bpp // 8)


class LinearFormatTest(unittest.TestCase):
    def test_changed_pixels_roundtrip_exactly(self):
        """every linear format: a picture made of decodable pixels comes back pixel for pixel"""
        for fmt, chan in LINEAR.items():
            for tm in TILEMODES:
                w, h = 24, 16
                orig = surface(fmt, w, h, tm, fmt + tm)
                other = surface(fmt, w, h, tm, 1000 + fmt + tm)
                a = texture.decode_surface(fmt, w, h, tm, 0, orig, chan)
                b = texture.decode_surface(fmt, w, h, tm, 0, other, chan)
                want = mixed(a, b, 9)
                for keep in (True, False):
                    enc = texture.encode_surface_like(fmt, w, h, tm, 0, chan, orig, want, keep)
                    self.assertEqual(len(enc), len(orig))
                    got = texture.decode_surface(fmt, w, h, tm, 0, enc, chan)
                    self.assertEqual(px(got), px(want), (hex(fmt), tm, keep))

    def test_unchanged_pixels_keep_original_bytes(self):
        """bits that decoding drops (R10G10B10A2 low bits, RGBX's X byte) stay when the pixel is unchanged"""
        for fmt, chan in ((0x19, "RGBA"), (0x1A, "RGBX")):
            w, h = 16, 8
            orig = surface(fmt, w, h, 2, fmt)
            im = texture.decode_surface(fmt, w, h, 2, 0, orig, chan)
            self.assertEqual(texture.encode_surface_like(fmt, w, h, 2, 0, chan, orig, im), orig)

    def test_nearest_value_for_other_pixels(self):
        im = Image.new("RGBA", (8, 8), (200, 100, 50, 255))
        for fmt in (0x08, 0x0A, 0x0B, 0x19):
            data = texture.encode_surface_like(fmt, 8, 8, 1, 0, "RGBA", surface(fmt, 8, 8, 1, 3), im, False)
            px = texture.decode_surface(fmt, 8, 8, 1, 0, data, "RGBA").getpixel((3, 3))
            for got, want in zip(px[:3], (200, 100, 50)):
                self.assertLessEqual(abs(got - want), 9, hex(fmt))
            self.assertEqual(px[3], 255, hex(fmt))


    def test_grey_formats_take_luma(self):
        im = Image.new("RGBA", (8, 8), (200, 40, 90, 255))
        grey = im.convert("L").getpixel((0, 0))
        for fmt, chan in ((0x01, "L"), (0x01, "RGBA"), (0x07, "LA"), (0x02, "LA"), (0x02, "LA4")):
            data = texture.encode_surface_like(fmt, 8, 8, 1, 0, chan, surface(fmt, 8, 8, 1, 2), im, False)
            got = texture.decode_surface(fmt, 8, 8, 1, 0, data, chan).getpixel((0, 0))
            self.assertLessEqual(abs(got[0] - grey), 8, hex(fmt))


class BlockFormatTest(unittest.TestCase):
    def test_unchanged_blocks_kept_and_new_blocks_close(self):
        for fmt, chan in BLOCK.items():
            w, h = 32, 16
            orig = surface(fmt, w, h, 4, fmt)
            a = texture.decode_surface(fmt, w, h, 4, 0, orig, chan)
            b = Image.new("RGBA", (w, h), (90, 90, 90, 255))
            want = mixed(a, b, 16)
            enc = texture.encode_surface_like(fmt, w, h, 4, 0, chan, orig, want)
            got = texture.decode_surface(fmt, w, h, 4, 0, enc, chan)
            self.assertEqual(px(got.crop((0, 0, 16, h))), px(a.crop((0, 0, 16, h))),
                             hex(fmt))
            for p in px(got.crop((16, 0, w, h))):
                self.assertLessEqual(abs(p[0] - 90), 8, hex(fmt))

    def test_bc1_keeps_transparency(self):
        """glyphs drawn on a transparent BC1 texture: the background stays transparent"""
        im = Image.new("RGBA", (32, 16), (0, 0, 0, 0))
        ImageDraw.Draw(im).rectangle((3, 3, 20, 10), fill=(255, 255, 255, 255))
        orig = surface(0x31, 32, 16, 4, 5)
        enc = texture.encode_surface_like(0x31, 32, 16, 4, 0, "RGBA", orig, im, False)
        got = texture.decode_surface(0x31, 32, 16, 4, 0, enc, "RGBA")
        for (x, y), p in zip(((0, 0), (31, 15), (2, 2), (21, 11)), map(got.getpixel, ((0, 0), (31, 15), (2, 2), (21, 11)))):
            self.assertEqual(p[3], 0, (x, y))
        self.assertEqual(got.getpixel((10, 6)), (255, 255, 255, 255))

    def test_bc1_all_transparent_and_opaque_blocks(self):
        clear = [(0, 0, 0, 0)] * 16
        self.assertEqual(texture._enc_bc1_alpha(clear)[4:], b"\xff\xff\xff\xff")
        two = [(255, 0, 0, 255)] * 8 + [(0, 0, 255, 255)] * 4 + [(0, 0, 0, 0)] * 4
        blk = texture._enc_bc1_alpha(two)
        c0, c1, _ = struct.unpack("<HHI", blk)
        self.assertLessEqual(c0, c1)            # 3-colour mode
        out = texture.decode_blocks("BC1", blk, 1, 1, "RGBA")
        self.assertEqual(out.getpixel((0, 0)), (255, 0, 0, 255))
        self.assertEqual(out.getpixel((0, 2)), (0, 0, 255, 255))
        self.assertEqual(out.getpixel((3, 3))[3], 0)

    def test_bc2_alpha_levels(self):
        im = Image.new("RGBA", (8, 4))
        for x in range(8):
            for y in range(4):
                im.putpixel((x, y), (255, 128, 0, (x * 4 + y) % 16 * 17))
        enc = texture.encode_blocks("BC2", im)
        got = texture.decode_blocks("BC2", enc, 2, 1, "RGBA")
        self.assertEqual([p[3] for p in px(got)], [p[3] for p in px(im)])


class FileFormatTest(unittest.TestCase):
    def flim(self, fmt, w, h, tm=4, be=True):
        gfmt = texture.FLIM[fmt][0]
        data = surface(gfmt, w, h, tm, fmt)
        e = ">" if be else "<"
        head = b"FLIM" + (b"\xfe\xff" if be else b"\xff\xfe") + struct.pack(e + "HIIHH", 0x14, 0x02020000, 0, 1, 0)
        imag = b"imag" + struct.pack(e + "IHHHBBI", 0x10, w, h, 0x200, fmt, tm, len(data))
        return data + head + imag

    def test_flim_parse_and_encode_like(self):
        for fmt in (0x00, 0x05, 0x07, 0x09, 0x0C, 0x0E, 0x11):
            raw = self.flim(fmt, 24, 12)
            info = texture.parse_flim(raw)
            self.assertEqual((info["w"], info["h"], info["fmt"]), (24, 12, fmt))
            im = texture.decode_any(raw)
            self.assertEqual(texture.size_of(raw), (24, 12))
            self.assertEqual(texture.encode_like(raw, im), raw, hex(fmt))   # unchanged -> same bytes

    def test_flim_little_endian(self):
        raw = self.flim(0x09, 16, 8, tm=1, be=False)
        self.assertEqual(texture.parse_flim(raw)["w"], 16)

    def test_not_flim(self):
        with self.assertRaises(ValueError):
            texture.parse_flim(bytes(64))

    def test_tga_orientation(self):
        im = Image.new("RGBA", (5, 3), (0, 0, 0, 255))
        im.putpixel((0, 0), (255, 0, 0, 255))
        for desc in (0x08, 0x28):          # bottom-left / top-left origin
            raw = bytearray(18) + bytes(5 * 3 * 4) + b"TRAILER"
            raw[2], raw[16], raw[17] = 2, 32, desc
            raw[12:16] = struct.pack("<HH", 5, 3)
            new = texture.encode_tga_like(bytes(raw), im)
            self.assertTrue(new.endswith(b"TRAILER"))
            self.assertEqual(texture.decode_tga(new).getpixel((0, 0)), (255, 0, 0, 255))

    def test_size_mismatch_refused(self):
        with self.assertRaises(ValueError):
            texture.encode_surface_like(0x1A, 8, 8, 1, 0, "RGBA", surface(0x1A, 8, 8, 1, 1), Image.new("RGBA", (4, 4)))


if __name__ == "__main__":
    unittest.main()
