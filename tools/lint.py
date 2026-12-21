"""Compare a translated Wii U system message patch against the original files.

For every AllMessage.szs under --ko (storage_mlc layout) finds the matching
original under --ja and reports per title:
  broken    – control tag param length overruns / missing terminator
  tagdiff   – tag sequence differs from the original string
  missing   – labels present in the original but absent in the patch
  untranslated – identical to the original and still contains kana/kanji

Usage:
  python -I tools/lint.py --ko <patch storage_mlc> --ja <original storage_mlc> [--json out.json] [-v]
"""
from __future__ import annotations

import argparse
import json
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from msbt import Msbt, iter_msbt_in_szs, tag_signature, tokenize, visible_text  # noqa: E402

JA = re.compile(r"[぀-ヿ一-鿿]")


def load(path: Path) -> dict[tuple[str, str], bytes]:
    out = {}
    for name, data in iter_msbt_in_szs(path.read_bytes()):
        m = Msbt.parse(data)
        for label, raw in m.by_label().items():
            out[(name, label)] = raw
    return out


def find_original(ja_root: Path, rel: Path) -> Path | None:
    p = ja_root / rel
    if p.exists():
        return p
    want = str(rel).lower()
    return next((q for q in ja_root.rglob("AllMessage.szs") if str(q.relative_to(ja_root)).lower() == want), None)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--ko", required=True, type=Path)
    ap.add_argument("--ja", required=True, type=Path)
    ap.add_argument("--json", type=Path)
    ap.add_argument("-v", "--verbose", action="store_true")
    a = ap.parse_args()

    report = {}
    for kp in sorted(a.ko.rglob("AllMessage.szs")):
        rel = kp.relative_to(a.ko)
        title = "/".join(rel.parts[2:4])
        jp = find_original(a.ja, rel)
        K = load(kp)
        J = load(jp) if jp else {}
        r = {"file": str(rel), "ko": len(K), "ja": len(J), "broken": [], "tagdiff": [], "missing": [], "untranslated": []}
        for key, raw in K.items():
            _, problems = tokenize(raw)
            if problems:
                r["broken"].append({"key": list(key), "problems": problems, "text": visible_text(raw)})
            if key in J:
                if tag_signature(raw) != tag_signature(J[key]):
                    r["tagdiff"].append({"key": list(key), "ko": visible_text(raw), "ja": visible_text(J[key])})
                if raw == J[key] and JA.search(visible_text(raw)):
                    r["untranslated"].append({"key": list(key), "ja": visible_text(raw)})
        r["missing"] = [{"key": list(k), "ja": visible_text(J[k])} for k in J if k not in K]
        report[title] = r
        print(f"{title:20} ko={r['ko']:5} ja={r['ja']:5} broken={len(r['broken']):3} tagdiff={len(r['tagdiff']):3} "
              f"missing={len(r['missing']):3} untranslated={len(r['untranslated']):3}")
        if a.verbose:
            for kind in ("broken", "missing"):
                for item in r[kind][:10]:
                    print(f"   {kind.upper():8} {item['key'][0]} :: {item['key'][1]}")
    if a.json:
        a.json.write_text(json.dumps(report, ensure_ascii=False, indent=1), encoding="utf-8")
    return 0


if __name__ == "__main__":
    sys.exit(main())
