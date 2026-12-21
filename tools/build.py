"""Build patched AllMessage.szs files from the user's own originals + tables.

  python -I tools/build.py --orig <original storage_mlc> --translations translations \
      --out dist/v1.0/storage_mlc [--passthrough <existing patch storage_mlc>]

* Each title's ORIGINAL AllMessage.szs is opened, every MSBT inside it is
  re-built with the Korean strings from translations/<title>.ko.json (labels,
  attributes and every other section stay the original's).
* translations/_fixes.json: text replacements applied to every Korean string
  (typo/terminology fixes), outside of tags.
* SARC is re-packed with 0x100 alignment and Yaz0 data alignment 0x100 — an
  unmodified round trip of the originals is byte-identical.
* --passthrough copies the other files of an existing patch (CafeStd.ttf,
  Hbm.pack, erreula.pack, meta.xml, …) that this tool does not rebuild.
"""
from __future__ import annotations

import argparse
import json
import re
import shutil
import struct
import sys
from pathlib import Path

import oead

sys.path.insert(0, str(Path(__file__).resolve().parent))
from msbt import Msbt, from_markup  # noqa: E402

TAG = re.compile(r"(\{\{|\}\}|\{[^{}]*\})")


def apply_fixes(markup: str, fixes: list[dict]) -> str:
    parts = TAG.split(markup)  # odd indexes are tags / escaped braces
    for i in range(0, len(parts), 2):
        for f in fixes:
            parts[i] = re.sub(f["pattern"], f["replace"], parts[i])
    return "".join(parts)


def rebuild_sarc(data: bytes, prefix: str, strings: dict, fixes: list[dict], stats: dict) -> bytes:
    sarc = oead.Sarc(data)
    w = oead.SarcWriter.from_sarc(sarc)
    w.set_min_alignment(0x100)
    for f in sarc.get_files():
        d = bytes(f.data)
        path = prefix + f.name
        if d[:4] == b"SARC":
            w.files[f.name] = rebuild_sarc(d, path + "/", strings, fixes, stats)
        elif d[:8] == b"MsgStdBn" and path in strings:
            m = Msbt.parse(d)
            names = set(m.labels.values())
            for label, entry in strings[path].items():
                if label not in names:
                    stats["unknown_label"].append(f"{path}::{label}")
                    continue
                m.set_text(label, from_markup(apply_fixes(entry["ko"], fixes), m.big_endian))
                stats["strings"] += 1
            w.files[f.name] = m.build()
            stats["msbt"] += 1
    return bytes(w.write()[1])


def find_original(root: Path, title: str) -> Path | None:
    hi, lo = title.split("/")
    base = root / "sys" / "title"
    for p in base.rglob("AllMessage.szs"):
        rel = p.relative_to(base).parts
        if rel[0].lower() == hi and rel[1].lower() == lo:
            return p
    return None


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--orig", type=Path, required=True)
    ap.add_argument("--translations", type=Path, required=True)
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--passthrough", type=Path)
    a = ap.parse_args()

    fixes_file = a.translations / "_fixes.json"
    fixes = json.loads(fixes_file.read_text(encoding="utf-8")) if fixes_file.exists() else []

    if a.passthrough:
        for p in a.passthrough.rglob("*"):
            if p.is_file() and p.name != "AllMessage.szs":
                dest = a.out / p.relative_to(a.passthrough)
                dest.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(p, dest)
                print("passthrough", p.relative_to(a.passthrough))

    for tf in sorted(a.translations.glob("*.ko.json")):
        table = json.loads(tf.read_text(encoding="utf-8"))
        title = table["title"]
        overlay_file = a.translations / "overlay" / tf.name
        if overlay_file.exists():  # v1.1+ translations of strings the old patch left Japanese
            for msbt, labels in json.loads(overlay_file.read_text(encoding="utf-8"))["strings"].items():
                table["strings"].setdefault(msbt, {}).update(labels)
        src = find_original(a.orig, title)
        if src is None:
            print(f"{title}: original not found, skipped")
            continue
        raw = src.read_bytes()
        align = struct.unpack(">I", raw[8:12])[0] if raw[:4] == b"Yaz0" else 0
        data = bytes(oead.yaz0.decompress(raw)) if raw[:4] == b"Yaz0" else raw
        stats = {"strings": 0, "msbt": 0, "unknown_label": []}
        built = rebuild_sarc(data, "", table["strings"], fixes, stats)
        out_bytes = bytes(oead.yaz0.compress(built, data_alignment=align)) if raw[:4] == b"Yaz0" else built
        dest = a.out / src.relative_to(a.orig)
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes(out_bytes)
        print(f"{title}: {stats['strings']} strings in {stats['msbt']} msbt -> {dest.relative_to(a.out)}"
              + (f"  UNKNOWN LABELS {len(stats['unknown_label'])}" if stats["unknown_label"] else ""))
    return 0


if __name__ == "__main__":
    sys.exit(main())
