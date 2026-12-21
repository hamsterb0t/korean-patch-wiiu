"""Run tools/fitcheck.py only on the Korean strings that changed since a git ref.

1. reads translations/**/*.ko.json at --base (default origin/main, else main) and at --head
   (default: the working tree), and lists every label whose "ko" value was added or changed,
2. passes the system-title labels (translations[/overlay|/regional]/<hi>-<lo>.ko.json) to fitcheck
   with --only, builds from the head's translations unless --ko/--translations is given,
3. prints one row per changed label (file, label, result, over-by) and exits 1 if any overflows.

App and manual tables (translations/apps, translations/manual) are listed as "대상 아님": fitcheck
only reads the system titles' AllMessage.szs. Nothing from the original files is written to the repo.

  python -I tools/fitcheck_changed.py --list                       # changed labels only (no originals)
  python -I tools/fitcheck_changed.py --base main -- --region JPN --orig "<원본 storage_mlc>" \\
      --mlc ../work/emu/cemu-sys/mlc01 --font-ko <합성 CafeStd> --font-orig <원본 CafeStd>
Everything after "--" (or any option this script does not know) goes to fitcheck.py as is.
Windows: scripts/check_changed_fit.ps1 wraps this.
"""
from __future__ import annotations

import argparse
import io
import json
import re
import subprocess
import sys
import tarfile
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
TID = re.compile(r"^([0-9a-fA-F]{8})-([0-9a-fA-F]{8})$")
PROBLEMS = ("glyph", "width", "height", "risk")


def git(repo: Path, *args: str) -> bytes:
    r = subprocess.run(["git", "-C", str(repo), *args], capture_output=True)
    if r.returncode:
        raise SystemExit(f"git {' '.join(args)}: {r.stderr.decode(errors='replace').strip()}")
    return r.stdout


def default_base(repo: Path) -> str:
    for ref in ("origin/main", "main"):
        if subprocess.run(["git", "-C", str(repo), "rev-parse", "--verify", "-q", ref + "^{commit}"],
                          capture_output=True).returncode == 0:
            return ref
    raise SystemExit("--base needed (no origin/main or main)")


def flatten(table: dict) -> dict:
    """{"strings": {msbt: {label: {"ko": ..} | str}}} -> {(msbt, label): ko}"""
    out = {}
    for msbt, labels in (table.get("strings") or {}).items():
        if not isinstance(labels, dict):
            continue
        for label, e in labels.items():
            ko = e.get("ko") if isinstance(e, dict) else e
            if isinstance(ko, str):
                out[(msbt, label)] = ko
    return out


def _load(data: bytes, name: str) -> dict:
    try:
        return flatten(json.loads(data.decode("utf-8-sig")))
    except (ValueError, AttributeError) as e:
        raise SystemExit(f"{name}: not a translation table ({e})")


def archive(repo: Path, ref: str) -> tarfile.TarFile:
    return tarfile.open(fileobj=io.BytesIO(git(repo, "archive", "--format=tar", ref, "--", "translations")))


def tables_at(repo: Path, ref: str | None) -> dict:
    """{repo-relative path: {(msbt, label): ko}} of translations/**/*.ko.json; ref None = working tree"""
    out = {}
    if ref is None:
        for p in sorted((repo / "translations").rglob("*.ko.json")):
            rel = p.relative_to(repo).as_posix()
            out[rel] = _load(p.read_bytes(), rel)
        return out
    with archive(repo, ref) as tf:
        for m in tf.getmembers():
            if m.isfile() and m.name.endswith(".ko.json"):
                out[m.name] = _load(tf.extractfile(m).read(), f"{ref}:{m.name}")
    return out


def is_system(rel: str) -> bool:
    """a system title table (what fitcheck measures): <hi>-<lo>.ko.json outside apps/ and manual/"""
    parts = rel.split("/")
    return (bool(TID.match(parts[-1][: -len(".ko.json")]))
            and not any(d in ("apps", "manual", "pack") for d in parts[1:-1]))


def changed_labels(repo: Path, base: str, head: str | None = None) -> list[dict]:
    """labels whose Korean text was added or changed between base and head (None = working tree)"""
    old, new = tables_at(repo, base), tables_at(repo, head)
    rows = []
    for rel in sorted(new):
        before = old.get(rel, {})
        for (msbt, label), ko in sorted(new[rel].items()):
            if before.get((msbt, label)) != ko:
                rows.append({"file": rel, "msbt": msbt, "label": label, "ko": ko,
                             "old": before.get((msbt, label)), "system": is_system(rel)})
    return rows


