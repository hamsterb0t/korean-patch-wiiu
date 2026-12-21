"""Build the Korean HOME Menu button menu (Hbm.pack), error viewer (erreula.pack) and app names
(meta.xml) from the user's own originals + translations/pack/*.ko.json.

Only the message archive of the given language folder inside each .pack is rebuilt; every other
file of the package is copied byte for byte (the outer SARC is re-written with the original's data
offsets alignment, checked by --selftest: an unmodified round trip must be byte-identical).

  python -I tools/build_pack.py --hbm <orig Hbm.pack> --erreula <orig erreula.pack> --meta-root <orig storage_mlc> \
      --hbm-tid 000500301001000a --lang JpJapanese --translations translations/pack --out dist/v2.0-JPN/storage_mlc
  python -I tools/build_pack.py --selftest <pack>
"""
from __future__ import annotations

import argparse
import json
import re
import struct
import sys
from pathlib import Path

try:
    import oead  # repack() works without it (it only cross-checks the SARC when oead is there)
except ImportError:  # pragma: no cover
    oead = None

sys.path.insert(0, str(Path(__file__).resolve().parent))
import kpkg_wrap  # noqa: E402
from msbt import Msbt, from_markup, load_regional, regional_ko, tag_signature  # noqa: E402

INNER = {"hbm": "Message/HBMMessage.szs", "erreula": "Message/MsgMessage.szs"}


