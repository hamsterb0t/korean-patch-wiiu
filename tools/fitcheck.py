"""Automatic text-overflow check for the Korean Wii U system message patch.

For every Korean string of a build:
  1. finds the layout text box that shows it (LayoutMessage.sarc/<..>/<Layout>/<file>.msbt::<label>
     -> <Layout>.bflyt, label = [@]<part>_<pane>[_PGnn]; part panes are followed into their own
     layout, part property overrides are honoured),
  2. measures every line with the system font metrics (CafeStd.ttf advances x txt1 font size,
     + char spacing, {0:2:xx} size tags), and the height (lines x font height + line spacing),
  3. compares with the box and with the original-language string of the same label.

Kinds reported:
  glyph    – a character the patched system font (CafeStd.ttf) does not have (shows as tofu)
  width    – linked box: Korean line wider than the box (and wider than the original)
  height   – linked box: more lines than fit (and more than the original needs)
  risk     – no box link (dialog/scene text): Korean line > RISK x original line width

  python -I tools/fitcheck.py --region JPN --ko dist/v1.2/storage_mlc --orig "<원본 storage_mlc>" \
      --mlc ../work/emu/cemu-sys/mlc01 --font-ko ../work/wiiu-fit/fonts/CafeStd.ko.ttf \
      --font-orig ../work/wiiu-fit/fonts/CafeStd.orig.ttf --json ../work/wiiu-fit/report-JPN.json
"""
from __future__ import annotations

import argparse
import collections
import json
import re
import sys
from pathlib import Path


sys.path.insert(0, str(Path(__file__).resolve().parent))
import bflyt  # noqa: E402
from msbt import Msbt, iter_msbt_in_szs, to_markup  # noqa: E402
from ttf import Font  # noqa: E402


class Chain:
    """glyph lookup through several fonts (system font fallback order)"""

    def __init__(self, paths):
        self.fonts = [Font(p) for p in paths]

    def has(self, ch: str) -> bool:
        return any(f.has(ch) for f in self.fonts)

    def which(self, ch: str) -> int:
        return next((i for i, f in enumerate(self.fonts) if f.has(ch)), -1)

    def advance(self, ch: str) -> float:
        for f in self.fonts:
            if f.has(ch):
                return f.advance(ch)
        return 1.0

HANGUL = re.compile(r"[가-힣ㄱ-ㆎ]")
TAGRE = re.compile(r"(\{\{|\}\}|\{/?\d+:\d+(?::[0-9a-f]*)?\})")
PG = re.compile(r"_PG\d+$")
RISK = 1.15
MISLINK = 1.3     # original wider than 130% of the box -> the label->pane link is wrong
TOL = 1.02          # Korean must exceed the original by 2% before it counts as our overflow
PLACEHOLDER_EM = {  # estimated width (em) of run-time inserted values
    1: 2.0,          # numbers
    2: 6.0,          # names / strings
}


# ── text measuring ────────────────────────────────────────────────────────
def lines_of(markup: str) -> list[list[tuple[str, float]]]:
    """markup -> lines of (text, size factor); placeholders become '\0<em>' pseudo text"""
    out: list[list[tuple[str, float]]] = [[]]
    size = 1.0
    for part in TAGRE.split(markup):
        if not part:
            continue
        if part in ("{{", "}}"):
            out[-1].append((part[0], size))
            continue
        m = re.fullmatch(r"\{(/?)(\d+):(\d+)(?::([0-9a-f]*))?\}", part)
        if m:
            g, t, prm = int(m.group(2)), int(m.group(3)), m.group(4) or ""
            if m.group(1):   # end tag {/g:t}: takes no width
                continue
            if g == 0 and t == 2 and len(prm) >= 4:
                size = int(prm[:4], 16) / 100 or 1.0
            elif g in PLACEHOLDER_EM:
                out[-1].append((f"\0{PLACEHOLDER_EM[g]}", size))
            continue
        segs = part.split("\n")
        for i, s in enumerate(segs):
            if i:
                out.append([])
            if s:
                out[-1].append((s, size))
    return out


