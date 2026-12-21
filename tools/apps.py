"""Korean strings for the built-in apps outside AllMessage.szs (C2-4): Mii Studio, System Update,
Health & Safety, Data Transfer, Download Management, e-Manual viewer, Miiverse posting app,
in-game eShop (add-on content), disc/rights screen (DRMApp), the NWF web apps and Nintendo TVii
(service ended; JPN/USA only, the EUR title still ships EU language files), and Wii U Chat (service
ended; its own engine keeps NLOC tables content/art/FE/<language>.data, see nloc.py; table key
"content/art/FE/{L}.data", labels = string-id hashes, North American languages take ko_US and
European ones ko_EU; `"keep": true` leaves a development placeholder as it is).

Every app keeps one MSBT per language (13 language folders, often all of them in every region's
title). The language part of a member path is replaced by {L}, so one table covers every language:

  translations/apps/<app>.ko.json   {"app": .., "strings": {"<file template>": {label: {"ko": ..,
                                     ["ko_US": .., "ko_EU": ..]}}}}

`"ko": ""` blanks a label (no tags) on purpose. `ko_US` / `ko_EU` are used for the US_* / EU_* language files when those regions' text differs
from the Japanese one (or only exists there). A Korean string is written only when its tag
multiset equals that language's original (otherwise the original stays and is reported).

  python -I tools/apps.py extract --src <mlc01/sys/title> [--src ..] --app updater --out corpus.json
  python -I tools/apps.py build --region JPN --src <..> --translations translations/apps --out <storage_mlc>
"""
from __future__ import annotations

import argparse
import collections
import json
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import container  # noqa: E402
import nloc  # noqa: E402
from msbt import Msbt, from_markup, tag_signature, to_markup, visible_text  # noqa: E402

# app -> JPN/USA/EUR title ids (a single id = one title for every region)
APPS = {
    "updater": ("0005001010045000", "0005001010045100", "0005001010045200"),
    "health": ("000500101004E000", "000500101004E100", "000500101004E200"),
    "transfer": ("0005001010062000", "0005001010062100", "0005001010062200"),
    "miistudio": ("000500101004A000", "000500101004A100", "000500101004A200"),
    "manual": ("000500301001700A", "000500301001710A", "000500301001720A"),
    "download": ("000500301001800A", "000500301001810A", "000500301001820A"),
    "post": ("000500301001900A", "000500301001910A", "000500301001920A"),
    "aoc": ("000500301001A10A",),
    "drmapp": ("0005001B10058000",),
    "account": ("000500101004B000", "000500101004B100", "000500101004B200"),
    "browser": ("000500301001200A", "000500301001210A", "000500301001220A"),
    "eshop": ("000500301001400A", "000500301001410A", "000500301001420A"),
    "miiverse": ("000500301001600A", "000500301001610A", "000500301001620A"),
    "tvii": ("000500301001300A", "000500301001310A", "000500301001320A"),
    "chat": ("000500101005A000", "000500101005A100", "000500101005A200"),
}
# apps whose text is in NLOC tables (Wii U Chat): app -> folder of <language>.data/.dict
NLOC_DIR = {"chat": "content/art/FE"}
# where the messages are (saves walking big layout/texture archives); other apps: the whole title
WHERE = {"miistudio": ("content/arcboot/",), "account": ("content/initial.oma",),
         "browser": ("content/initial.oma",), "eshop": ("content/initial.oma",),
         "miiverse": ("content/initial.oma", "content/memo/")}
REGION_INDEX = {"JPN": 0, "USA": 1, "EUR": 2}
ARCH = (".arc", ".sarc", ".szs", ".cmp", ".pack", ".oma", ".sgarc")
LANG_RE = re.compile(r"(?<![A-Za-z])(JP_Japanese|(?:US|EU|CN|KR|TW)_[A-Za-z]+)(?![A-Za-z])")
CAFE_RE = re.compile(r"Cafe/(JP|US|EU)/([A-Za-z]+)/")
SKIP_TOP = (".bfma", ".rpx", ".bfsar", ".bfstm", ".bfwav", ".bflim", ".bfres", ".jpg", ".png", ".tga")


