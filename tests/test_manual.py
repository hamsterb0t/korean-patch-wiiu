"""Synthetic tests for tools/manual.py (no Nintendo data).  Run: python -I -m unittest discover -s tests"""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
sys.path.insert(0, str(Path(__file__).resolve().parent))
from sarcfix import HAVE_OEAD, NEED_OEAD, oead  # noqa: E402  (oead 는 SARC 목록·쓰기 시험에만 필요)
import manual as M  # noqa: E402

BLACK = "3c3c3c0000000000"
BLUE = "0096c80000000000"


class EmMetrics(M.Metrics):
    """every glyph 1 em wide, a space 0.5 em"""
    def __init__(self):
        pass

    def adv(self, c):
        return 0.5 if c in " \xa0" else 1.0


class RecordTest(unittest.TestCase):
    def test_roundtrip(self):
        recs = [M.Rec(-48.5, 641.75, 22.25, 28.0, -0.75, BLACK, "電源をON"),
                M.Rec(0.0, -6.0, 21.875, 28.0, 0.0, "646464000000abcd", ""),
                M.Rec(3.0, -46.0, 21.875, 28.0, 0.5, BLUE, "を押す")]
        b = M.write_recs(recs)
        self.assertEqual(b[:4], b"\0\1\0\0")
        self.assertEqual(M.read_recs(b), recs)
        self.assertEqual(M.write_recs(M.read_recs(b)), b)


class TitleTest(unittest.TestCase):
    """titles with furigana have one record per run; the viewer stops when the counts exceed the text"""
    @staticmethod
    def rec(n, x, y, fw, fh):
        import struct
        return b"\1" + struct.pack(">I5f", n, x, y, fw, fh, 0) + bytes.fromhex("3c3c3c0000000000")

    def test_furigana(self):
        m, text = EmMetrics(), "種類しゅるいの"
        tag = self.rec(2, -4, 34, 40, 51.2) + self.rec(4, 0, 48, 18.5, 23.5) + self.rec(1, 76, 34, 40, 51.2)
        runs = M.title_runs(text, tag)
        self.assertEqual([t for t, _ in runs], ["種類", "しゅるい", "の"])
        self.assertEqual(M.title_width(runs, m), 120)                       # without the reading
        new, s = M.build_title("종류", tag, 120, m)
        self.assertEqual((new, s), (self.rec(2, -4, 34, 40, 51.2), 1.0))    # one record, the count is the text's
        self.assertEqual(M.title_runs("종류", new)[0][0], "종류")
        new, s = M.build_title("종류와이름", tag, 160, m)                    # 200 wide: font 0.8, same place
        self.assertEqual(M.title_runs("종류와이름", new)[0][1][:4], M.title_runs("종류와이름", self.rec(5, -4, 34, 32, 51.2 * .8))[0][1][:4])
        self.assertAlmostEqual(s, 0.8)

    def test_bad_counts(self):
        with self.assertRaises(ValueError):
            M.title_runs("종류", self.rec(2, 0, 34, 40, 51.2) + self.rec(4, 0, 48, 18.5, 23.5))


@unittest.skipUnless(HAVE_OEAD, NEED_OEAD)
class CloneTest(unittest.TestCase):
    def test_clone_group(self):
        import zlib
        
        def sarc(files):
            w = oead.SarcWriter(oead.Endianness.Big)
            for n, d in files.items():
                w.files[n] = d
            return bytes(w.write()[1])
        en_ts = zlib.compress(sarc({"Page_000_middle_textset_A.bin": b"ko"}))
        fr_ts = zlib.compress(sarc({"Page_000_middle_textset_B.bin": b"french text"}))
        en_tx = zlib.compress(sarc({"timg/a.bflim": b"tex"}))
        info = b"<bfmaInfo>USA_en USA_fr</bfmaInfo>"
        bfma = sarc({"BfmaInfo.xml": info, "USA_en_textset.arc": en_ts, "USA_en_texture.arc": en_tx,
                     "USA_fr_textset.arc": fr_ts, "USA_fr_jpeg.arc": b"j"})
        rep: dict = {}
        out = M.clone_group(bfma, "USA_en", ["USA_fr"], rep)
        top = {f.name: bytes(f.data) for f in oead.Sarc(out).get_files()}
        self.assertEqual(top["USA_fr_textset.arc"], en_ts)       # replaced by the English (Korean) arc
        self.assertEqual(top["USA_fr_texture.arc"], en_tx)       # added: the copied layout may use it
        self.assertEqual(top["USA_en_textset.arc"], en_ts)
        self.assertEqual(top["USA_fr_jpeg.arc"], b"j")           # target-only arc stays
        self.assertEqual(top["BfmaInfo.xml"], info)
        self.assertEqual(rep["cloned"], {"USA_en": ["USA_fr"]})
        self.assertEqual(M.groups(out), ["USA_en", "USA_fr"])
        self.assertEqual(M.clone_group(bfma, "USA_en", [], {}), bfma)