def measure(markup: str, font: Font, fsx: float, fsy: float, cs: float, ls: float):
    """-> (max line width, total height, line count) in layout units"""
    widths, heights = [], []
    for ln in lines_of(markup):
        w, n, hmax = 0.0, 0, 0.0
        for text, size in ln:
            hmax = max(hmax, size)
            if text.startswith("\0"):
                w += float(text[1:]) * fsx * size
                n += 1
                continue
            for ch in text:
                w += font.advance(ch) * fsx * size
                n += 1
        if n > 1:
            w += cs * (n - 1)
        widths.append(w)
        heights.append((hmax or 1.0) * fsy)
    total_h = sum(heights) + ls * max(0, len(heights) - 1)
    return (max(widths) if widths else 0.0), total_h, len(heights)


# ── label -> text box ─────────────────────────────────────────────────────
def _k2(name: str):
    m = re.match(r"([A-Za-z]).*?(\d+)$", name)
    return (m.group(1).upper(), int(m.group(2))) if m else None


def _find(cands: list, want: str):
    w = want.lstrip("@")
    for p in cands:
        if p.name == w:
            return p
    for p in cands:
        if p.name.replace("_", "") == w.replace("_", ""):
            return p
    k = _k2(w)
    if k:
        hits = [p for p in cands if _k2(p.name) == k]
        if len(hits) == 1:
            return hits[0]
        if len(hits) > 1:
            sig = {(round(p.w), p.fsx, p.fsy, p.char_space) for p in hits}
            if len(sig) == 1:
                return hits[0]
            body = [p for p in hits if "Text" in p.name]
            if len(body) == 1:
                return body[0]
    pre = [p for p in cands if p.name.startswith(w + "_")]
    if len(pre) == 1:
        return pre[0]
    m = re.fullmatch(r"([A-Za-z]+\d+)[a-z]+", w)
    if m:
        return _find(cands, m.group(1))
    words = [p for p in cands if re.sub(r"^[A-Z]_", "", p.name).lower() == w.lower()]
    if len(words) == 1:
        return words[0]
    return None


def resolve(layouts: dict, lay: bflyt.Layout, label: str, depth: int = 0, override: dict | None = None):
    label = PG.sub("", label.lstrip("@"))
    texts = [p for p in lay.panes.values() if p.kind == "txt1"]
    p = _find(texts, label)
    if p is not None:
        if override and p.name in override:
            return override[p.name]
        return p
    if depth > 3:
        return None
    parts = [p for p in lay.panes.values() if p.kind == "prt1"]
    segs = label.split("_")
    for i in range(1, len(segs)):
        head, tail = "_".join(segs[:i]), "_".join(segs[i:])
        pp = _find(parts, head)
        if pp is not None and pp.part in layouts:
            r = resolve(layouts, layouts[pp.part], tail, depth + 1, pp.overrides)
            if r is not None:
                return r
    if len(texts) == 1 and len(segs) == 1 and not parts:
        return texts[0]
    return None


# ── data loading ──────────────────────────────────────────────────────────
def msbt_strings(path: Path) -> dict:
    out = {}
    for name, d in iter_msbt_in_szs(path.read_bytes()):
        m = Msbt.parse(d)
        for lb, raw in m.by_label().items():
            out[(name, lb)] = to_markup(raw, m.big_endian)
    return out


def find_ci(root: Path, rel: Path) -> Path | None:
    p = root / rel
    if p.exists():
        return p
    want = str(rel).replace("\\", "/").lower()
    for q in root.rglob("AllMessage.szs"):
        if str(q.relative_to(root)).replace("\\", "/").lower() == want:
            return q
    return None


REGION_DIGIT = {"JPN": "0", "USA": "1", "EUR": "2"}