def template(chain: list[str]) -> tuple[str, str] | None:
    """('<file template with {L}>', language) for a chain, or None if no language part"""
    s = " | ".join(chain)
    m = CAFE_RE.search(s)
    if m:
        return CAFE_RE.sub("Cafe/{L}/", s, count=1), f"{m.group(1)}_{m.group(2)}"
    m = LANG_RE.search(s)
    if m:
        return LANG_RE.sub("{L}", s, count=1), m.group(1)
    return None


def title_dir(roots: list[Path], tid: str) -> Path | None:
    # A full title (installed tree or CDN cache) has meta/meta.xml; partial source trees (e.g. only the
    # e-manual files copied out for tools/manual.py) must not shadow it, so prefer full titles first.
    cands = [d for r in roots
             for d in (r / tid[:8].lower() / tid[8:].lower(), r / tid.upper() / "files")  # installed tree / CDN cache
             if (d / "content").is_dir()]
    for d in cands:
        if (d / "meta" / "meta.xml").is_file():
            return d
    return cands[0] if cands else None


def _walk(raw: bytes, chain: list[str], out: list, depth: int = 0) -> None:
    if depth > 4:
        return
    try:
        mem = container.members(raw)
    except Exception:
        return
    for name, v in mem.items():
        if name.endswith(".msbt") or name.endswith(".msbt.zlb"):
            out.append(chain + [name])
        elif name.endswith(ARCH) or name.endswith(".zlb"):
            try:
                _walk(container.get(raw, [name]), chain + [name], out, depth + 1)
            except Exception:
                pass


def find_msbt(tdir: Path, where: tuple = ()) -> dict[str, list[list[str]]]:
    """top file (relative to the title dir) -> member chains of every .msbt in it"""
    res: dict[str, list] = {}
    for f in sorted(tdir.rglob("*")):
        if not f.is_file() or "code" in f.relative_to(tdir).parts[:1] or f.suffix in SKIP_TOP:
            continue
        rel = f.relative_to(tdir).as_posix()
        if where and not rel.startswith(where):
            continue
        if rel.endswith(".msbt") or rel.endswith(".msbt.zlb"):
            res.setdefault(rel, []).append([])
        elif f.suffix in ARCH or f.suffix == ".zlb":
            got: list = []
            _walk(f.read_bytes(), [], got)
            if got:
                res[rel] = got
    return res


def msbt_bytes(raw: bytes) -> tuple[bytes, object]:
    """MSBT payload of a .msbt or .msbt.zlb member -> (msbt, wrap info for rewrap)"""
    if raw[:8] == b"MsgStdBn":
        return raw, None
    w = container.unwrap(raw)
    if not w or w[1][:8] != b"MsgStdBn":
        raise ValueError("not an MSBT")
    return w[1], w


def rewrap(raw: bytes, w, new_msbt: bytes, nested: bool = False) -> bytes:
    return new_msbt if w is None else container.rewrap(w[0], raw, new_msbt, w[2], nested)


def read_title(tdir: Path, where: tuple = ()):
    """yield (template, language, top file, chain, Msbt)"""
    for top, chains in find_msbt(tdir, where).items():
        raw_top = (tdir / top).read_bytes()
        for ch in chains:
            t = template([top] + ch)
            if not t:
                continue
            raw = container.get(raw_top, ch) if ch else raw_top
            data, _ = msbt_bytes(raw)
            yield t[0], t[1], top, ch, Msbt.parse(data)


# ---------------------------------------------------------------- extract
def extract(roots: list[Path], app: str) -> dict:
    """{template: {label: {"ja": .., "us": .., "eu": .., "titles": {..}}}} with the region's own
    English text (US_English from the USA title, EU_English from the EUR title; JPN title's copies
    if the app has one title)."""
    tids = APPS[app]
    out: dict = {}
    if app in NLOC_DIR:
        return extract_nloc(roots, app)
    for ri, tid in enumerate(tids):
        tdir = title_dir(roots, tid)
        if not tdir:
            print("missing title", tid, file=sys.stderr)
            continue
        for tpl, lang, _, _, m in read_title(tdir, WHERE.get(app, ())):
            want = {"JP_Japanese": "ja", "US_English": "us", "EU_English": "eu"}.get(lang)
            if not want:
                continue
            for label, raw in m.by_label().items():
                s = to_markup(raw, m.big_endian)
                e = out.setdefault(tpl, {}).setdefault(label, {})
                key = want if len(tids) == 1 or ri == {"ja": 0, "us": 1, "eu": 2}[want] else want + "@" + tid[-5:-1]
                e[key] = s
    # drop copies that equal the region's own text
    for labels in out.values():
        for e in labels.values():
            for k in [k for k in e if "@" in k]:
                if e.get(k.split("@")[0]) == e[k]:
                    del e[k]
    return out


