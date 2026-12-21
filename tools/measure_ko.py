"""Line widths (em) of Korean strings with the patched system font, for fixing overflow.

  python -I tools/measure_ko.py --font <CafeStd.ttf> --todo ../work/fit_todo.json [--id 123] [--text "..."]
Each todo item has "max_em": the widest line allowed (box width, or original width x 1.15 for dialogs).
Control tags {..} are ignored for width; {0:2:xx} size tags are not applied here (approximate).
"""
from __future__ import annotations

import argparse
import json
import re
import sys
from pathlib import Path

from PIL import ImageFont

TAG = re.compile(r"\{/?\d+:\d+(?::[0-9a-f]*)?\}")


def widths(font, s: str) -> list[float]:
    return [round(font.getlength(TAG.sub("", line)) / 100, 2) for line in s.split("\n")]


def main() -> int:
    sys.stdout.reconfigure(encoding="utf-8")
    ap = argparse.ArgumentParser()
    ap.add_argument("--font", required=True)
    ap.add_argument("--todo", type=Path)
    ap.add_argument("--id", type=int)
    ap.add_argument("--text")
    ap.add_argument("--max", type=float)
    a = ap.parse_args()
    font = ImageFont.truetype(a.font, 100)
    if a.text is not None:
        w = widths(font, a.text.replace("\n", "\n"))
        print(w, "max", max(w), ("OK" if a.max is None or max(w) <= a.max else f"OVER (limit {a.max})"))
        return 0
    for t in json.loads(a.todo.read_text(encoding="utf-8")):
        if a.id is not None and t["id"] != a.id:
            continue
        w = widths(font, t["ko"])
        print(t["id"], t["kind"], "limit", t["max_em"], "now", w, "OK" if max(w) <= t["max_em"] else "OVER")
    return 0


if __name__ == "__main__":
    sys.exit(main())
