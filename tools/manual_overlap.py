"""Find Korean manual lines that run into a picture or another text box although the original did not
(tools/manual.py may widen a one-line box up to its text pane).

  python -I tools/manual_overlap.py --orig <original.bfma> --new <built.bfma> --lang JPN_ja --fonts <folder> [--min 3]

Geometry only: positions and sizes come from the layouts, glyph widths from the system fonts. Pictures the original
text already touched (table cells, balloons, backgrounds) are skipped, and so are in-line pictures that move with the
text. Exit 1 when something overlaps.
"""
from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import container  # noqa: E402
import manual as M  # noqa: E402


def depth(a: tuple, b: tuple) -> float:
    """how far two (x0, y0, x1, y1) boxes run into each other (the smaller of both directions), 0 = apart"""
    return max(min(a[2], b[2]) - max(a[0], b[0]), 0.0) if min(a[3], b[3]) - max(a[1], b[1]) > 0.25 * (a[3] - a[1]) else 0.0


def line_rects(box, m) -> list[tuple[tuple, str]]:
    """[((x0, y0, x1, y1), text)] of the visible lines, page coordinates, y downwards"""
    out = []
    for ln in box.lines:
        recs = [r for r in ln.runs if isinstance(r, M.Rec) and r.text.strip()]
        if not recs:
            continue
        top = -(box.off[1] + ln.y)
        out.append(((box.off[0] + min(r.x for r in recs), top, box.off[0] + max(M.run_end(r, m) for r in recs),
                     top + max(r.fy for r in recs)), "".join(r.text for r in recs)))
    return out


def page_pics(bfma: bytes, lang: str) -> dict:
    """{page: {(layout, pane): rect}} of the numbered middle layouts"""
    out: dict = {}
    for n, d in M.arc(bfma, f"{lang}_middle.arc").items():
        mm = re.match(r"blyt/Page_(\d+)_middle_(\w+)\.bflyt$", n)
        if not mm or mm.group(2) in ("link", "info", "bg"):
            continue
        for i, p in enumerate(M.panes(d)):
            if p.kind == "pic1":
                x, y = p.abs[0], -p.abs[1]
                out.setdefault(mm.group(1), {})[(n, p.name, i)] = (x, y, x + p.w, y + p.h)  # origin top left
    return out


def check(orig: dict, new: dict, inline: dict, pics0: dict, pics1: dict, least: float) -> list[tuple]:
    """orig/new {"Page_NNN/Box": [(rect, text)]}; inline {"Page_NNN/Box": {(layout, pane)}}
    -> [(box, "picture"|"text", other, depth, line text)]"""
    found = []
    for k, lines in new.items():
        if k not in orig or lines == orig[k]:
            continue
        pg = k.split("/")[0]
        old = [r for r, _ in orig[k]]
        for key, rect in pics1.get(pg[5:], {}).items():
            if key[:2] in inline.get(k, ()):
                continue
            was = pics0.get(pg[5:], {}).get(key)
            d0 = max((depth(o, was) for o in old), default=0.0) if was else 0.0
            d, t = max(((depth(r, rect), t) for r, t in lines), default=(0.0, ""))
            if d0 < 1 and d >= least:
                found.append((k, "picture", f"{key[0]}:{key[1]}", round(d, 1), t))
        for k2, lines2 in new.items():
            if k2 == k or k2.split("/")[0] != pg or k2 not in orig or (k2 < k and orig[k2] != lines2):
                continue
            d0 = max((depth(a, b) for a in old for b, _ in orig[k2]), default=0.0)
            d, t = max(((depth(a, b), t) for a, t in lines for b, _ in lines2), default=(0.0, ""))
            if d0 < 1 and d >= least:
                found.append((k, "text", k2, round(d, 1), t))
    return found


def run(orig: bytes, new: bytes, lang: str, m, least: float) -> list[tuple]:
    b0, _, _ = M.load(orig, lang, m)
    b1, _, _ = M.load(new, lang, m)
    inline = {k: {(x[4], x[1]) for x in M.orig_link_pos(b) if x[0] == "img"} for k, b in b0.items()}
    return check({k: line_rects(b, m) for k, b in b0.items()}, {k: line_rects(b, m) for k, b in b1.items()},
                 inline, page_pics(orig, lang), page_pics(new, lang), least)


def main() -> int:
    container.require_oead()
    sys.stdout.reconfigure(encoding="utf-8")
    ap = argparse.ArgumentParser()
    ap.add_argument("--orig", type=Path, required=True)
    ap.add_argument("--new", type=Path, required=True)
    ap.add_argument("--lang", required=True, help="JPN_ja, USA_en, EUR_en, ...")
    ap.add_argument("--fonts", type=Path, required=True, help="folder with CafeStd.ttf and CafeKr.ttf")
    ap.add_argument("--min", type=float, default=3.0, help="report overlaps of at least this many layout units")
    a = ap.parse_args()
    found = run(a.orig.read_bytes(), a.new.read_bytes(), a.lang, M.Metrics(a.fonts), a.min)
    for k, kind, other, d, t in found:
        print(f"{k}\t{kind}\t{other}\t{d}\t{t}")
    print(f"{a.orig.name} {a.lang}: {len(found)} overlaps")
    return 1 if found else 0


if __name__ == "__main__":
    raise SystemExit(main())