def load_only(path: Path) -> set:
    """--only file: JSON list of {"msbt": .., "label": ..} -> {(msbt, label)} (title is not compared,
    so a label of the same msbt in another title is checked too)"""
    return {(e["msbt"], e["label"]) for e in json.loads(path.read_text(encoding="utf-8"))}


def layout_pool(mlc: Path, region: str) -> dict:
    """all layouts of the region's system titles (an app's AllMessage carries every app's text);
    other regions' layouts fill names the region lacks"""
    pool: dict = {}
    order = [region] + [r for r in REGION_DIGIT if r != region]
    for r in order:
        d = REGION_DIGIT[r]
        for hi in ("00050010", "00050030"):
            base = mlc / "sys" / "title" / hi
            if not base.exists():
                continue
            for t in sorted(base.iterdir()):
                lo = t.name.lower()
                if len(lo) == 8 and lo[5] == d and lo.startswith("100"):
                    for k, v in bflyt.collect(t).items():
                        pool.setdefault(k, v)
    return pool


def build(a) -> Path:
    """--translations: build the region with tools/build.py / port_region.py into --workdir"""
    import subprocess
    tools = Path(__file__).resolve().parent
    out = a.workdir / f"build-{a.region}" / "storage_mlc"
    if a.region == "JPN":
        cmd = [sys.executable, "-I", str(tools / "build.py"), "--orig", str(a.orig),
               "--translations", str(a.translations), "--out", str(out)]
    else:
        cmd = [sys.executable, "-I", str(tools / "port_region.py"), "--cdn", str(a.cdn),
               "--translations", str(a.translations), "--out", str(out), "--region", a.region]
    import shutil
    shutil.rmtree(out, ignore_errors=True)
    subprocess.run(cmd, check=True, stdout=subprocess.DEVNULL)
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--region", required=True, choices=sorted(REGION_DIGIT))
    ap.add_argument("--ko", type=Path, help="already built storage_mlc to check")
    ap.add_argument("--translations", type=Path, help="translation table dir: build it first (into --workdir)")
    ap.add_argument("--workdir", type=Path, default=Path("../work/wiiu-fit"))
    ap.add_argument("--orig", type=Path, help="original storage_mlc (JPN)")
    ap.add_argument("--cdn", type=Path, help="CDN cache (<TID>/files/content/<lang>/..)")
    ap.add_argument("--mlc", type=Path, required=True, help="mlc01 with the system titles installed (layouts)")
    ap.add_argument("--font-ko", type=Path, nargs="+", required=True,
                    help="fonts used to draw the Korean text, in fallback order")
    ap.add_argument("--font-orig", type=Path, nargs="+", required=True)
    ap.add_argument("--json", type=Path, required=True)
    ap.add_argument("--lang", action="append", default=[], help="only these language folders")
    ap.add_argument("--only", type=Path, help='JSON list of {"msbt", "label"}: check only these labels '
                    '(tools/fitcheck_changed.py); the report then also lists them under "checked"')
    a = ap.parse_args()
    if a.translations:
        a.ko = build(a)
    if not a.ko:
        ap.error("--ko or --translations needed")
    only = load_only(a.only) if a.only else None
    checked = []
    fk, fo = Chain(a.font_ko), Chain(a.font_orig)
    layouts = layout_pool(a.mlc, a.region)
    print(f"layouts: {len(layouts)}", flush=True)

    issues = []
    stats = collections.Counter()
    fallback_chars: collections.Counter = collections.Counter()
    for kp in sorted(a.ko.rglob("AllMessage.szs")):
        rel = kp.relative_to(a.ko)
        hi, lo, lang = rel.parts[2].lower(), rel.parts[3].lower(), rel.parts[5]
        if a.lang and lang.lower() not in [x.lower() for x in a.lang]:
            continue
        tid = (hi + lo).upper()
        op = find_ci(a.orig, rel) if a.orig else None
        if op is None and a.cdn:
            op = next((a.cdn / tid / "files").glob(f"content/{lang}/*/AllMessage.szs"), None)
        if op is None:
            print(f"{tid} {lang}: original not found, skipped")
            continue
        K, O = msbt_strings(kp), msbt_strings(op)
        st = collections.Counter()
        for (mname, label), ko in K.items():
            if only is not None and (mname, label) not in only:
                continue
            if not HANGUL.search(ko):
                continue
            st["korean"] += 1
            orig = O.get((mname, label), "")
            plain = TAGRE.sub("", ko)
            miss = sorted({c for c in plain if c not in "\n" and not fk.has(c)})
            fallback_chars.update(fk.which(c) for c in plain if c not in "\n")
            base = {"title": tid, "lang": lang, "msbt": mname, "label": label, "ko": ko}
            if miss:
                issues.append({**base, "kind": "glyph", "chars": "".join(miss)})
                st["glyph"] += 1
            pane = None
            parts = mname.split("/")
            if mname.startswith("LayoutMessage.sarc/") and len(parts) >= 3:
                lay = layouts.get(parts[-2])
                if lay is not None:
                    pane = resolve(layouts, lay, label)
            if pane is not None and pane.fsx > 0 and pane.w > 1:
                ow, oh, on = measure(orig, fo, pane.fsx, pane.fsy, pane.char_space, pane.line_space) if orig else (0, 0, 0)
                if ow > pane.w * MISLINK:  # the original itself cannot be in this box: wrong link
                    st["mislink"] += 1
                    pane = None
            if only is not None:
                checked.append({"title": tid, "lang": lang, "msbt": mname, "label": label,
                                "linked": bool(pane is not None and pane.fsx > 0 and pane.w > 1)})
            if pane is not None and pane.fsx > 0 and pane.w > 1:
                st["linked"] += 1
                kw, kh, kn = measure(ko, fk, pane.fsx, pane.fsy, pane.char_space, pane.line_space)
                if ow > pane.w * 1.001:
                    st["orig_over_w"] += 1
                box = {"box_w": round(pane.w, 1), "box_h": round(pane.h, 1), "font": [round(pane.fsx, 1), round(pane.fsy, 1)]}
                if kw > pane.w * 1.001 and kw > ow * TOL:
                    issues.append({**base, "kind": "width", "ratio": round(kw / pane.w, 3),
                                   "orig_ratio": round(ow / pane.w, 3), **box})
                    st["width"] += 1
                if kh > pane.h * 1.001 and kn > on and kh > oh * TOL:
                    issues.append({**base, "kind": "height", "ratio": round(kh / pane.h, 3),
                                   "orig_ratio": round(oh / pane.h, 3), "lines": kn, "orig_lines": on, **box})
                    st["height"] += 1
            else:
                st["unlinked"] += 1
                if orig and not HANGUL.search(orig):
                    kw, _, kn = measure(ko, fk, 1, 1.28, 0, 0)
                    ow, _, on = measure(orig, fo, 1, 1.28, 0, 0)
                    if ow > 0 and kw > ow * RISK and kw > 3:
                        issues.append({**base, "kind": "risk", "ratio": round(kw / ow, 3), "lines": kn, "orig_lines": on})
                        st["risk"] += 1
        stats.update(st)
        print(f"{tid} {lang:13} korean={st['korean']:5} linked={st['linked']:5} unlinked={st['unlinked']:5} "
              f"width={st['width']:3} height={st['height']:3} risk={st['risk']:3} glyph={st['glyph']:3} "
              f"(orig_over_w={st['orig_over_w']})", flush=True)
    a.json.parent.mkdir(parents=True, exist_ok=True)
    stats["glyphs_by_font"] = {str(a.font_ko[i].name) if i >= 0 else "missing": n for i, n in fallback_chars.items()}
    out = {"region": a.region, "stats": dict(stats), "issues": issues}
    if only is not None:
        out["checked"] = checked
    a.json.write_text(json.dumps(out,
                                 ensure_ascii=False, indent=1), encoding="utf-8")
    print("TOTAL", dict(stats))
    return 0


if __name__ == "__main__":
    sys.exit(main())
