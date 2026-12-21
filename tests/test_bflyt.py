"""BFLYT reader (tools/bflyt.py) on a synthetic layout — no oead, no Nintendo data.
Run: python -I -m unittest discover -s tests"""
import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import bflyt  # noqa: E402


def section(magic: bytes, body: bytes) -> bytes:
    return magic + struct.pack(">I", 8 + len(body)) + body


def pane_body(name: str, w: float, h: float, visible=True, sx=1.0, sy=1.0) -> bytes:
    """the 0x54-byte pane header minus magic/size: flags, origin, alpha, scale flag, name, user data,
    translate, rotate, scale, size"""
    b = bytes([1 if visible else 0, 0, 255, 0]) + name.encode().ljust(24, b"\0") + bytes(8)
    b += struct.pack(">3f3f2f2f", 0, 0, 0, 0, 0, 0, sx, sy, w, h)
    assert len(b) == 0x54 - 8
    return b


def txt1(name: str, text: str, font=0, w=100.0, h=20.0) -> bytes:
    enc = text.encode("utf-16-be") + b"\0\0"
    body = pane_body(name, w, h)
    # 0x54: buffer len, text len, material, font index, position, align, line align, pad
    body += struct.pack(">HHHHBBBB", len(enc), len(enc), 0, font, 4, 1, 0, 0)
    body += bytes(4)                                    # 0x60 italic / etc
    head_len = 0x80                                     # text follows the fixed part
    body += struct.pack(">I", head_len)                 # 0x64 text offset (from section start)
    body += bytes(8)                                    # 0x68 colours
    body += struct.pack(">ffff", 16.0, 18.0, 1.0, 2.0)  # 0x70 font size x/y, char/line space
    assert len(body) == head_len - 8
    return section(b"txt1", body + enc)


def prt1(name: str, part: str, override_name: str, override: bytes) -> bytes:
    body = pane_body(name, 50, 10)
    body += struct.pack(">Iff", 1, 1.5, 2.0)            # 0x54 property count, magnification
    entry_off = 0x60 + 0x28 + len(part) + 1
    entry_off += -entry_off % 4
    e = override_name.encode().ljust(24, b"\0") + bytes(4) + struct.pack(">I", entry_off) + bytes(8)
    tail = part.encode() + b"\0"
    tail += bytes(-(0x60 + 0x28 + len(tail)) % 4)
    return section(b"prt1", body + e + tail + override)


def layout() -> bytes:
    secs = [
        section(b"lyt1", bytes(4) + struct.pack(">ff", 1280.0, 720.0) + bytes(8)),
        # font name offsets count from the offset table (section start + 12)
        section(b"fnl1", struct.pack(">HH", 2, 0) + struct.pack(">II", 8, 8 + 14) + b"CafeStd.bffnt\0"
                + b"CafeKr.bffnt\0\0\0"),
        section(b"pan1", pane_body("RootPane", 1280, 720)),
        section(b"pas1", b""),
        txt1("T_Title", "설정", font=1),
        section(b"pan1", pane_body("N_Group", 400, 300, visible=False)),
        section(b"pas1", b""),
        prt1("L_Button", "Button_00", "T_Label", txt1("T_Label", "확인")),
        section(b"pae1", b""),
        section(b"pae1", b""),
    ]
    body = b"".join(secs)
    head = b"FLYT" + struct.pack(">HHIHHI", 0xFEFF, 0x14, 0x02020000, len(body) + 0x14, len(secs), 0)
    return head[:0x10] + struct.pack(">H", len(secs)) + bytes(2) + body


class BflytTest(unittest.TestCase):
    def test_move_pane(self):
        d = layout()
        m = bflyt.move_pane(d, "L_Button", (0, 0), (278, -135))
        self.assertEqual(len(m), len(d))
        i = d.index(b"L_Button") - 12 + 44
        self.assertEqual(struct.unpack(">ff", m[i:i + 8]), (278.0, -135.0))
        self.assertEqual(m[:i] + d[i:i + 8] + m[i + 8:], d)           # nothing else changed
        self.assertEqual(bflyt.move_pane(m, "L_Button", (0, 0), (278, -135)), m)   # a second build changes nothing
        with self.assertRaises(ValueError):
            bflyt.move_pane(m, "L_Button", (0, 0), (278, -140))        # not where the recipe says
        with self.assertRaises(ValueError):
            bflyt.move_pane(d, "L_None", (0, 0), (1, 1))

    def test_parse_tree_text_and_part(self):
        lay = bflyt.parse(layout(), "test")
        self.assertEqual((lay.w, lay.h), (1280.0, 720.0))
        self.assertEqual(lay.fonts, ["CafeStd.bffnt", "CafeKr.bffnt"])
        self.assertEqual(lay.root.name, "RootPane")
        t = lay.panes["T_Title"]
        self.assertEqual((t.text, t.font, t.fsx, t.fsy, t.line_space), ("설정", "CafeKr.bffnt", 16.0, 18.0, 2.0))
        self.assertIs(t.parent, lay.root)
        g = lay.panes["N_Group"]
        self.assertFalse(g.visible)
        b = lay.panes["L_Button"]
        self.assertIs(b.parent, g)
        self.assertEqual((b.part, b.magx, b.magy), ("Button_00", 1.5, 2.0))
        self.assertEqual(b.overrides["T_Label"].text, "확인")
        self.assertEqual([c.name for c in lay.root.children], ["T_Title", "N_Group"])

    def test_bad_section_size_refused(self):
        raw = bytearray(layout())
        struct.pack_into(">I", raw, 0x14 + 4, 0)     # lyt1 size 0 would loop on the same bytes
        with self.assertRaises(ValueError):
            bflyt.parse(bytes(raw), "bad")

    def test_truncated_layout_stops(self):
        raw = layout()
        lay = bflyt.parse(raw[:0x14 + 0x20 + 40], "cut")   # ends inside fnl1
        self.assertEqual((lay.w, lay.h), (1280.0, 720.0))
        self.assertEqual(lay.panes, {})


if __name__ == "__main__":
    unittest.main()
