"""Add Hangul to the Wii U standard system font using the Wii U's own Korean font.

Japanese (and US/EU) system apps draw text with CafeStd.ttf only; it has no Hangul, so Korean
shows as "?" (checked in Cemu). The console already ships Nintendo's Korean font CafeKr.ttf in the
same title (0005001B10042400). This tool copies the needed Hangul glyphs from CafeKr into CafeStd:
  * outlines scaled from CafeKr's 1024 units/em to CafeStd's 1000,
  * hinting instructions of the copied glyphs removed (they belong to CafeKr's own fpgm),
  * advance widths scaled the same way, cmap entries added; nothing of CafeStd is changed.
With --cn (CafeCn.ttf, same title) the Chinese characters CafeStd lacks are added the same way (tools/hanzi.txt): folder
names and messages typed with the multilingual keyboard showed them as "?".
All inputs come from the user's own console/CDN download; only this script is in the repo.

Which syllables: ALL 11,172 Hangul syllables + Hangul compatibility jamo (U+3131-318E) by default —
names and nicknames the user types can contain any syllable. --ksx1001 keeps only KS X 1001 (2,350)
+ the syllables the translation tables use (smaller font, for testing).

  python -I tools/font_merge.py --std CafeStd.ttf --kr CafeKr.ttf --translations translations --out CafeStd.ttf
"""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

from fontTools.pens.recordingPen import DecomposingRecordingPen
from fontTools.pens.transformPen import TransformPen
from fontTools.pens.ttGlyphPen import TTGlyphPen
from fontTools.ttLib import TTFont


def ksx1001() -> set[int]:
    out = set()
    for b1 in range(0xB0, 0xC9):
        for b2 in range(0xA1, 0xFF):
            try:
                ch = bytes([b1, b2]).decode("euc-kr")
            except UnicodeDecodeError:
                continue
            if "가" <= ch <= "힣":
                out.add(ord(ch))
    return out


def used_in(translations: Path | None) -> set[int]:
    out: set[int] = set()
    if not translations:
        return out
    for f in translations.rglob("*.ko.json"):
        if f.name == "glossary.json":
            continue
        data = json.loads(f.read_text(encoding="utf-8"))
        # regional/<Lang>.ko.json is one flat {hash: Korean}; every other table has "strings"
        tables = data["strings"].values() if "strings" in data else [{k: {"ko": v} for k, v in data.items()}]
        for labels in tables:
            for e in labels.values():
                out.update(ord(c) for c in e["ko"] if 0xAC00 <= ord(c) <= 0xD7A3 or 0x3131 <= ord(c) <= 0x318E)
    return out


def main() -> int:
    sys.stdout.reconfigure(encoding="utf-8")
    ap = argparse.ArgumentParser()
    ap.add_argument("--std", type=Path, required=True)
    ap.add_argument("--kr", type=Path, required=True)
    ap.add_argument("--cn", type=Path, help="CafeCn.ttf: add the Chinese characters of hanzi.txt too")
    ap.add_argument("--translations", type=Path)
    ap.add_argument("--ksx1001", action="store_true", help="smaller: KS X 1001 + syllables used by the translations")
    ap.add_argument("--out", type=Path, required=True)
    a = ap.parse_args()

    # keep the original's modified time: the same inputs must give the same file (the installer compares SHA-1)
    std, kr = TTFont(a.std, recalcTimestamp=False), TTFont(a.kr)
    want = (ksx1001() | used_in(a.translations)) if a.ksx1001 else set(range(0xAC00, 0xD7A4))
    want |= set(range(0x3131, 0x318F))
    std_cmap, kr_cmap = std.getBestCmap(), kr.getBestCmap()
    want = {c for c in want if c in kr_cmap and c not in std_cmap}

    glyf, hmtx = std["glyf"], std["hmtx"]
    order = list(std.getGlyphOrder())
    added = {}
    sources = [(kr, want)]
    if a.cn:
        cn = TTFont(a.cn)
        lines = (Path(__file__).with_name("hanzi.txt")).read_text(encoding="utf-8").splitlines()
        hanzi = {ord(c) for line in lines if not line.startswith("#") for c in line}
        sources.append((cn, {c for c in hanzi if c in cn.getBestCmap() and c not in std_cmap and c not in want}))
    for font, chars in sources:
        scale = std["head"].unitsPerEm / font["head"].unitsPerEm
        glyphs, cmap = font.getGlyphSet(), font.getBestCmap()
        for cp in sorted(chars):
            src_name = cmap[cp]
            name = f"uni{cp:04X}"
            rec = DecomposingRecordingPen(glyphs)  # CafeKr uses composite glyphs -> flatten
            glyphs[src_name].draw(rec)
            pen = TTGlyphPen(None)
            rec.replay(TransformPen(pen, (scale, 0, 0, scale, 0, 0)))
            g = pen.glyph()  # new glyph has no instructions
            glyf[name] = g
            adv, _ = font["hmtx"][src_name]
            g.recalcBounds(glyf)
            hmtx[name] = (round(adv * scale), getattr(g, "xMin", 0))
            if "vmtx" in std:
                std["vmtx"][name] = (std["head"].unitsPerEm, std["head"].unitsPerEm)  # vertical: full em
            order.append(name)
            added[cp] = name
    std.setGlyphOrder(order)
    for t in std["cmap"].tables:
        if t.isUnicode():
            if t.format in (4, 12) or t.platformID == 0:
                t.cmap.update(added)
    std["maxp"].numGlyphs = len(order)
    std.save(a.out)
    check = TTFont(a.out).getBestCmap()
    missing = [c for c in added if c not in check]
    print(f"added {len(added)} glyphs (hangul {len(want)}, chinese {len(added) - len(want)}), "
          f"glyphs {len(order)}, size {a.out.stat().st_size:,} bytes, missing after save {len(missing)}")
    return 1 if missing else 0


if __name__ == "__main__":
    sys.exit(main())
