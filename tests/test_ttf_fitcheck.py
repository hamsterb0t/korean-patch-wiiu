"""Width measuring without fontTools or oead: tools/ttf.py on a synthetic TrueType file and the text
helpers of tools/fitcheck.py (markup -> lines, measure, label -> text box).
Run: python -I -m unittest discover -s tests"""
import struct
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import bflyt  # noqa: E402  (oead 없으면 bflyt.oead = None; 이 시험은 SARC·Yaz0 를 쓰지 않음)
import fitcheck  # noqa: E402
import ttf  # noqa: E402


def cmap4(segs):
    """segs: [(start, end, delta, glyph ids or None)] + the 0xFFFF end segment"""
    segs = list(segs) + [(0xFFFF, 0xFFFF, 1, None)]
    n = len(segs)
    ends = [e for _, e, _, _ in segs]
    starts = [s for s, _, _, _ in segs]
    deltas = [d for _, _, d, _ in segs]
    arrays, ros = b"", []
    for i, (s, e, d, gids) in enumerate(segs):
        if gids is None:
            ros.append(0)
        else:   # offset from this idRangeOffset entry to its glyphs
            ros.append(2 * (n - i) + len(arrays))
            arrays += struct.pack(f">{len(gids)}H", *gids)
    body = struct.pack(">HHHH", 2 * n, 0, 0, 0)
    body += struct.pack(f">{n}H", *ends) + b"\0\0" + struct.pack(f">{n}H", *starts)
    body += struct.pack(f">{n}h", *deltas) + struct.pack(f">{n}H", *ros) + arrays
    return struct.pack(">HHH", 4, 6 + len(body), 0) + body


def cmap12(groups):
    body = b"".join(struct.pack(">III", *g) for g in groups)
    return struct.pack(">HHIII", 12, 0, 16 + len(body), 0, len(groups)) + body


def font_bytes(advances, subtables, upem=1000) -> bytes:
    head = bytes(18) + struct.pack(">H", upem) + bytes(54 - 20)
    hhea = bytes(4) + struct.pack(">hhh", 880, -120, 0) + bytes(34 - 10) + struct.pack(">H", len(advances))
    hmtx = b"".join(struct.pack(">Hh", a, 0) for a in advances)
    cm = struct.pack(">HH", 0, len(subtables))
    off = 4 + 8 * len(subtables)
    recs, blobs = b"", b""
    for pid, eid, sub in subtables:
        recs += struct.pack(">HHI", pid, eid, off + len(blobs))
        blobs += sub
    tables = {"cmap": cm + recs + blobs, "head": head, "hhea": hhea, "hmtx": hmtx}
    out = struct.pack(">IHHHH", 0x00010000, len(tables), 0, 0, 0)
    pos = 12 + 16 * len(tables)
    dirs, data = b"", b""
    for tag, t in tables.items():
        t += bytes(-len(t) % 4)
        dirs += struct.pack(">4sIII", tag.encode(), 0, pos + len(data), len(t))
        data += t
    return out + dirs + data


class FontFile:
    def __init__(self, raw):
        self.dir = tempfile.TemporaryDirectory()
        self.path = Path(self.dir.name) / "t.ttf"
        self.path.write_bytes(raw)

    def __enter__(self):
        return ttf.Font(self.path)

    def __exit__(self, *a):
        self.dir.cleanup()


# glyphs 1-3 = A B C (delta), 4-5 = 가 각 (glyph array); advances 500/600/700/800 for glyphs 0-3,
# and glyphs 4-5 lie past numberOfHMetrics, so they take the last advance (800)
ADV = [500, 600, 700, 800]
FMT4 = cmap4([(0x41, 0x43, 1 - 0x41, None), (0xAC00, 0xAC01, 0, [4, 5])])


