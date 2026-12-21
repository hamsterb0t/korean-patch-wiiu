"""Korean manual text must not run over pictures or the next column (synthetic boxes, no Nintendo data)."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
sys.path.insert(0, str(Path(__file__).resolve().parent))
import manual as M  # noqa: E402
import manual_overlap as O  # noqa: E402
from test_manual import BLACK, EmMetrics  # noqa: E402


def box(lines, pics=(), right=None):
    """lines: [(x, y, text)], glyphs 10 wide / 14 high, pitch 20"""
    m = EmMetrics()
    ls = [M.Line(float(y), [M.Rec(float(x), float(y), 10.0, 14.0, 0.0, BLACK, t)]) for x, y, t in lines]
    right = right or max(M.run_end(ln.runs[-1], m) for ln in ls)
    panes = [("lay", M.Pane("pic1", n, 0, (x, y), w, h, (x, y))) for n, x, y, w, h in pics]
    return M.Box("000", "T", [r for ln in ls for r in ln.runs], ls, M.paragraphs(ls, right, m), right, (0.0, 0.0), 20.0,
                 0.0, M.beside(ls, panes, (0.0, 0.0), m))


def rects(recs):
    m = EmMetrics()
    return [(r.x, -r.y, M.run_end(r, m), -r.y + r.fy) for r in recs]


class FlowTest(unittest.TestCase):
    SRC = [(0, 0, "あ" * 17), (0, -20, "あ" * 17), (0, -40, "あ" * 17), (0, -60, "あ" * 30), (0, -80, "あ" * 30)]

    def hits(self, recs, pic):
        _, x, y, w, h = pic
        return [r for r in rects(recs) if O.depth(r, (x, -y, x + w, -y + h)) > 0]

    def test_text_stays_left_of_a_picture_then_uses_the_full_width(self):
        pic = ("P", 200.0, 0.0, 100.0, 50.0)
        b = box(self.SRC, [pic])
        self.assertEqual(len(b.pics), 1)
        recs, _ = M.build_box(b, "\n".join(["가나 다라 마바 사아 자차 카타 파하 가나 다라 마바"] + ["다라 마바"] * (len(b.paras) - 1)),
                              EmMetrics(), {})
        self.assertEqual(self.hits(recs, pic), [])
        free, _ = M.build_box(box(self.SRC), "가나 다라 마바 사아 자차 카타 파하 가나 다라 마바" + "\n다라 마바" * (len(b.paras) - 1),
                              EmMetrics(), {})
        self.assertTrue(self.hits(free, pic))  # the same text without the picture rule ran over it

    def test_picture_on_the_left_and_across(self):
        b = box(self.SRC)
        f = M.Flow(b, 0.0, 0.0, 300.0, 14.0, [(-5.0, 5.0, 100.0, -30.0, "L")])
        self.assertEqual(f.line(0), (0.0, 108.0, 300.0))
        self.assertEqual(f.line(2), (-40.0, 0.0, 300.0))
        f = M.Flow(b, 0.0, 0.0, 300.0, 14.0, [(0.0, -15.0, 300.0, -55.0, "A")])
        self.assertEqual([f.line(j)[0] for j in (0, 1, 2)], [0.0, -60.0, -80.0])  # goes on where the source did

    def test_button_under_the_text_is_not_an_obstacle(self):
        self.assertEqual(box(self.SRC, [("B", -5.0, 5.0, 310.0, 120.0)]).pics, [])

    def test_boxes_without_pictures_are_laid_out_as_before(self):
        rep = {}
        M.build_box(box(self.SRC), "가\n나", EmMetrics(), rep)
        self.assertNotIn("beside_pictures", rep)


class InlineTest(unittest.TestCase):
    def test_wide_button_in_the_middle_of_a_sentence(self):
        def lines(first):
            return [M.Line(0.0, [M.Rec(0.0, 0.0, 10.0, 14.0, 0.0, BLACK, first)]),
                    M.Line(-20.0, [M.Rec(81.0, -20.0, 10.0, 14.0, 0.0, BLACK, "を選ぶ")])]
        pic = [("lay", M.Pane("pic1", "P", 0, (0, 0), 80.0, 18.0, (0.0, -18.0)))]
        for first, kinds in (("あ" * 30, ["img", "rec"]), ("あ" * 5, ["rec"])):
            ls = lines(first)
            M.attach_imgs(ls, pic, (0.0, 0.0), EmMetrics(), {})
            self.assertEqual([r[0] if isinstance(r, tuple) else "rec" for r in ls[1].runs], kinds)


class CheckTest(unittest.TestCase):
    def test_reports_only_new_overlaps(self):
        pics = {"000": {("lay", "P", 0): (100, 0, 200, 50)}}
        old = {"Page_000/A": [((0, 0, 90, 14), "a")], "Page_000/B": [((0, 100, 50, 114), "b")],
               "Page_000/C": [((60, 100, 90, 114), "c")]}
        new = {"Page_000/A": [((0, 0, 130, 14), "가")], "Page_000/B": [((0, 100, 70, 114), "나")],
               "Page_000/C": old["Page_000/C"]}
        got = O.check(old, new, {}, pics, pics, 3)
        self.assertEqual([(g[0], g[1], g[3]) for g in got], [("Page_000/A", "picture", 30), ("Page_000/B", "text", 10)])
        self.assertEqual(O.check(old, old, {}, pics, pics, 3), [])
        self.assertEqual(O.check(old, new, {"Page_000/A": {("lay", "P")}}, pics, pics, 3)[0][0], "Page_000/B")


if __name__ == "__main__":
    unittest.main()
