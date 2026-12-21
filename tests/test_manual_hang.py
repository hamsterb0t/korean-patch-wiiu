"""Synthetic tests: Korean manual text starts where the original's ink started (tools/manual.py col_start / ink_fix /
build_title) and tools/manual_hang.py finds what sticks out.  Run: python -I -m unittest discover -s tests"""
import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import manual as M  # noqa: E402
import manual_hang as H  # noqa: E402

BLACK = "3c3c3c0000000000"
LEAD = {"「": 0.6, "｢": 0.1, "り": 0.2, "A": 0.0, " ": None}  # left side bearings in em; everything else 0.05


class BearingMetrics(M.Metrics):
    """every glyph 1 em wide (a space 0.5), side bearings from LEAD"""
    def __init__(self):
        pass

    def adv(self, c):
        return 0.5 if c == " " else 1.0

    def lead(self, c):
        return LEAD.get(c, 0.05)


def tag(n, x, fw=40.0):
    return b"\1" + struct.pack(">I5f", n, x, 34, fw, 51.2, 0) + bytes.fromhex(BLACK)


class InkPlacementTest(unittest.TestCase):
    def test_col_start_uses_the_ink(self):
        m = BearingMetrics()
        # a hanging 「 (x 7.5, ink 7.5 + 0.6 * 20 = 19.5) and a line Nintendo moved left for the bearing of り
        self.assertAlmostEqual(M.col_start([M.Rec(7.5, 0, 20, 28, 0, BLACK, "「設定」")], m), 19.5 - 0.05 * 20)
        self.assertAlmostEqual(M.col_start([M.Rec(17.0, 0, 20, 28, 0, BLACK, "りと")], m), 21.0 - 0.05 * 20)
        # empty spacer runs and leading spaces are skipped; a picture before the text keeps its left edge
        self.assertAlmostEqual(M.col_start([M.Rec(0, 0, 20, 28, 0, BLACK, ""), M.Rec(8, 0, 20, 28, 0, BLACK, " 가")], m),
                               8 + 10 + 0.05 * 20 - 0.05 * 20)
        self.assertAlmostEqual(M.col_start([("img", "P", 10, 30, "lay"), M.Rec(40, 0, 20, 28, 0, BLACK, "가")], m), 10)

    def test_paragraph_body_from_ink(self):
        m = BearingMetrics()
        lines = [M.Line(0, [M.Rec(7.5, 0, 20, 28, 0, BLACK, "「設定」を選ぶと、画面が")]),
                 M.Line(-40, [M.Rec(17.0, -40, 20, 28, 0, BLACK, "りと")])]
        P = M.paragraphs(lines, 247.5, m)[0]
        self.assertAlmostEqual(P.first_x, 18.5)   # the Korean ｢ or 가 does not stick out of the column
        self.assertAlmostEqual(P.body_x, 20.0)

    def test_layout_moves_other_first_glyphs(self):
        m = BearingMetrics()
        placed = M.layout_para(M.atoms("｢가｣ 나", BLACK), 20.0, 20.0, 500, 20, 0, m, [])
        self.assertAlmostEqual(placed[0][0][0], 20.0 + (0.05 - 0.1) * 20)  # ｢ ink at 21, where a Hangul ink would be

    def test_title_ink(self):
        m = BearingMetrics()
        new, s = M.build_title("｢안전｣", tag(4, -24.0), 1000, m, "「安全」")
        x = struct.unpack_from(">f", new, 5)[0]
        self.assertAlmostEqual(x + 0.1 * 40, -24.0 + 0.6 * 40, places=4)   # -4: the ink where the 「 ink was
        new, s = M.build_title("가나", tag(2, -4.0), 1000, m, "りと")
        self.assertAlmostEqual(struct.unpack_from(">f", new, 5)[0] + 0.05 * 40, -4.0 + 0.2 * 40, places=4)


class CheckerTest(unittest.TestCase):
    def test_boxes(self):
        orig = {"Page_001/B": [(7.5, 19.5, "「", 20, "「設定」"), (19.0, 20.0, "設", 20, "設定")]}
        bad = {"Page_001/B": [(7.5, 9.5, "｢", 20, "｢설정｣"), (19.0, 20.0, "설", 20, "설정")]}
        good = {"Page_001/B": [(18.5, 20.5, "｢", 20, "｢설정｣"), (19.0, 20.0, "설", 20, "설정")]}
        found = H.check_boxes(orig, bad, 2.0)
        self.assertEqual([(f[0], f[1], f[2], f[3]) for f in found], [("Page_001/B", 0, 9.5, 19.5)])
        self.assertEqual(H.check_boxes(orig, good, 2.0), [])

    def test_titles(self):
        m, ink = BearingMetrics(), BearingMetrics()
        orig = {"Page_001/title_T": ("「安全」", tag(4, -24.0))}
        self.assertEqual(len(H.check_titles(orig, {"Page_001/title_T": ("｢안전｣", tag(4, -24.0))}, ink, m, 2.0)), 1)
        self.assertEqual(H.check_titles(orig, {"Page_001/title_T": ("｢안전｣", tag(4, -4.0))}, ink, m, 2.0), [])


class BulletTest(unittest.TestCase):
    """list items written as text (・ with no empty run after it): each line that begins with one is a new item"""
    def test_each_bullet_line_is_an_item(self):
        m = BearingMetrics()
        lines = [M.Line(0, [M.Rec(0, 0, 20, 28, 0, BLACK, "・セーブデータを整理する")]),
                 M.Line(-40, [M.Rec(0, -40, 20, 28, 0, BLACK, "・初期化する")])]
        paras = M.paragraphs(lines, 240, m)   # the first line is full: before, both lines were one paragraph
        self.assertEqual(len(paras), 2)
        self.assertAlmostEqual(paras[0].body_x, 20.0)  # a wrapped Korean item goes on under its text, not the dot

    def test_designer_break_inside_an_item(self):
        m = BearingMetrics()
        lines = [M.Line(0, [M.Rec(0, 0, 20, 28, 0, BLACK, "・If Non-HDMI is")]),       # short: the designer broke it
                 M.Line(-40, [M.Rec(20, -40, 20, 28, 0, BLACK, "Settings, sound will still come")]),
                 M.Line(-80, [M.Rec(0, -80, 20, 28, 0, BLACK, "・If you select")])]
        paras = M.paragraphs(lines, 660, m)
        self.assertEqual([len(P.lines) for P in paras], [2, 1])
        self.assertAlmostEqual(paras[0].body_x, 20.0)

    def test_spread_single_line_gets_the_box_spacing(self):
        m = BearingMetrics()
        recs = [M.Rec(0, 0, 20, 28, 4.0, BLACK, "フレンドを選んで、"),
                M.Rec(0, -40, 20, 28, 1.0, BLACK, "発信で相手を呼び出し"), M.Rec(0, -80, 20, 28, 0.0, BLACK, "ます。")]
        lines = M.lines_of(recs)
        box = M.Box("001", "B", recs, lines, M.paragraphs(lines, 250, m), 250, (0, 0), 40)
        out, _ = M.build_box(box, "친구를 선택하고\n발신으로 상대를 호출합니다.", m, {})
        self.assertEqual(out[0].cs, 0.0)


if __name__ == "__main__":
    unittest.main()