def results(changes: list[dict], report: dict | None) -> list[dict]:
    """fitcheck report (with "checked") -> one result per changed label; "bad" marks an overflow"""
    issues: dict = {}
    for i in (report or {}).get("issues", []):
        issues.setdefault((i["msbt"], i["label"]), []).append(i)
    checked: dict = {}
    for c in (report or {}).get("checked", []):
        checked.setdefault((c["msbt"], c["label"]), []).append(c)
    out = []
    for ch in changes:
        key = (ch["msbt"], ch["label"])
        bad, res = False, ""
        if not ch["system"]:
            res = "대상 아님(앱·설명서)"
        elif report is None:
            res = "-"
        elif key in issues:
            bad, parts = True, []
            for i in issues[key]:
                if i["kind"] in ("width", "height"):
                    parts.append(f"{i['kind']} +{(i['ratio'] - 1) * 100:.1f}%"
                                 f" (원문 {i.get('orig_ratio', 0) * 100:.0f}%)")
                elif i["kind"] == "risk":
                    parts.append(f"risk 원문의 {i['ratio'] * 100:.0f}%")
                else:
                    parts.append(f"glyph {i.get('chars', '')}")
            res = "넘침: " + ", ".join(dict.fromkeys(parts))
        elif key in checked:
            res = "OK(글상자)" if any(c["linked"] for c in checked[key]) else "OK(상자 없음, 원문 비교)"
        else:
            res = "확인 못 함(빌드·원본에 없거나 한글 없음)"
        out.append({**ch, "result": res, "bad": bad})
    return out


def show(text: str, n: int = 40) -> str:
    t = text.replace("\n", "/")
    return t if len(t) <= n else t[: n - 1] + "…"


def print_table(rows: list[dict]) -> None:
    for r in rows:
        f = r["file"].removeprefix("translations/")
        lab = r["msbt"].rsplit("/", 1)[-1].removesuffix(".msbt") + ":" + r["label"]
        print(f"{f}\t{lab}\t{r['result']}\t{show(r['ko'])}")


def main(argv: list[str] | None = None) -> int:
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(errors="replace")
    ap = argparse.ArgumentParser(allow_abbrev=False, description=__doc__.split("\n")[0],
                                 epilog="other options (or everything after --) go to fitcheck.py")
    ap.add_argument("--repo", type=Path, default=ROOT)
    ap.add_argument("--base", help="git ref to compare with (default origin/main, else main)")
    ap.add_argument("--head", help="git ref with the new translations (default: working tree)")
    ap.add_argument("--list", action="store_true", help="only list the changed labels, run nothing")
    a, rest = ap.parse_known_args(argv)
    if rest[:1] == ["--"]:
        rest = rest[1:]
    base = a.base or default_base(a.repo)
    changes = changed_labels(a.repo, base, a.head)
    system = [c for c in changes if c["system"]]
    print(f"{base} -> {a.head or '작업 트리'}: 바뀐 번역 {len(changes)}줄 (fitcheck 대상 {len(system)}줄)")
    if a.list or not system:
        print_table(results(changes, None))
        return 0
    with tempfile.TemporaryDirectory() as td:
        td = Path(td)
        only = td / "only.json"
        only.write_text(json.dumps([{"msbt": c["msbt"], "label": c["label"]} for c in system],
                                   ensure_ascii=False), encoding="utf-8")
        args = list(rest)
        if "--json" in args:
            report_path = Path(args[args.index("--json") + 1])
        else:
            report_path = td / "report.json"
            args += ["--json", str(report_path)]
        if "--ko" not in args and "--translations" not in args:
            tr = a.repo / "translations"
            if a.head:
                with archive(a.repo, a.head) as tf:
                    tf.extractall(td / "head", filter="data") if hasattr(tarfile, "data_filter") \
                        else tf.extractall(td / "head")
                tr = td / "head" / "translations"
            args += ["--translations", str(tr)]
        elif a.head:
            print("주의: --ko/--translations를 직접 줘서 --head의 번역이 아니라 그 경로를 검사해요")
        cmd = [sys.executable, "-I", str(ROOT / "tools" / "fitcheck.py"), *args, "--only", str(only)]
        r = subprocess.run(cmd)
        if r.returncode or not report_path.exists():
            print(f"fitcheck.py 실패 (종료 코드 {r.returncode})")
            return 2
        report = json.loads(report_path.read_text(encoding="utf-8"))
    rows = results(changes, report)
    print("\n파일\t레이블\t결과\t새 번역")
    print_table(rows)
    bad = sum(r["bad"] for r in rows)
    print(f"넘침 {bad}줄" if bad else "넘침 없음")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
