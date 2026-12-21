"""Find Korean manual lines and titles that start left of where the original's ink started (a half-width ｢ placed
where a full-width 「 stood, a line placed at the x Nintendo chose for a hanging 「 or for the side bearing of り ...).

  python -I tools/manual_hang.py --orig <original.bfma> --new <built.bfma> --lang JPN_ja --fonts <folder> [--tol 2]

Left edge of a line = x of its first visible glyph + the glyph's left side bearing (xMin, read from the fonts here,
Hangul from CafeKr.ttf and the rest from CafeStd.ttf like tools/manual.py), or the left edge of an in-line picture or
link it begins with (one tools/manual.py attached, or a picture that ends just before the first glyph). A Korean line
is compared with the original lines of its box that start within 0.6 em of it (the column it took its place from),
or with the leftmost original line of the box when none does. Head markers (※, ・, ♦, ❶ ...) are the first glyph of
their line and count like any other. Titles: the first run's x + its first glyph's xMin, against the same title in
the original (the contents list draws the same records). Exit 1 when something starts more than --tol layout units
further left.
"""
from __future__ import annotations

import argparse
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import container  # noqa: E402
import manual as M  # noqa: E402
import manual_overlap as O  # noqa: E402


class Ink:
    """left side bearing of a character in em (None = blank glyph), same font choice as manual.Metrics"""

    def __init__(self, fonts: Path):
        from fontTools.ttLib import TTFont
        self.f = []
        for name in ("CafeStd.ttf", "CafeKr.ttf"):
            t = TTFont(str(fonts / name), lazy=True)
            self.f.append((t.getBestCmap(), t["glyf"], t["head"].unitsPerEm))
        self.cache: dict = {}

    def lead(self, c: str) -> float | None:
        if c not in self.cache:
            o = ord(c)
            order = (1, 0) if 0xAC00 <= o <= 0xD7A3 or 0x3131 <= o <= 0x318E or 0x1100 <= o <= 0x11FF else (0, 1)
            v = None if c.strip() == "" else 0.0  # a character no font has: its cell start
            for i in order:
                cmap, gl, upm = self.f[i]
                g = cmap.get(o)
                if g:
                    v = gl[g].xMin / upm if gl[g].numberOfContours else None
                    break
            self.cache[c] = v
        return self.cache[c]


def text_ink(x: float, text: str, fx: float, cs: float, ink: Ink, m) -> tuple[float, str] | None:
    """(ink x, character) of the first visible character of a run starting at x, None when it has none"""
    for c in text:
        lb = ink.lead(c)
        if lb is not None:
            return x + lb * fx, c
        x += m.adv(c) * fx + cs
    return None


def line_left(ln, off: tuple, pics: list, ink: Ink, m) -> tuple[float, float, str, float] | None:
    """(start x, left edge, what starts the line, font width), page coordinates"""
    recs = [r for r in ln.runs if isinstance(r, M.Rec)]
    fx = recs[0].fx
    if isinstance(ln.runs[0], tuple) and ln.runs[0][0] == "link":
        x = off[0] + M.line_start(ln)
        return x, x, "[link]", fx
    for r in recs:
        hit = text_ink(r.x, r.text, r.fx, r.cs, ink, m)
        if not hit:
            continue
        x0, x, top = off[0] + r.x, off[0] + hit[0], -(off[1] + ln.y)
        # a picture that ends just before the ink belongs to the line (an in-line icon, wherever the text is: which
        # pictures tools/manual.py attaches depends on the text position, so they are found again here)
        for x_0, y_0, x_1, y_1 in pics:
            if x - 0.8 * r.fx <= x_1 <= x and y_1 - y_0 <= 1.6 * r.fy and min(y_1, top + r.fy) - max(y_0, top) > 0.5 * r.fy:
                return x_0, x_0, "[picture]", fx
        return x0, x, hit[1], fx
    return None


def box_lines(boxes: dict, pics: dict, ink: Ink, m) -> dict:
    """{"Page_NNN/Box": [(start x, left edge, first character, font width, line text)]}, page coordinates"""
    out = {}
    for k, b in boxes.items():
        rows = []
        pp = list(pics.get(b.page, {}).values())
        for ln in b.lines:
            hit = line_left(ln, b.off, pp, ink, m)
            if hit:
                rows.append(hit + ("".join(r.text if isinstance(r, M.Rec) else f"[{r[0]}]" for r in ln.runs),))
        out[k] = rows
    return out


def check_boxes(orig: dict, new: dict, tol: float) -> list[tuple]:
    """-> [(box, line no, Korean left edge, reference, how, line text)]"""
    found = []
    for k, lines in new.items():
        if k not in orig or not orig[k] or lines == orig[k]:
            continue
        box_min = min(o[1] for o in orig[k])
        for j, (s, left, _c, _fx, t) in enumerate(lines):
            near = [o[1] for o in orig[k] if abs(o[0] - s) <= 0.6 * o[3]]
            ref, how = (min(near), "column") if near else (box_min, "box")
            if left < ref - tol:
                found.append((k, j, round(left, 1), round(ref, 1), how, t))
    return found


def title_ink(text: str, tag: bytes, ink: Ink, m) -> float | None:
    t, (x, _y, fw, _fh, cs) = M.title_runs(text, tag)[0]
    hit = text_ink(x, t, fw, cs, ink, m)
    return hit[0] if hit else None


def check_titles(orig: dict, new: dict, ink: Ink, m, tol: float) -> list[tuple]:
    found = []
    for k, (text, tag) in new.items():
        if k not in orig or not tag or not orig[k][1] or (text, tag) == orig[k]:
            continue
        o, n = title_ink(*orig[k], ink, m), title_ink(text, tag, ink, m)
        if o is not None and n is not None and n < o - tol:
            found.append((k, 0, round(n, 1), round(o, 1), "title", text))
    return found


def run(orig: bytes, new: bytes, lang: str, m, ink: Ink, tol: float) -> list[tuple]:
    b0, t0, _ = M.load(orig, lang, m)
    b1, t1, _ = M.load(new, lang, m)
    return check_titles(t0, t1, ink, m, tol) + check_boxes(box_lines(b0, O.page_pics(orig, lang), ink, m),
                                                           box_lines(b1, O.page_pics(new, lang), ink, m), tol)


def main() -> int:
    container.require_oead()
    sys.stdout.reconfigure(encoding="utf-8")
    ap = argparse.ArgumentParser()
    ap.add_argument("--orig", type=Path, required=True)
    ap.add_argument("--new", type=Path, required=True)
    ap.add_argument("--lang", required=True, help="JPN_ja, USA_en, EUR_en, ...")
    ap.add_argument("--fonts", type=Path, required=True, help="folder with CafeStd.ttf and CafeKr.ttf")
    ap.add_argument("--tol", type=float, default=2.0, help="report lines that start more than this many layout units further left")
    a = ap.parse_args()
    found = run(a.orig.read_bytes(), a.new.read_bytes(), a.lang, M.Metrics(a.fonts), Ink(a.fonts), a.tol)
    for k, j, n, o, how, t in found:
        print(f"{k}\tline {j}\tko {n}\t{how} {o}\t{o - n:.1f}\t{t}")
    print(f"{a.orig.name} {a.lang}: {len(found)} sticking out")
    return 1 if found else 0


if __name__ == "__main__":
    raise SystemExit(main())
