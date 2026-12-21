"""Build the Korean patch for other regions/languages (USA, EUR) from the
JPN-based translation tables.

For each target title (e.g. 0005001010040100 = Wii U Menu USA) every language
folder (UsEnglish, UsFrench, …) gets its own AllMessage.szs: the ORIGINAL file
of that language is opened and each label that has a Korean string in the
JPN table is replaced — only if the Korean string's tag multiset equals the
tags of that language's original string (otherwise the original text stays).

  python -I tools/port_region.py --cdn <cdn dir with <TID>/files/...> --translations translations \
      --out dist/v1.1-usa/storage_mlc --region USA
"""
from __future__ import annotations

import argparse
import collections
import json
import struct
import sys
from pathlib import Path

import oead

sys.path.insert(0, str(Path(__file__).resolve().parent))
from build import apply_fixes  # noqa: E402
from msbt import Msbt, from_markup, load_regional, regional_ko, tag_signature, visible_text  # noqa: E402

# JPN title -> region suffix digit for the title id low word
TITLES = {
    "00050010/10040000": "Wii U Menu", "00050010/10047000": "System Settings",
    "00050010/10048000": "Parental Controls", "00050010/10049000": "User Settings",
    "00050010/1004c000": "Daily Log", "00050010/1004d000": "Notifications",
    "00050030/1001500a": "Friend List",
}
REGION_DIGIT = {"USA": "1", "EUR": "2"}


def target_tid(jp_title: str, region: str) -> str:
    hi, lo = jp_title.split("/")
    d = REGION_DIGIT[region]
    lo = lo[:5] + d + lo[6:] if hi == "00050010" else lo[:5] + d + lo[6:]  # 1004000->10040100 / 1001500a->1001510a
    return (hi + lo).upper()


def _load_one(translations: Path, jp_title: str) -> dict:
    name = jp_title.replace("/", "-") + ".ko.json"
    table = json.loads((translations / name).read_text(encoding="utf-8"))["strings"]
    for extra in (translations / "overlay" / name, translations / "regional" / name):
        if extra.exists():
            for m, labels in json.loads(extra.read_text(encoding="utf-8"))["strings"].items():
                table.setdefault(m, {}).update(labels)
    return table


def load_table(translations: Path, jp_title: str) -> dict:
    """Korean for a JPN title, falling back to the other JPN titles for labels this title
    lacks (USA/EUR builds of every app carry the full ~7,100-label set, JPN ones do not)."""
    table = _load_one(translations, jp_title)
    order = [jp_title, "00050010/10040000"] + [t for t in TITLES if t not in (jp_title, "00050010/10040000")]
    merged: dict = {}
    for t in reversed(order):  # earlier titles win
        for m, labels in _load_one(translations, t).items():
            merged.setdefault(m, {}).update(labels)
    for m, labels in table.items():
        merged.setdefault(m, {}).update(labels)
    return merged


def rebuild(data: bytes, prefix: str, table: dict, fixes: list, st: collections.Counter, regional: dict) -> bytes:
    sarc = oead.Sarc(data)
    w = oead.SarcWriter.from_sarc(sarc)
    w.set_min_alignment(0x100)
    for f in sarc.get_files():
        d = bytes(f.data)
        path = prefix + f.name
        if d[:4] == b"SARC":
            w.files[f.name] = rebuild(d, path + "/", table, fixes, st, regional)
        elif d[:8] == b"MsgStdBn":
            m = Msbt.parse(d)
            ko_file = table.get(path, {})
            changed = False
            for label, raw in m.by_label().items():
                st["labels"] += 1
                if path.endswith("DeviceEula.msbt") and label == "AgreeDeviceEula_01":
                    st["eula_text_kept_original"] += 1  # terms of use text stays original (title/button are translated)
                    continue
                if not visible_text(raw, m.big_endian).strip():
                    st["empty_kept"] += 1  # blank (or only spaces) in the original: keep it (the merged table holds other titles' and placeholder text)
                    continue
                entry = ko_file.get(label)
                ko = from_markup(apply_fixes(entry["ko"], fixes), m.big_endian) if entry else None
                # a translation made for this language's own wording wins over the JPN-based one
                reg = regional_ko(raw, m.big_endian, regional)
                if reg is not None:
                    ko = reg
                    st["regional"] += 1
                elif ko is None or sorted(tag_signature(ko)) != sorted(tag_signature(raw)):
                    if entry:
                        st["tag_mismatch_kept"] += 1
                        continue
                    else:
                        st["no_korean"] += 1
                        continue
                m.set_text(label, ko)
                st["korean"] += 1
                changed = True
            if changed:
                w.files[f.name] = m.build()
    return bytes(w.write()[1])


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--cdn", type=Path, required=True)
    ap.add_argument("--translations", type=Path, required=True)
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--region", choices=sorted(REGION_DIGIT), required=True)
    a = ap.parse_args()
    fixes_file = a.translations / "_fixes.json"
    fixes = json.loads(fixes_file.read_text(encoding="utf-8")) if fixes_file.exists() else []
    report = {}
    for jp, name in TITLES.items():
        tid = target_tid(jp, a.region)
        table = load_table(a.translations, jp)
        for src in sorted((a.cdn / tid / "files").glob("content/*/*/AllMessage.szs")):
            lang = src.parts[-3]
            raw = src.read_bytes()
            align = struct.unpack(">I", raw[8:12])[0]
            st = collections.Counter()
            built = rebuild(bytes(oead.yaz0.decompress(raw)), "", table, fixes, st, load_regional(a.translations / "regional", lang))
            rel = src.relative_to(a.cdn / tid / "files")
            dest = a.out / "sys/title" / tid[:8].lower() / tid[8:].lower() / rel
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(bytes(oead.yaz0.compress(built, data_alignment=align)))
            pct = 100 * st["korean"] / max(1, st["korean"] + st["tag_mismatch_kept"])
            report[f"{tid} {lang}"] = dict(st)
            print(f"{name:17} {tid} {lang:13} korean={st['korean']:5} tag_mismatch_kept={st['tag_mismatch_kept']:3} "
                  f"no_korean={st['no_korean']:5} ({pct:.1f}% of translatable)")
    (a.out.parent / f"port-report-{a.region}.json").write_text(json.dumps(report, indent=1), encoding="utf-8")
    return 0


if __name__ == "__main__":
    sys.exit(main())