def extract_nloc(roots: list[Path], app: str) -> dict:
    """{template: {id: {language: text}}} from the first region title found (the tables are the
    same in the JPN/USA/EUR titles; extra regions are compared and differences kept as language@TID)"""
    out: dict = {}
    for tid in APPS[app]:
        tdir = title_dir(roots, tid)
        if not tdir:
            print("missing title", tid, file=sys.stderr)
            continue
        folder = NLOC_DIR[app]
        for lang in nloc.LANG_VARIANT:
            f = tdir / folder / f"{lang}.data"
            if not f.exists():
                continue
            tpl = f"{folder}/{{L}}.data"
            for key, text in nloc.Nloc.parse(f.read_bytes()).texts().items():
                e = out.setdefault(tpl, {}).setdefault(key, {})
                if lang not in e:
                    e[lang] = text
                elif e[lang] != text:
                    e[f"{lang}@{tid[-5:-1]}"] = text
    return out


# ---------------------------------------------------------------- build
def load_tables(tdir: Path) -> dict:
    tables = {}
    for p in sorted(tdir.glob("*.ko.json")):
        j = json.loads(p.read_text(encoding="utf-8"))
        tables[j["app"]] = j["strings"]
    return tables


def has_letters(raw: bytes, be: bool) -> bool:
    return any(c.isalpha() for c in visible_text(raw, be))


def core_sig(raw: bytes, be: bool, core: bool) -> list:
    sig = sorted(tag_signature(raw, be))
    return [t for t in sig if t[0] != 0] if core else sig


def patch_msbt(m: Msbt, table: dict, lang: str, st: collections.Counter, left: list, where: str) -> bool:
    variant = "ko_US" if lang.startswith("US_") else "ko_EU" if lang.startswith("EU_") else None
    changed = False
    for label, raw in m.by_label().items():
        if not has_letters(raw, m.big_endian):
            st["no_text"] += 1
            continue
        st["labels"] += 1
        e = table.get(label)
        if e and e.get("ko") == "" and not tag_signature(raw, m.big_endian):
            # deliberately blank (e.g. Mii Studio search keywords a language has more slots for)
            st["korean"] += 1
            blank = from_markup("", m.big_endian)
            if raw != blank:
                m.set_text(label, blank)
                changed = True
            continue
        cands = [e.get(k) for k in ([variant] if variant else []) + ["ko", "ko_US", "ko_EU"] if e and e.get(k)]
        if not cands:
            st["missing"] += 1
            left.append((where, lang, label, "missing"))
            continue
        # exact tag match first; else the same value/control tags (group >= 1) with this language's
        # own font size/colour tags (group 0, which some languages add to fit longer text) ignored
        ko = None
        for core in (False, True):
            want = core_sig(raw, m.big_endian, core)
            ko = next((k for k in (from_markup(s, m.big_endian) for s in cands)
                       if core_sig(k, m.big_endian, core) == want), None)
            if ko is not None:
                break
        if ko is None:
            st["tag_mismatch"] += 1
            left.append((where, lang, label, "tags"))
            continue
        st["korean"] += 1
        if ko != raw:
            m.set_text(label, ko)
            changed = True
    return changed


