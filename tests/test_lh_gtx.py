"""Synthetic tests for LH compression (tools/lh.py, Nintendo TVii *.arc.lh) and GFD 'Gfx2' textures
(Nintendo TVii week_*.gfx) — no Nintendo data.  Run: python -I -m unittest discover -s tests"""
import random
import struct
import sys
import unittest
from pathlib import Path

from PIL import Image, ImageDraw

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import lh  # noqa: E402
import texture  # noqa: E402

import container  # noqa: E402  (Yaz0 이 아니면 oead 없이 돈다)
sys.path.insert(0, str(Path(__file__).resolve().parent))
from sarcfix import make_sarc  # noqa: E402

# frozen output of lh.compress(b"abcabcabcabcX") — guards the bit layout against regressions
# (header 0x40|13<<8, 9-bit tree, 5-bit tree, codes MSB-first, 4-byte padding)
VECTOR_PLAIN = b"abcabcabcabcX"
VECTOR = bytes.fromhex("400d0000030000602026231c1b0058308000000000c00400e3580000")


def make_gfd(w: int, h: int, fmt: int, tilemode: int, data: bytes | None = None) -> bytes:
    """GFD (.gtx) with one surface: file header, surface block 0x0B, image block 0x0C, end block"""
    tm, ew, eh, pitch, ah, bpp, blk = texture.surface_layout(fmt, w, h, tilemode)
    size = pitch * ah * bpp // 8
    if data is None:
        data = bytes(size)
    surf = struct.pack(">16I", 1, w, h, 1, 1, fmt, 0, 1, size, 0, 0, 0, tilemode, 0, 0x200, pitch)
    surf += bytes(0x9C - len(surf))

    def block(typ, body):
        return b"BLK{" + struct.pack(">7I", 0x20, 1, 0, typ, len(body), 0, 0) + body

    head = b"Gfx2" + struct.pack(">7I", 0x20, 7, 1, 2, 1, 0, 0)
    return head + block(0x0B, surf) + block(0x0C, data) + block(0x01, b"")


class LHTest(unittest.TestCase):
    def roundtrip(self, data: bytes):
        c = lh.compress(data)
        self.assertEqual(c[0], 0x40)
        self.assertEqual(struct.unpack("<I", c[:4])[0] >> 8, len(data))
        self.assertEqual(len(c) % 4, 0)
        self.assertTrue(lh.looks_like(c))
        self.assertEqual(lh.decompress(c), data)
        return c

    def test_roundtrip_kinds(self):
        rnd = random.Random(5)
        self.roundtrip(b"A")                                   # one symbol: tree needs a dummy leaf
        self.roundtrip(bytes(5000))                            # long runs: 258-byte overlapping copies
        self.roundtrip(bytes(rnd.randrange(256) for _ in range(3000)))   # all 256 literals
        text = b"".join(rnd.choice([b"SARC", b"FLIM", b"timg/", b"\x00\x00", b"BLK{"]) for _ in range(4000))
        self.roundtrip(text)
        far = bytes(rnd.randrange(256) for _ in range(300))
        self.roundtrip(far + bytes(rnd.randrange(256) for _ in range(40000)) + far)  # beyond the 32 KiB window

    def test_vector(self):
        self.assertEqual(lh.decompress(VECTOR), VECTOR_PLAIN)
        self.assertEqual(self.roundtrip(VECTOR_PLAIN), VECTOR)

    def test_tree_offsets_in_range(self):
        rnd = random.Random(9)
        data = bytes(min(255, int(rnd.expovariate(0.03))) for _ in range(20000))
        for w, maxoff in ((lh.A_BITS, 127), (lh.B_BITS, 7)):
            freq = {}
            for b in data:
                freq[b] = freq.get(b, 0) + 1
            tab = lh._layout(lh._huff_tree(freq), w) or lh._layout(lh._chain_tree(freq), w)
            self.assertIsNotNone(tab)
        self.roundtrip(data)

    def test_rejects_garbage(self):
        self.assertFalse(lh.looks_like(b"Yaz0" + bytes(60)))
        with self.assertRaises(lh.LHError):
            lh.decompress(b"\x40\x10\x00\x00" + bytes(4))

    def test_container_sarc_in_lh(self):
        sarc = make_sarc({"timg/a^s.bflim": bytes(range(256)) * 4, "blyt/x.bflyt": b"FLYT" + bytes(60)})
        raw = lh.compress(sarc)
        self.assertEqual(sorted(container.members(raw)), ["blyt/x.bflyt", "timg/a^s.bflim"])
        new = bytes(reversed(bytes(range(256)))) * 4
        out = container.put(raw, ["timg/a^s.bflim"], new)
        self.assertEqual(out[0], 0x40)
        self.assertEqual(container.get(out, ["timg/a^s.bflim"]), new)
        self.assertEqual(container.get(out, ["blyt/x.bflyt"]), b"FLYT" + bytes(60))
        self.assertEqual(container.put(raw, ["timg/a^s.bflim"], bytes(range(256)) * 4), raw)  # unchanged


class GTXTest(unittest.TestCase):
    def test_gfd_detected_decoded_encoded(self):
        for tm in (1, 4):
            raw = make_gfd(16, 24, 0x34, tm)       # BC4, like week_*.gfx
            self.assertTrue(texture.is_gtx(raw))
            self.assertEqual(texture.size_of(raw), (16, 24))
            im = texture.decode_any(raw)           # used to fall through to the TGA reader
            self.assertEqual(im.size, (16, 24))
            pic = Image.new("RGBA", (16, 24), (0, 0, 0, 255))
            ImageDraw.Draw(pic).rectangle((4, 4, 11, 19), fill=(255, 255, 255, 255))
            enc = texture.encode_like(raw, pic)
            self.assertEqual(len(enc), len(raw))
            s0, s1 = texture.gtx_surfaces(raw)[0], texture.gtx_surfaces(enc)[0]
            self.assertEqual(enc[:s0["data_pos"]], raw[:s0["data_pos"]])          # headers kept
            self.assertEqual(enc[s0["data_pos"] + s0["data_size"]:], raw[s0["data_pos"] + s0["data_size"]:])
            self.assertEqual(s1["data_pos"], s0["data_pos"])
            self.assertEqual(texture.decode_any(enc).tobytes(), pic.tobytes())
            self.assertEqual(texture.encode_like(enc, texture.decode_any(enc)), enc)  # unchanged blocks kept

    def test_mips_refused(self):
        raw = bytearray(make_gfd(8, 8, 0x34, 1))
        struct.pack_into(">I", raw, 0x40 + 16, 2)  # surface 'mips' field
        with self.assertRaises(ValueError):
            texture.encode_gtx_like(bytes(raw), Image.new("RGBA", (8, 8)))


if __name__ == "__main__":
    unittest.main()
