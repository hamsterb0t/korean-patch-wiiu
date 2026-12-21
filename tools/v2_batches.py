"""v2 clean-room translation helpers.

split : src_all.json -> batch_XX.json (strings of the same app/msbt kept together, ~N chars each)
check : validate ko_XX.json against the sources (tags, line count, PUA icons, no leftover kana)
merge : ko_*.json + occurrences.json -> translations/<title>.ko.json  (same table format as translations/)

  python -I tools/v2_batches.py split --dir ../work --chars 16000
  python -I tools/v2_batches.py check --dir ../work
  python -I tools/v2_batches.py checkfile --dir ../work --file ../work/ko_03.json
  python -I tools/v2_batches.py merge --dir ../work --out translations
"""
from __future__ import annotations

import argparse
import collections
import json
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from msbt import from_markup, tokenize  # noqa: E402

TAG = re.compile(r"\{/?\d+:\d+(?::[0-9a-f]*)?\}")
# kana + kanji, but U+30FB (katakana middle dot, also used in Korean text) is allowed
KANA = re.compile("[%s-%s%s-%s%s-%s]" % (chr(0x3040), chr(0x30FA), chr(0x30FC), chr(0x30FF), chr(0x4E00), chr(0x9FFF)))
PUA = re.compile(r"[-]")


def tags(s: str) -> list[str]:
    return TAG.findall(s.replace("{{", "").replace("}}", ""))


# The terms-of-use TEXT stays in the original language (legal text; a translation would have no
# legal effect and could mislead). Its title, the agree button and the dialogs around it are translated.
KEEP_ORIGINAL = {("DeviceEula.msbt", "AgreeDeviceEula_01")}
KEEP_JA: set[int] = set()  # ids whose Japanese stays (Japanese input-method key labels)


def problem(ja: str, ko: str, sid: int | None = None) -> str | None:
    if sid in KEEP_JA and ko == ja:
        return None
    if tags(ja) != tags(ko):
        return "tags differ (count/order)"
    if ja.count("\n") != ko.count("\n"):
        return "line count differs"
    if sorted(PUA.findall(ja)) != sorted(PUA.findall(ko)):
        return "icon chars differ"
    if KANA.search(TAG.sub("", ko)):
        return "Japanese/kanji left"
    try:
        if tokenize(from_markup(ko))[1]:
            return "broken encoding"
    except Exception as e:  # noqa: BLE001
        return f"bad markup {e}"
    return None


def split(d: Path, limit: int) -> None:
    items = json.loads((d / "src_all.json").read_text(encoding="utf-8"))
    items.sort(key=lambda i: (i["where"][0].split("::")[0], i["id"]))
    batches, cur, size = [], [], 0
    for it in items:
        if cur and size + len(it["ja"]) > limit:
            batches.append(cur)
            cur, size = [], 0
        cur.append({"id": it["id"], "ja": it["ja"], "where": it["where"][:3]})
        size += len(it["ja"])
    if cur:
        batches.append(cur)
    for n, b in enumerate(batches):
        (d / f"batch_{n:02d}.json").write_text(json.dumps(b, ensure_ascii=False, indent=0), encoding="utf-8")
    print(f"{len(batches)} batches: " + ", ".join(str(len(b)) for b in batches))


def load_ko(d: Path) -> dict[int, str]:
    ko = {}
    for f in sorted(d.glob("ko_*.json")):
        for it in json.loads(f.read_text(encoding="utf-8")):
            ko[it["id"]] = it["ko"]
    return ko


def check(d: Path) -> int:
    src = {i["id"]: i["ja"] for i in json.loads((d / "src_all.json").read_text(encoding="utf-8"))}
    ko = load_ko(d)
    bad = {i: problem(src[i], k, i) for i, k in ko.items()}
    bad = {i: w for i, w in bad.items() if w}
    print(f"translated {len(ko)}/{len(src)}, problems {len(bad)}")
    for i, w in list(bad.items())[:40]:
        print(f"  {i}: {w}")
    missing = sorted(set(src) - set(ko))
    print(f"missing {len(missing)} {missing[:30]}")
    return 1 if bad or missing else 0


def checkfile(d: Path, f: Path) -> int:
    src = {i["id"]: i["ja"] for i in json.loads((d / "src_all.json").read_text(encoding="utf-8"))}
    ko_file = f if f.name.startswith("ko_") else f.with_name(f.name.replace("batch_", "ko_"))
    ko = {i["id"]: i["ko"] for i in json.loads(ko_file.read_text(encoding="utf-8"))}
    batch = f.with_name(ko_file.name.replace("ko_", "batch_"))
    want = {i["id"] for i in json.loads(batch.read_text(encoding="utf-8"))}
    bad = {i: problem(src[i], k, i) for i, k in ko.items() if i in src}
    bad = {i: w for i, w in bad.items() if w}
    missing = sorted(want - set(ko))
    extra = sorted(set(ko) - want)
    print(f"{ko_file.name}: {len(ko)}/{len(want)} translated, problems {len(bad)}, missing {len(missing)}, extra {len(extra)}")
    for i, w in bad.items():
        print(f"  {i}: {w}")
    if missing:
        print(f"  missing ids: {missing[:50]}")
    return 1 if bad or missing or extra else 0


def merge(d: Path, out: Path) -> None:
    src = {i["id"]: i["ja"] for i in json.loads((d / "src_all.json").read_text(encoding="utf-8"))}
    ko = load_ko(d)
    occ = json.loads((d / "occurrences.json").read_text(encoding="utf-8"))
    tables: dict[str, dict] = collections.defaultdict(lambda: collections.defaultdict(dict))
    st = collections.Counter()
    for key, i in occ.items():
        title, rest = key.split("/", 1)
        path, label = rest.rsplit("::", 1)
        if any(path.endswith(f) and label == lb for f, lb in KEEP_ORIGINAL):
            st["kept_original"] += 1  # terms of use: shown in the original language (user decision)
            continue
        k = ko.get(i)
        if k is None or problem(src[i], k, i):
            st["skipped"] += 1
            continue
        tables[title][path][label] = {"ko": k, "status": "v2"}
        st["ok"] += 1
    out.mkdir(parents=True, exist_ok=True)
    for title, strings in tables.items():
        doc = {"title": title.replace("-", "/"), "strings": strings, "source": "v2 clean-room translation from Japanese"}
        (out / f"{title}.ko.json").write_text(json.dumps(doc, ensure_ascii=False, indent=1, sort_keys=True), encoding="utf-8")
    print(dict(st))


def main() -> int:
    sys.stdout.reconfigure(encoding="utf-8")
    ap = argparse.ArgumentParser()
    ap.add_argument("cmd", choices=["split", "check", "checkfile", "merge"])
    ap.add_argument("--file", type=Path)
    ap.add_argument("--dir", type=Path, required=True)
    ap.add_argument("--chars", type=int, default=16000)
    ap.add_argument("--out", type=Path)
    a = ap.parse_args()
    kf = a.dir / "keep_ja.json"
    if kf.exists():
        KEEP_JA.update(json.loads(kf.read_text()))
    if a.cmd == "split":
        split(a.dir, a.chars)
    elif a.cmd == "check":
        return check(a.dir)
    elif a.cmd == "checkfile":
        return checkfile(a.dir, a.file)
    else:
        merge(a.dir, a.out)
    return 0


if __name__ == "__main__":
    sys.exit(main())