@unittest.skipUnless(HAVE_OEAD, NEED_OEAD)
class JpegTest(unittest.TestCase):
    """screen pictures: the master restored from original XOR diff goes into every group's same-named JPEG"""
    def test_apply_jpegs(self):
        import hashlib
        import io
        import tempfile
        import zlib
        from PIL import Image, ImageDraw

        def sarc(files):
            w = oead.SarcWriter(oead.Endianness.Big)
            for n, d in files.items():
                w.files[n] = d
            return bytes(w.write()[1])

        def jpg(colour, q=80, ss=2):
            b = io.BytesIO()
            Image.new("RGB", (48, 32), colour).save(b, "JPEG", quality=q, subsampling=ss)
            return b.getvalue()
        orig, other, small = jpg((200, 40, 40)), jpg((10, 10, 200)), jpg((0, 0, 0), 60)
        small = io.BytesIO()
        Image.new("RGB", (24, 16), "white").save(small, "JPEG")
        ja = zlib.compress(sarc({"caps_A.jpg": orig, "caps_B.jpg": other}))
        common = sarc({"caps_A.jpg": orig, "caps_C.jpg": small.getvalue()})
        bfma = sarc({"BfmaInfo.xml": b"x", "JPN_ja_jpeg.arc": ja, "Common_jpeg.arc": common})
        master = Image.new("RGB", (48, 32), (200, 40, 40))
        ImageDraw.Draw(master).rectangle([4, 4, 30, 20], fill="white")
        o = Image.open(io.BytesIO(orig)).convert("RGB")
        with tempfile.TemporaryDirectory() as td:
            rd = Path(td)
            (rd / "diff").mkdir()
            (rd / "diff/a.xor.z").write_bytes(zlib.compress(
                (int.from_bytes(o.tobytes(), "big") ^ int.from_bytes(master.tobytes(), "big")).to_bytes(48 * 32 * 3, "big")))
            specs = [{"manual": "wup", "file": "caps_A.jpg", "master": "m/a.png", "master_sha1": M.rgb_sha(master),
                      "size": [48, 32], "diffs": {hashlib.sha1(orig).hexdigest(): "diff/a.xor.z"}},
                     {"manual": "wup", "file": "caps_C.jpg", "master": "m/c.png", "master_sha1": "0" * 40,
                      "size": [48, 32], "diffs": {}}]
            rep: dict = {}
            out = M.apply_jpegs(bfma, "wup", specs, None, rd, rep)
            self.assertEqual(M.apply_jpegs(bfma, "chat", specs, None, rd, {}), bfma)  # other manual: untouched
        self.assertEqual(sorted(rep["jpeg"]), ["Common_jpeg.arc/caps_A.jpg", "JPN_ja_jpeg.arc/caps_A.jpg"])
        self.assertEqual(rep["jpeg_no_diff"], ["Common_jpeg.arc/caps_C.jpg"])
        got = {(a, f): d for a, f, d in M.jpegs(out)}
        self.assertEqual(got[("JPN_ja_jpeg.arc", "caps_B.jpg")], other)
        self.assertEqual(got[("Common_jpeg.arc", "caps_C.jpg")], small.getvalue())
        for a in ("JPN_ja_jpeg.arc", "Common_jpeg.arc"):
            new = Image.open(io.BytesIO(got[(a, "caps_A.jpg")]))
            self.assertEqual(new.format, "JPEG")
            self.assertEqual(new.quantization, Image.open(io.BytesIO(orig)).quantization)  # same tables
            self.assertGreater(new.convert("RGB").getpixel((15, 12))[1], 200)  # the white box is there
            self.assertLess(new.convert("RGB").getpixel((40, 28))[1], 90)


