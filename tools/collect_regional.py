"""Collect the strings of the USA/EUR builds that the Japanese-based translation cannot cover
(label missing in the JPN tables, or the English original uses a different tag layout), with the
ENGLISH original as source, for a clean-room translation.

Output (private, contains English source): <out>/src_all.json, occurrences.json, batch_XX.json
(same layout as extract_src.py, so tools/v2_batches.py works; occurrences key = "<jp title>/<msbt>::<label>").
After translation, `v2_batches.py merge --dir <out> --out translations/overlay` gives overlay tables
that port_region.py merges over the JPN-based ones.

  python -I tools/collect_regional.py --cdn ../work/cdn/wiiu --translations translations --out ../work/regional
"""
from __future__ import annotations

import argparse
import json
import re
import sys
from pathlib import Path

import oead

sys.path.insert(0, str(Path(__file__).resolve().parent))
from msbt import Msbt, iter_msbt_in_szs, tag_signature, to_markup, visible_text, from_markup  # noqa: E402
from port_region import TITLES, load_table, target_tid  # noqa: E402

WORD = re.compile(r"[A-Za-z]{3,}")


def main() -> int:
    sys.stdout.reconfigure(encoding="utf-8")
    ap = argparse.ArgumentParser()
    ap.add_argument("--cdn", type=Path, required=True)
    ap.add_argument("--translations", type=Path, required=True)
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--chars", type=int, default=14000)
    a = ap.parse_args()
    a.out.mkdir(parents=True, exist_ok=True)
    items: list[dict] = []
    ids: dict[str, int] = {}
    occ: dict[str, int] = {}
    for jp in TITLES:
        table = load_table(a.translations, jp)
        jp_key = jp.replace("/", "-")
        for region, lang in (("USA", "UsEnglish"), ("EUR", "EuEnglish")):
            tid = target_tid(jp, region)
            for szs in sorted((a.cdn / tid / "files").glob(f"content/{lang}/*/AllMessage.szs")):
                for path, data in iter_msbt_in_szs(szs.read_bytes()):
                    m = Msbt.parse(data)
                    for label, raw in m.by_label().items():
                        text = visible_text(raw, m.big_endian)
                        if not WORD.search(text):
                            continue
                        entry = table.get(path, {}).get(label)
                        if entry:
                            ko = from_markup(entry["ko"], m.big_endian)
                            if sorted(tag_signature(ko)) == sorted(tag_signature(raw)):
                                continue
                        key = f"{jp_key}/{path}::{label}"
                        if key in occ:
                            continue
                        mk = to_markup(raw, m.big_endian)
                        i = ids.get(mk)
                        if i is None:
                            i = ids[mk] = len(items)
                            items.append({"id": i, "ja": mk, "n": 0, "where": [], "had_jp": bool(entry)})
                        items[i]["n"] += 1
                        if len(items[i]["where"]) < 5:
                            items[i]["where"].append(f"{region}:{key}")
                        occ[key] = i
    (a.out / "src_all.json").write_text(json.dumps(items, ensure_ascii=False, indent=0), encoding="utf-8")
    (a.out / "occurrences.json").write_text(json.dumps(occ, ensure_ascii=False), encoding="utf-8")
    batches, cur, size = [], [], 0
    for it in sorted(items, key=lambda i: i["where"][0]):
        if cur and size + len(it["ja"]) > a.chars:
            batches.append(cur)
            cur, size = [], 0
        cur.append({"id": it["id"], "en": it["ja"], "where": it["where"][:3], "jp_label_exists": it["had_jp"]})
        size += len(it["ja"])
    if cur:
        batches.append(cur)
    for n, b in enumerate(batches):
        (a.out / f"batch_{n:02d}.json").write_text(json.dumps(b, ensure_ascii=False, indent=0), encoding="utf-8")
    print(f"unique {len(items)} (label existed in JPN but tags differ: {sum(i['had_jp'] for i in items)}), "
          f"occurrences {len(occ)}, chars {sum(len(i['ja']) for i in items)}, batches {[len(b) for b in batches]}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