def build_nloc(tdir: Path, rel_out: Path, table_all: dict, app: str, st: collections.Counter, left: list) -> int:
    folder = NLOC_DIR[app]
    tpl = f"{folder}/{{L}}.data"
    n = 0
    for lang in nloc.LANG_VARIANT:
        f = tdir / folder / f"{lang}.data"
        if not f.exists():
            continue
        t = nloc.Nloc.parse(f.read_bytes())
        if not nloc.patch(t, table_all.get(tpl, {}), lang, st, left, tpl):
            continue
        data, dic = t.build((tdir / folder / f"{lang}.dict").read_bytes())
        dest = rel_out / folder
        dest.mkdir(parents=True, exist_ok=True)
        (dest / f"{lang}.data").write_bytes(data)
        (dest / f"{lang}.dict").write_bytes(dic)
        n += 2
    return n


def build_title(tdir: Path, rel_out: Path, tables: dict, app: str, st: collections.Counter, left: list) -> int:
    table_all = tables.get(app, {})
    if app in NLOC_DIR:
        return build_nloc(tdir, rel_out, table_all, app, st, left)
    n = 0
    for top, chains in find_msbt(tdir, WHERE.get(app, ())).items():
        raw_top = (tdir / top).read_bytes()
        items = []
        for ch in chains:
            t = template([top] + ch)
            if not t:
                continue
            raw = container.get(raw_top, ch) if ch else raw_top
            data, w = msbt_bytes(raw)
            m = Msbt.parse(data)
            if patch_msbt(m, table_all.get(t[0], {}), t[1], st, left, t[0]):
                items.append((ch, rewrap(raw, w, m.build(), bool(ch))))
        if not items:
            continue
        new = items[0][1] if items[0][0] == [] else container.put_many(raw_top, items)
        dest = rel_out / top
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes(new)
        n += 1
    return n


def main() -> int:
    container.require_oead()
    ap = argparse.ArgumentParser()
    sub = ap.add_subparsers(dest="cmd", required=True)
    x = sub.add_parser("extract")
    x.add_argument("--src", type=Path, action="append", required=True, help="mlc01/sys/title tree(s)")
    x.add_argument("--app", choices=sorted(APPS), required=True)
    x.add_argument("--out", type=Path, required=True)
    b = sub.add_parser("build")
    b.add_argument("--region", choices=sorted(REGION_INDEX), required=True)
    b.add_argument("--src", type=Path, action="append", required=True)
    b.add_argument("--translations", type=Path, required=True)
    b.add_argument("--out", type=Path, required=True, help="output storage_mlc")
    b.add_argument("--report", type=Path, help="write the per-app residue table (markdown)")
    a = ap.parse_args()
    roots = [p / "sys/title" if (p / "sys/title").is_dir() else p for p in a.src]
    if a.cmd == "extract":
        a.out.write_text(json.dumps(extract(roots, a.app), ensure_ascii=False, indent=1), encoding="utf-8")
        return 0
    tables = load_tables(a.translations)
    rows = []
    for app in tables:
        tids = APPS[app]
        tid = tids[REGION_INDEX[a.region]] if len(tids) > 1 else tids[0]
        tdir = title_dir(roots, tid)
        if not tdir:
            print(f"{app}: original title {tid} not found (skipped)", file=sys.stderr)
            rows.append((app, tid, None, []))
            continue
        st: collections.Counter = collections.Counter()
        left: list = []
        out = a.out / "sys/title" / tid[:8].lower() / tid[8:].lower()
        files = build_title(tdir, out, tables, app, st, left)
        print(f"{app} {tid}: files {files}, labels {st['labels']}, korean {st['korean']}, "
              f"missing {st['missing']}, tag mismatch {st['tag_mismatch']}")
        rows.append((app, tid, st, left))
    if a.report:
        lines = [f"# {a.region} app strings residue", "", "| app | title | labels (all languages) | Korean | missing | tag mismatch |",
                 "|---|---|---|---|---|---|"]
        for app, tid, st, left in rows:
            if st is None:
                lines.append(f"| {app} | {tid} | (no original) | | | |")
                continue
            lines.append(f"| {app} | {tid} | {st['labels']} | {st['korean']} | {st['missing']} | {st['tag_mismatch']} |")
        lines.append("")
        for app, tid, st, left in rows:
            for where, lang, label, why in left[:200]:
                lines.append(f"- {app} `{where}` {lang} {label}: {why}")
        a.report.write_text("\n".join(lines) + "\n", encoding="utf-8")
    return 0


if __name__ == "__main__":
    sys.exit(main())
