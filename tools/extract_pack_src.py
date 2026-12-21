"""Collect the Japanese source strings of the packages that carry their own messages
(HOME Menu button menu Hbm.pack, error viewer erreula.pack) and the app names in meta.xml,
for the v2 clean-room translation. Reads only Nintendo's originals.

Output dir (private) gets the same layout as extract_src.py, so tools/v2_batches.py works on it:
  src_all.json, occurrences.json  (keys: "<pack-key>/<msbt>::<label>"  or  "meta/<title>::<field>")
  batch_00.json (Hbm + meta names), batch_01.json (erreula)

  python -I tools/extract_pack_src.py --hbm <Hbm.pack> --erreula <erreula.pack> \
      --meta "<orig storage_mlc>" --out ../work/pack
"""
from __future__ import annotations

import argparse
import json
import re
import sys
from pathlib import Path

import oead

sys.path.insert(0, str(Path(__file__).resolve().parent))
from msbt import Msbt, iter_msbt_in_szs, to_markup, visible_text  # noqa: E402

PACKS = {"hbm": "JpJapanese/Message/HBMMessage.szs", "erreula": "JpJapanese/Message/MsgMessage.szs"}
META_FIELDS = ("longname_ja", "shortname_ja")


def main() -> int:
    sys.stdout.reconfigure(encoding="utf-8")
    ap = argparse.ArgumentParser()
    ap.add_argument("--hbm", type=Path, required=True)
    ap.add_argument("--erreula", type=Path, required=True)
    ap.add_argument("--meta", type=Path, action="append", default=[], help="storage_mlc roots with sys/title/*/*/meta/meta.xml")
    ap.add_argument("--out", type=Path, required=True)
    a = ap.parse_args()
    a.out.mkdir(parents=True, exist_ok=True)
    items: list[dict] = []
    ids: dict[str, int] = {}
    occ: dict[str, int] = {}
    batches: dict[int, list] = {0: [], 1: []}

    def add(key: str, mk: str, batch: int) -> None:
        i = ids.get(mk)
        if i is None:
            i = ids[mk] = len(items)
            items.append({"id": i, "ja": mk, "n": 0, "where": []})
            batches[batch].append(i)
        it = items[i]
        it["n"] += 1
        if len(it["where"]) < 5:
            it["where"].append(key)
        occ[key] = i

    for name, path in (("hbm", a.hbm), ("erreula", a.erreula)):
        sarc = oead.Sarc(path.read_bytes())
        data = bytes(sarc.get_file(PACKS[name]).data)
        for msbt_path, d in iter_msbt_in_szs(data):
            m = Msbt.parse(d)
            for label, raw in m.by_label().items():
                if visible_text(raw, m.big_endian).strip():
                    add(f"{name}/{msbt_path}::{label}", to_markup(raw, m.big_endian), 0 if name == "hbm" else 1)
    metas = [a.hbm.parents[3] / "meta" / "meta.xml"]
    for root in a.meta:
        metas += sorted(root.glob("sys/title/*/*/meta/meta.xml"))
    for mf in metas:
        if not mf.exists():
            continue
        title = "-".join(mf.parts[-4:-2]).lower() if "title" in mf.parts else "hbm"
        x = mf.read_text(encoding="utf-8-sig")
        for field in META_FIELDS:
            mt = re.search(rf"<{field}[^>]*>([^<]*)<", x)
            if mt and mt.group(1).strip():
                add(f"meta/{title}::{field}", mt.group(1), 0)

    by_id = {i["id"]: i for i in items}
    (a.out / "src_all.json").write_text(json.dumps(items, ensure_ascii=False, indent=0), encoding="utf-8")
    (a.out / "occurrences.json").write_text(json.dumps(occ, ensure_ascii=False), encoding="utf-8")
    for n, ids_ in batches.items():
        b = [{"id": i, "ja": by_id[i]["ja"], "where": by_id[i]["where"][:3]} for i in ids_]
        (a.out / f"batch_{n:02d}.json").write_text(json.dumps(b, ensure_ascii=False, indent=0), encoding="utf-8")
    print(f"unique {len(items)}, occurrences {len(occ)}, batches " + ", ".join(f"{k}:{len(v)}" for k, v in batches.items()))
    return 0


if __name__ == "__main__":
    sys.exit(main())