def repack(raw: bytes, replace: dict[str, bytes]) -> bytes:
    """Re-write a SARC keeping its header, SFAT/SFNT tables and file order; only the data of the
    replaced files changes. Files after a changed one keep the alignment their original offset had
    (largest power of two up to 0x2000 dividing it), so textures stay aligned. No change -> identical."""
    be = raw[6:8] == b"\xfe\xff"
    e = ">" if be else "<"
    data_start = struct.unpack_from(e + "I", raw, 0x0C)[0]
    sfat = 0x14
    node_count = struct.unpack_from(e + "H", raw, sfat + 6)[0]
    nodes = sfat + 0x0C
    sfnt = nodes + node_count * 0x10
    names_off = sfnt + 8
    if oead is not None:
        oead.Sarc(raw)  # cross-check: oead must accept the original
    entries = []
    for i in range(node_count):
        h, attr, beg, end = struct.unpack_from(e + "IIII", raw, nodes + i * 0x10)
        name = None
        if attr & 0x01000000:
            p = names_off + (attr & 0xFFFF) * 4
            name = raw[p:raw.index(b"\0", p)].decode("utf-8")
        entries.append([i, beg, end, name])
    order = sorted(entries, key=lambda x: x[1])
    out = bytearray(raw[:data_start])
    cur = 0
    prev_end_orig = 0
    for ent in order:
        i, beg, end, name = ent
        data = replace.get(name, raw[data_start + beg:data_start + end])
        align = 1
        while align < 0x2000 and (data_start + beg) % (align * 2) == 0:
            align *= 2
        gap = beg - prev_end_orig  # original padding before this file
        new_beg = cur + gap if not replace else -(-(data_start + cur) // align) * align - data_start
        if not replace:
            new_beg = beg
        out += b"\0" * (data_start + new_beg - len(out))
        out += data
        struct.pack_into(e + "II", out, nodes + i * 0x10 + 8, new_beg, new_beg + len(data))
        cur = new_beg + len(data)
        prev_end_orig = end
    tail = raw[data_start + order[-1][2]:] if not replace else b""
    out += tail
    struct.pack_into(e + "I", out, 0x08, len(out))
    return bytes(out)


def rebuild_checked(data: bytes, prefix: str, table: dict, stats: dict, regional: dict | None = None) -> bytes:
    """like build.rebuild_sarc, but a Korean string is used only if its tags equal this
    language's original (packs hold every language; the tables come from the Japanese one).
    regional: this language's own table (msbt.load_regional); it wins, as in port_region.py"""
    sarc = oead.Sarc(data)
    w = oead.SarcWriter.from_sarc(sarc)
    w.set_min_alignment(0x100)
    for f in sarc.get_files():
        d = bytes(f.data)
        path = prefix + f.name
        if d[:4] == b"SARC":
            w.files[f.name] = rebuild_checked(d, path + "/", table, stats, regional)
        elif d[:8] == b"MsgStdBn" and path in table:
            m = Msbt.parse(d)
            raws = m.by_label()
            stats["unknown_label"] += [f"{path}::{label}" for label in table[path] if label not in raws]
            for label, raw in raws.items():
                ko = regional_ko(raw, m.big_endian, regional or {})
                if ko is not None:
                    stats["regional"] = stats.get("regional", 0) + 1
                elif label in table[path]:
                    ko = from_markup(table[path][label]["ko"], m.big_endian)
                    if sorted(tag_signature(ko)) != sorted(tag_signature(raw)):
                        stats["tag_mismatch_kept"] += 1
                        continue
                else:
                    continue
                m.set_text(label, ko)
                stats["strings"] += 1
            w.files[f.name] = m.build()
            stats["msbt"] += 1
    return bytes(w.write()[1])


def build_one(pack: Path, kind: str, lang: str, table: dict, regional: dict | None = None) -> tuple[bytes, dict]:
    raw = pack.read_bytes()
    sarc = oead.Sarc(raw)
    inner = f"{lang}/{INNER[kind]}"
    szs = bytes(sarc.get_file(inner).data)
    align = struct.unpack(">I", szs[8:12])[0]
    stats = {"strings": 0, "msbt": 0, "unknown_label": [], "tag_mismatch_kept": 0}
    built = rebuild_checked(bytes(oead.yaz0.decompress(szs)), "", table, stats, regional)
    # nested in the .pack: the console engine's encoder, so that the package can rebuild it (KDF2 GROUP)
    new = kpkg_wrap.yaz0_compress_kp(built, align)
    return repack(raw, {inner: new}), stats


def patch_meta(xml: str, names: dict[str, str]) -> str:
    """set every longname_xx / shortname_xx to the Korean name (the console shows its own language's)"""
    for field, ko in names.items():
        kind = field.split("_")[0]  # longname / shortname
        xml = re.sub(rf"(<{kind}_[a-z]{{2}}[^>]*>)[^<]*(<)", lambda m: m.group(1) + ko.replace("&", "&amp;") + m.group(2), xml)
    return xml


def main() -> int:
    if oead is None:
        raise SystemExit("oead 필요 (pip install -r requirements.txt)")
    sys.stdout.reconfigure(encoding="utf-8")
    ap = argparse.ArgumentParser()
    ap.add_argument("--selftest", type=Path)
    ap.add_argument("--hbm", type=Path)
    ap.add_argument("--hbm-tid", default="000500301001000a")
    ap.add_argument("--erreula", type=Path)
    ap.add_argument("--meta-root", type=Path, action="append", default=[])
    ap.add_argument("--lang", action="append", default=[])
    ap.add_argument("--erreula-lang", action="append", default=[],
                    help="languages to translate in erreula.pack (default: --lang). Every region has this one file, so "
                         "build_release.py passes them all: one path = one result in the patch package")
    ap.add_argument("--regional", type=Path, help="folder of the per-language tables (default: <translations>/../regional)")
    ap.add_argument("--eula", type=Path, help="original 0005001B10050000 content/00 folder (title and agree button are translated, the text stays original)")
    ap.add_argument("--meta-digit", default="0", help="region digit of the titles whose meta.xml to patch (0 JPN, 1 USA, 2 EUR)")
    ap.add_argument("--translations", type=Path)
    ap.add_argument("--out", type=Path)
    a = ap.parse_args()
    if a.selftest:
        raw = a.selftest.read_bytes()
        same = repack(raw, {}) == raw
        print("round trip identical:", same)
        return 0 if same else 1

    tables = {k: json.loads((a.translations / f"{k}.ko.json").read_text(encoding="utf-8"))["strings"]
              for k in ("hbm", "erreula", "meta")}
    regional = a.regional or a.translations.parent / "regional"
    tid = a.hbm_tid.lower()
    jobs = []
    if a.hbm:
        jobs.append(("hbm", a.hbm, a.out / "sys/title" / tid[:8] / tid[8:] / "content/Common/Package/Hbm.pack"))
    if a.erreula:
        jobs.append(("erreula", a.erreula, a.out / "sys/title/0005001b/10051000/content/00/erreula/erreula.pack"))
    for kind, src, dest in jobs:
        raw = src.read_bytes()
        cur = raw
        for lang in (a.erreula_lang if kind == "erreula" and a.erreula_lang else a.lang):
            if f"{lang}/{INNER[kind]}" not in {f.name for f in oead.Sarc(cur).get_files()}:
                continue
            tmp = Path(str(dest) + ".tmp")
            tmp.parent.mkdir(parents=True, exist_ok=True)
            tmp.write_bytes(cur)
            cur, st = build_one(tmp, kind, lang, tables[kind], load_regional(regional, lang))
            tmp.unlink()
            print(f"{kind} {lang}: {st['strings']} strings in {st['msbt']} msbt, tag mismatch kept {st['tag_mismatch_kept']}"
                  + (f", own wording {st['regional']}" if st.get("regional") else "")
                  + (f" UNKNOWN {len(st['unknown_label'])}" if st["unknown_label"] else ""))
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes(cur)
    if a.eula:  # terms of use title + agree button only (the text itself stays original)
        main = json.loads((a.translations.parent / "00050010-10040000.ko.json").read_text(encoding="utf-8"))["strings"]
        table = {k: v for k, v in main.get("SceneMessage.sarc/Eula/DeviceEula.msbt", {}).items() if k != "AgreeDeviceEula_01"}
        for lang in a.lang:
            src = a.eula / lang / "DeviceEula.msbt"
            if not src.exists():
                continue
            m = Msbt.parse(src.read_bytes())
            raws, n = m.by_label(), 0
            for label, entry in table.items():
                if label in raws:
                    ko = from_markup(entry["ko"], m.big_endian)
                    if sorted(tag_signature(ko)) == sorted(tag_signature(raws[label])):
                        m.set_text(label, ko)
                        n += 1
            dest = a.out / "sys/title/0005001b/10050000/content/00" / lang / "DeviceEula.msbt"
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(m.build())
            print(f"eula {lang}: {n} strings (title/button)")
    meta = tables["meta"]
    for root in a.meta_root:
        for mf in sorted(root.glob("sys/title/*/*/meta/meta.xml")):
            hi, lo = (x.lower() for x in mf.parts[-4:-2])
            if hi != "00050010" or lo[5] != a.meta_digit:
                continue
            title = f"{hi}-{lo[:5]}0{lo[6:]}"  # USA/EUR title -> its JPN counterpart's names
            names = {f: e["ko"] for f, e in meta.get(title, {}).items()}
            if not names:
                continue
            dest = a.out / mf.relative_to(root)
            dest.parent.mkdir(parents=True, exist_ok=True)
            raw = mf.read_bytes()
            bom = raw.startswith(b"\xef\xbb\xbf")
            xml = patch_meta(raw.decode("utf-8-sig"), {k.replace("_ja", ""): v for k, v in names.items()})
            dest.write_bytes((b"\xef\xbb\xbf" if bom else b"") + xml.encode("utf-8"))
            print(f"meta {title}: {names}")
    if a.hbm and "hbm" in meta:
        mf = a.hbm.parents[3] / "meta" / "meta.xml"
        names = {f: e["ko"] for f, e in meta["hbm"].items()}
        if mf.exists():
            dest = a.out / "sys/title" / tid[:8] / tid[8:] / "meta/meta.xml"
            raw = mf.read_bytes()
            xml = patch_meta(raw.decode("utf-8-sig"), {k.replace("_ja", ""): v for k, v in names.items()})
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes((b"\xef\xbb\xbf" if raw.startswith(b"\xef\xbb\xbf") else b"") + xml.encode("utf-8"))
            print(f"meta hbm: {names}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
