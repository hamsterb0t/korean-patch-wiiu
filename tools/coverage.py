"""Count strings a regional build still shows in the original language.

For every AllMessage.szs under --out (storage_mlc layout of a port_region build) the matching
CDN original is opened and every label whose text was left unchanged is classified:
  readable  – visible text has a word of 3+ letters (Latin/Cyrillic) → a person would read it
  other     – empty, numbers, symbols, PUA button glyphs, 1–2 letter tokens
Readable left-overs are listed (unique markup + sha1 key + where) in --json so they can be
translated into translations/regional/<Lang>.ko.json.

  python -I tools/coverage.py --cdn ../work/cdn/wiiu --out dist/v1.2-USA/storage_mlc --json ../work/v12/left-USA.json
"""
from __future__ import annotations

import argparse
import collections
import hashlib
import json
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from msbt import Msbt, iter_msbt_in_szs, to_markup, visible_text  # noqa: E402

WORD = re.compile(r"[A-Za-zÀ-ÿА-яЁё]{3,}")
HANGUL = re.compile(r"[가-힣]")


def labels(data: bytes) -> dict:
    out = {}
    for name, d in iter_msbt_in_szs(data):
        m = Msbt.parse(d)
        for lb, raw in m.by_label().items():
            out[(name, lb)] = (raw, m.big_endian)
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--cdn", type=Path, required=True)
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--json", type=Path)
    a = ap.parse_args()
    left: dict = {}
    total = collections.Counter()
    print(f"{'file':60} {'labels':>6} {'korean':>6} {'readable_left':>13} {'pct':>6}")
    for p in sorted(a.out.rglob("AllMessage.szs")):
        rel = p.relative_to(a.out)
        tid = (rel.parts[2] + rel.parts[3]).upper()
        lang = rel.parts[5]
        src = next((a.cdn / tid / "files").glob(f"content/{lang}/*/AllMessage.szs"))
        import oead
        K = labels(bytes(oead.yaz0.decompress(p.read_bytes())))
        O = labels(bytes(oead.yaz0.decompress(src.read_bytes())))
        st = collections.Counter()
        for k, (raw, be) in K.items():
            st["labels"] += 1
            vis = visible_text(raw, be)
            if HANGUL.search(vis):
                st["korean"] += 1
            elif k in O and O[k][0] == raw and WORD.search(vis):
                st["readable_left"] += 1
                mk = to_markup(raw, be)
                h = hashlib.sha1(mk.encode("utf-8")).hexdigest()[:16]
                e = left.setdefault(lang, {}).setdefault(h, {"key": h, "lang": lang, "src": mk, "where": []})
                if len(e["where"]) < 6:
                    e["where"].append(f"{tid}/{k[0]}::{k[1]}")
        total.update(st)
        pct = 100 * st["korean"] / max(1, st["korean"] + st["readable_left"])
        print(f"{str(rel)[:60]:60} {st['labels']:6} {st['korean']:6} {st['readable_left']:13} {pct:6.2f}")
    pct = 100 * total["korean"] / max(1, total["korean"] + total["readable_left"])
    uniq = sum(len(v) for v in left.values())
    print(f"TOTAL labels={total['labels']} korean={total['korean']} readable_left={total['readable_left']} "
          f"({pct:.2f}% korean of readable) unique_left={uniq}")
    if a.json:
        a.json.write_text(json.dumps({lang: list(v.values()) for lang, v in left.items()}, ensure_ascii=False, indent=1),
                          encoding="utf-8")
    return 0


if __name__ == "__main__":
    sys.exit(main())