class TtfTest(unittest.TestCase):
    def test_format4_delta_and_glyph_array(self):
        with FontFile(font_bytes(ADV, [(3, 1, FMT4)])) as f:
            self.assertEqual((f.upem, f.ascent, f.descent), (1000, 880, -120))
            self.assertEqual({k: f.cmap[k] for k in (0x41, 0x42, 0x43, 0xAC00, 0xAC01)},
                             {0x41: 1, 0x42: 2, 0x43: 3, 0xAC00: 4, 0xAC01: 5})
            self.assertNotIn(0xFFFF, f.cmap)
            self.assertEqual(f.advance("B"), 0.7)        # glyph 2 -> 700
            self.assertEqual(f.advance("각"), 0.8)       # past numberOfHMetrics -> last advance
            self.assertFalse(f.has("Z"))
            self.assertEqual(f.advance("Z"), 1.0)       # missing glyph counts as a full em

    def test_format12_preferred(self):
        sub12 = cmap12([(0x41, 0x41, 3), (0x1F600, 0x1F601, 1)])
        with FontFile(font_bytes(ADV, [(3, 1, FMT4), (3, 10, sub12)])) as f:
            self.assertEqual(f.cmap[0x41], 3)
            self.assertEqual(f.cmap[0x1F601], 2)
            self.assertNotIn(0xAC00, f.cmap)              # only the first subtable that maps anything


class PaneStub:
    def __init__(self, name, kind="txt1", w=100.0, fsx=10.0, part=""):
        self.name, self.kind, self.w, self.fsx, self.fsy, self.char_space = name, kind, w, fsx, fsx, 0.0
        self.part, self.overrides = part, {}


class FitcheckTextTest(unittest.TestCase):
    def test_lines_of_tags_size_and_placeholders(self):
        lines = fitcheck.lines_of("가{0:2:0096}나\n{2:1:}님{{x}}{/2:1}")
        self.assertEqual(lines[0], [("가", 1.0), ("나", 1.5)])
        self.assertEqual(lines[1], [("\x006.0", 1.5), ("님", 1.5), ("{", 1.5), ("x", 1.5), ("}", 1.5)])

    def test_end_tag_is_not_a_placeholder(self):
        self.assertEqual(fitcheck.lines_of("{/1:0}가"), [[("가", 1.0)]])

    def test_measure(self):
        with FontFile(font_bytes(ADV, [(3, 1, FMT4)])) as f:
            w, h, n = fitcheck.measure("AB\nC{1:0:}", f, fsx=10, fsy=20, cs=1, ls=4)
        # A 0.6 em, B 0.7, C 0.8, number placeholder 2 em; fsx 10, one char_space between glyphs
        self.assertEqual(n, 2)
        self.assertAlmostEqual(w, max(6 + 7 + 1, 8 + 20 + 1))
        self.assertAlmostEqual(h, 20 + 20 + 4)

    def test_find_by_name_variants(self):
        panes = [PaneStub("T_Title_00"), PaneStub("T_Body"), PaneStub("T_Text_01")]
        self.assertIs(fitcheck._find(panes, "T_Body"), panes[1])
        self.assertIs(fitcheck._find(panes, "@TBody"), panes[1])           # underscores ignored
        self.assertIs(fitcheck._find(panes, "T_Title"), panes[0])          # prefix + '_'
        self.assertIs(fitcheck._find(panes, "Text1"), panes[2])            # letter + number
        self.assertIsNone(fitcheck._find(panes, "Nothing"))

    def test_resolve_through_part_with_override(self):
        inner = bflyt.Layout("Button", 0, 0, [], {"T_Label": PaneStub("T_Label")})
        part = PaneStub("L_Ok", kind="prt1", part="Button")
        part.overrides = {"T_Label": PaneStub("T_Label", w=55.0)}
        outer = bflyt.Layout("Dialog", 0, 0, [], {"T_Msg": PaneStub("T_Msg"), "L_Ok": part})
        layouts = {"Button": inner, "Dialog": outer}
        self.assertEqual(fitcheck.resolve(layouts, outer, "L_Ok_T_Label").w, 55.0)
        self.assertIs(fitcheck.resolve(layouts, outer, "T_Msg_PG01"), outer.panes["T_Msg"])


if __name__ == "__main__":
    unittest.main()
