"""tools/font_merge.py on two small made-up fonts (no Nintendo data)"""
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

from fontTools.fontBuilder import FontBuilder
from fontTools.pens.ttGlyphPen import TTGlyphPen
from fontTools.ttLib import TTFont

ROOT = Path(__file__).resolve().parents[1]


def font(path: Path, upm: int, chars: str) -> None:
    names = [".notdef"] + [f"g{ord(c):04X}" for c in chars]
    pen = TTGlyphPen(None)
    pen.moveTo((0, 0)), pen.lineTo((0, upm // 2)), pen.lineTo((upm // 2, 0)), pen.closePath()
    g = pen.glyph()
    fb = FontBuilder(upm, isTTF=True)
    fb.setupGlyphOrder(names)
    fb.setupCharacterMap({ord(c): f"g{ord(c):04X}" for c in chars})
    fb.setupGlyf({n: g for n in names})
    fb.setupHorizontalMetrics({n: (upm, 0) for n in names})
    fb.setupHorizontalHeader(ascent=upm, descent=0)
    fb.setupNameTable({"familyName": "Test"})
    fb.setupOS2()
    fb.setupPost()
    fb.font["head"].modified = fb.font["head"].created = 3_000_000_000
    fb.font.recalcTimestamp = False
    fb.save(path)


class FontMergeTest(unittest.TestCase):
    def test_adds_hangul_and_is_reproducible(self):
        with tempfile.TemporaryDirectory() as t:
            t = Path(t)
            font(t / "std.ttf", 1000, "Aあ")
            font(t / "kr.ttf", 2000, "A가힣ㄱ")
            r = subprocess.run([sys.executable, "-I", str(ROOT / "tools/font_merge.py"), "--std", str(t / "std.ttf"),
                                "--kr", str(t / "kr.ttf"), "--out", str(t / "out.ttf")], capture_output=True)
            self.assertEqual(r.returncode, 0, r.stderr)
            f = TTFont(t / "out.ttf")
            cmap = f.getBestCmap()
            self.assertEqual(sorted(cmap), sorted(map(ord, "Aあ가힣ㄱ")))
            self.assertEqual(f["hmtx"][cmap[ord("가")]][0], 1000)  # scaled to the base font
            # the save time must not get into the file: package hashes are compared on the console
            self.assertEqual(f["head"].modified, 3_000_000_000)

    def test_used_in_reads_the_per_language_tables(self):
        sys.path.insert(0, str(ROOT / "tools"))
        import font_merge
        with tempfile.TemporaryDirectory() as t:
            (Path(t) / "regional").mkdir()
            (Path(t) / "a.ko.json").write_text('{"strings": {"m": {"l": {"ko": "가A"}}}}', encoding="utf-8")
            (Path(t) / "regional/UsFrench.ko.json").write_text('{"0123456789abcdef": "뷁"}', encoding="utf-8")
            self.assertEqual(font_merge.used_in(Path(t)), {ord("가"), ord("뷁")})


if __name__ == "__main__":
    unittest.main()
