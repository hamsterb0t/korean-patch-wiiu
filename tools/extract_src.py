"""Collect the unique Japanese source strings of every JPN system title (for the v2 clean-room
translation). Reads ONLY Nintendo's original files (the user's own backup or the CDN), never
any existing patch.

Output (private, contains Japanese text — never commit):
  <out>/src_all.json  = [{"id", "ja", "n", "where": ["<title>/<msbt>::<label>", ...up to 5]}]
  <out>/occurrences.json = {"<title>/<msbt>::<label>": id}

  python -I tools/extract_src.py --ja "<orig storage_mlc>" --out ../work
"""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from msbt import Msbt, iter_msbt_in_szs, to_markup, visible_text  # noqa: E402


def main() -> int:
    sys.stdout.reconfigure(encoding="utf-8")
    ap = argparse.ArgumentParser()
    ap.add_argument("--ja", type=Path, required=True)
    ap.add_argument("--out", type=Path, required=True)
    a = ap.parse_args()
    a.out.mkdir(parents=True, exist_ok=True)
    ids: dict[str, int] = {}
    items: list[dict] = []
    occ: dict[str, int] = {}
    for szs in sorted(a.ja.glob("sys/title/*/*/content/*/*/AllMessage.szs")):
        parts = szs.relative_to(a.ja).parts
        title = f"{parts[2]}-{parts[3]}".lower()
        for path, data in iter_msbt_in_szs(szs.read_bytes()):
            m = Msbt.parse(data)
            for label, raw in m.by_label().items():
                mk = to_markup(raw, m.big_endian)
                if not visible_text(raw, m.big_endian).strip():
                    continue
                key = f"{title}/{path}::{label}"
                i = ids.get(mk)
                if i is None:
                    i = ids[mk] = len(items)
                    items.append({"id": i, "ja": mk, "n": 0, "where": []})
                it = items[i]
                it["n"] += 1
                if len(it["where"]) < 5:
                    it["where"].append(key)
                occ[key] = i
    (a.out / "src_all.json").write_text(json.dumps(items, ensure_ascii=False, indent=0), encoding="utf-8")
    (a.out / "occurrences.json").write_text(json.dumps(occ, ensure_ascii=False), encoding="utf-8")
    chars = sum(len(i["ja"]) for i in items)
    print(f"unique strings {len(items)}, occurrences {len(occ)}, chars {chars}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