class MarkupTest(unittest.TestCase):
    def test_atoms(self):
        at = M.atoms("가[c:0096c8]나[/c][b:e040][link]다", BLACK)
        self.assertEqual([(k, v, c) for k, v, c in at],
                         [("c", "가", BLACK), ("c", "나", BLUE), ("c", "", BLACK), ("link", None, BLACK),
                          ("c", "다", BLACK)])

    def test_src_of_marker_link_colour(self):
        ln1 = M.Line(0.0, [M.Rec(0, 0, 10, 14, 0, BLACK, "※"), M.Rec(10, 0, 10, 14, 0, BLACK, ""),
                           M.Rec(14, 0, 10, 14, 0, BLACK, "あい"), ("link", "_JumpToPage04_00", 60.0),
                           M.Rec(130, 0, 10, 14, 0, BLUE, "う")])
        P = M.Para([ln1], marker=ln1.runs[:2], body_x=14, first_x=14)
        self.assertEqual(M.src_of(P), "※\tあい[link][c:0096c8]う[b:e040][/c]")


class LayoutTest(unittest.TestCase):
    def test_wrap_at_spaces_and_links(self):
        m = EmMetrics()
        at = M.atoms("가나 다라 마바[link]사", BLACK)
        lines = M.layout_para(at, 0, 0, 60, 10, 0, m, [30])
        texts = ["".join(v for _, k, v, _, _ in ln if k == "c") for ln in lines]
        self.assertEqual(texts, ["가나 다라 ", "마바사"])
        link = [a for ln in lines for a in ln if a[1] == "link"][0]
        self.assertEqual((link[0], link[4]), (20, 30))  # after 마바 (20 px), keeps the gap width

    def test_long_word_breaks_by_character(self):
        m = EmMetrics()
        lines = M.layout_para(M.atoms("가 나다라마바사아", BLACK), 0, 0, 40, 10, 0, m, [])
        self.assertEqual(["".join(a[2] for a in ln) for ln in lines], ["가 나다", "라마바사", "아"])

    def test_no_line_starts_with_closing_punctuation(self):
        m = EmMetrics()
        lines = M.layout_para(M.atoms("가나다라.", BLACK), 0, 0, 40, 10, 0, m, [])
        self.assertEqual(["".join(a[2] for a in ln) for ln in lines], ["가나다라."])

    def test_emit_runs_and_link_centre(self):
        m = EmMetrics()
        placed = M.layout_para(M.atoms("가[c:0096c8]나[/c][link]다 ", BLACK), 5, 5, 500, 10, 0, m, [40])[0]
        recs, links = M.emit(placed, -40.0, 10, 14, 0)
        self.assertEqual([(r.x, r.text, r.col) for r in recs], [(5, "가", BLACK), (15, "나", BLUE), (65, "다", BLACK)])
        self.assertEqual(links, [("link", 45.0, -47.0)])


class ParagraphTest(unittest.TestCase):
    @staticmethod
    def line(y, *runs):
        return M.Line(y, [M.Rec(x, y, 10, 14, 0, BLACK, t) if isinstance(t, str) else t for x, t in runs])

    def test_short_english_line_in_sentence_is_soft(self):
        m = EmMetrics()
        lines = [self.line(0, (0, "To avoid accidents,")), self.line(-20, (0, "injuries and damage.")),
                 self.line(-40, (0, "Next thing")), self.line(-60, (0, "Other paragraph"))]
        paras = M.paragraphs(lines, 300, m)
        self.assertEqual([len(P.lines) for P in paras], [1, 1, 1, 1])
        self.assertEqual([P.soft for P in paras], [True, False, False, False])

    def test_build_box_joins_soft_paragraphs(self):
        m = EmMetrics()
        lines = [self.line(0, (0, "To avoid accidents,")), self.line(-20, (0, "injuries and damage."))]
        paras = M.paragraphs(lines, 300, m)
        box = M.Box("000", "T", [r for ln in lines for r in ln.runs], lines, paras, 300, (0, 0), 20)
        rep = {}
        recs, _ = M.build_box(box, "사고와\n부상을 막습니다.", m, rep)
        self.assertEqual(rep.get("soft_joined"), 1)
        self.assertEqual({r.y for r in recs}, {0})  # one Korean line
        self.assertEqual("".join(r.text for r in recs), "사고와 부상을 막습니다.")

    def test_empty_run_after_link_is_not_a_marker(self):
        m = EmMetrics()
        ln = self.line(0, (0, "Remote Controls "), (0, ("link", "_JumpInPage01_00", 200.0, 80.0, "lay")),
                       (240, ""), (0, ("link", "_JumpInPage01_01", 280.0, 80.0, "lay")))
        P = M.paragraphs([ln], 320, m)[0]
        self.assertEqual(P.marker, [])
        mk = self.line(0, (0, "※"), (10, ""), (14, "あい"))
        self.assertEqual(len(M.paragraphs([mk], 320, m)[0].marker), 2)


if __name__ == "__main__":
    unittest.main()
