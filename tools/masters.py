"""Korean picture masters: the finished Korean textures are kept as PNG files (one per picture) and the
build only re-encodes them into the original's format. The masters are Nintendo-derived and stay private;
the repository holds only, per master, the RGBA XOR difference against the user's own original texture
(and sha1 hashes), so anyone who has the same originals rebuilds pixel-identical masters.

  1. first creation (drawing tool, from the drawing recipes in translations/images-src):
     python -I tools/masters.py export --src <cdn> --src <mlc01/sys/title> --fonts <dir> --masters <dir>
  2. after a master was edited (picture editor or script), regenerate the diffs and build recipes:
     python -I tools/masters.py diff --src ... --masters <dir>
     -> translations/images/<title>.json (build recipes), translations/images/diff/<app>/*.xor.z,
        translations/images/masters.json (which picture uses which master), translations/images/MASTERS.md
  3. build (tools/build_release.py / build_images.py): default restores each master from the diff and the
     user's original; --masters <dir> uses the master files directly.

One master per picture: the same master goes into every region (JPN/USA/EUR) and every language copy;
copies of another size get the master scaled (build_images.py). The structure (which file, which
textures receive the picture, which regions) comes from the drawing recipes; the master for each drawing
recipe image is listed in masters.json ("specs": "<title>/<id>" -> "<app>/<name>.png").
"""
from __future__ import annotations

import argparse
import hashlib
import json
import sys
import zlib
from pathlib import Path

from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
import build_images as bi  # noqa: E402
import container  # noqa: E402
import texture  # noqa: E402

ROOT = Path(__file__).resolve().parents[1]
SRC_RECIPES = ROOT / "translations/images-src"
OUT_RECIPES = ROOT / "translations/images"
APP = {"00050010-10047000": "system-settings", "00050010-10040000": "wiiu-menu",
       "00050010-10048000": "parental-controls", "00050010-10049000": "user-settings",
       "00050010-10062000": "transfer", "00050030-1001200a": "browser", "00050030-1001400a": "eshop",
       "00050030-1001600a": "miiverse", "00050010-1004a000": "mii-studio", "00050030-1001300a": "tvii"}
# titles whose copies duplicate another title's pictures go last, so the master lands in the owner's folder
ORDER = ["00050030-1001600a", "00050030-1001400a", "00050030-1001200a", "00050010-10062000",
         "00050010-10047000", "00050010-10048000", "00050010-10049000", "00050010-10040000"]
KEEP = ("how", "why", "note", "preview_bg")


def rgba_sha(im: Image.Image) -> str:
    return hashlib.sha1(im.convert("RGBA").tobytes()).hexdigest()


def load_recipes(d: Path) -> list[tuple[Path, dict]]:
    out = [(p, json.loads(p.read_text(encoding="utf-8"))) for p in d.glob("*.json") if p.name not in NOT_TITLE]
    return sorted(out, key=lambda pr: ORDER.index(pr[1]["title"]) if pr[1]["title"] in ORDER else 99)


NOT_TITLE = ("masters.json", "manual-jpeg.json")


def manual_jpeg_diff(a, used: set, rows: list) -> int:
    """electronic manual screen pictures (JPEG inside <group>_jpeg.arc of the .bfma files):
    translations/images-src/manual-jpeg.json lists {manual, file, master}; for every region's original
    JPEG of that name and the master's size, store master RGB XOR original RGB (keyed by the original's sha1)
    -> translations/images/manual-jpeg.json (read by tools/manual.py release)"""
    import manual as man  # noqa: E402
    srcp = a.recipes_src / "manual-jpeg.json"
    if not srcp.is_file():
        return 0
    src = json.loads(srcp.read_text(encoding="utf-8"))
    found: dict[str, list] = {}  # manual -> [(region, arc, file, jpeg bytes)]
    for name in sorted({s["manual"] for s in src["images"]}):
        for region, dg in man.DIGIT.items():
            tidt, relt = man.MANUALS[name]
            tid = f"0005001b10059{dg}00" if name == "wup" else tidt.format(d=dg)
            p = man.find_src(a.src, tid, relt.format(code=man.WUP_CODE[region]))
            if p:
                found.setdefault(name, []).extend((region, an, fn, d) for an, fn, d in man.jpegs(p.read_bytes()))
    problems = 0
    out = {"note": "tools/masters.py diff가 만든다 — 손으로 고치지 말 것. 전자 설명서(.bfma) 안 화면 그림(JPEG)의 한국어 마스터와 "
                   "사용자 원본 JPEG(sha1)의 RGB XOR 차분. tools/manual.py release가 복원해 원본과 같은 양자화표로 다시 인코드한다. "
                   "그린 방법은 translations/images-src/manual-jpeg.json.", "images": []}
    for s in src["images"]:
        mp = a.masters / s["master"]
        if not mp.is_file():
            print(f"NO MASTER {s['master']}")
            problems += 1
            continue
        m = Image.open(mp).convert("RGB")
        msha = man.rgb_sha(m)
        diffs, places = {}, []
        for region, an, fn, data in found.get(s["manual"], []):
            if fn != s["file"]:
                continue
            o = Image.open(__import__("io").BytesIO(data)).convert("RGB")
            if o.size != m.size:
                print(f"{s['manual']}/{fn} {region} {an}: original {o.size} != master {m.size}, skipped")
                continue
            places.append(f"{region}:{an[:-len('_jpeg.arc')]}")
            osha = hashlib.sha1(data).hexdigest()
            if osha in diffs:
                continue
            dp = a.recipes_out / "diff" / f"{s['master'][:-4]}.{osha[:8]}.xor.z"
            diff = zlib.compress(bi.xor_bytes(o.tobytes(), m.tobytes()), 9)
            dp.parent.mkdir(parents=True, exist_ok=True)
            if not dp.is_file() or dp.read_bytes() != diff:
                dp.write_bytes(diff)
            used.add(dp.resolve())
            diffs[osha] = dp.relative_to(a.recipes_out).as_posix()
        if not diffs:
            print(f"MISSING original {s['manual']}/{s['file']}")
            problems += 1
            continue
        out["images"].append({"manual": s["manual"], "file": s["file"], "master": s["master"], "master_sha1": msha,
                              "size": list(m.size), "diffs": diffs, **{k: s[k] for k in KEEP if k in s}})
        rows.append((s["master"], msha, s["manual"], s["file"], places, list(m.size)))
    (a.recipes_out / "manual-jpeg.json").write_text(json.dumps(out, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")
    print(f"manual pictures: {len(out['images'])} masters, {sum(len(r[4]) for r in rows)} placements, problems {problems}")
    return problems


def expander(rec: dict, region: str):
    rdir = rec.get("region_dirs", {}).get(region, "")
    rsuf = rec.get("region_suffix", {}).get(region, "")
    return lambda s: s.replace("{R}", rdir).replace("{S}", rsuf)


def spec_regions(rec: dict, spec: dict) -> list[str]:
    return spec.get("regions", rec.get("regions", list(bi.DIGIT)))


def base_of(rec: dict, spec: dict, region: str) -> tuple[str, str, list]:
    """(title id, file, member chain) of the original the picture was drawn on, for this region's build"""
    if spec.get("source_file"):
        return spec.get("source_title", bi.region_tid(rec["title"], region)), spec["source_file"], spec["source"]
    return bi.region_tid(rec["title"], region), expander(rec, region)(spec["file"]), spec["source"]


class Originals:
    def __init__(self, roots: list[Path]):
        self.roots, self.files, self.members = roots, {}, {}

    def member(self, tid: str, rel: str, chain: list) -> bytes | None:
        key = (tid, rel, tuple(chain))
        if key not in self.members:
            if (tid, rel) not in self.files:
                p = bi.find_source(self.roots, tid, rel)
                self.files[(tid, rel)] = p.read_bytes() if p else None
            raw = self.files[(tid, rel)]
            try:
                self.members[key] = container.get(raw, list(chain)) if raw is not None else None
            except KeyError:
                self.members[key] = None
        return self.members[key]


def master_name(rec: dict, spec: dict) -> str:
    leaf = (spec["source"] or [spec["file"]])[-1].split("/")[-1].split("^")[0].split(".")[0]
    for suf in ("_JpJa", "_JpJp", "_Us", "_Eu", "_Jp"):
        if leaf.endswith(suf):
            leaf = leaf[: -len(suf)]
    return f"{APP.get(rec['title'], rec['title'])}/{leaf}.png"


def cmd_export(a) -> int:
    orig = Originals(a.src)
    mmap = {"masters": {}, "specs": {}}
    by_sha: dict[str, str] = {}
    for _, rec in load_recipes(a.recipes_src):
        for spec in rec["images"]:
            regions = spec_regions(rec, spec)
            region = "JPN" if "JPN" in regions else regions[0]
            tid, rel, _ = base_of(rec, spec, region)
            p = bi.find_source(a.src, tid, rel)
            if not p:
                print(f"MISSING {tid}/{rel} ({spec['id']})")
                continue
            _, im, _ = bi.render(spec, orig.files.setdefault((tid, rel), p.read_bytes()), a.fonts, a.recipes_src)
            im = im.convert("RGBA")
            sha = rgba_sha(im)
            name = by_sha.get(sha) or master_name(rec, spec)
            if sha not in by_sha:
                n = 2
                while name in mmap["masters"]:
                    name = master_name(rec, spec)[:-4] + f"_{n}.png"
                    n += 1
                by_sha[sha] = name
                (a.masters / name).parent.mkdir(parents=True, exist_ok=True)
                im.save(a.masters / name)
                mmap["masters"][name] = {"sha1": sha, "size": list(im.size)}
            mmap["specs"][f"{rec['title']}/{spec['id']}"] = name
            print(f"{rec['title']}/{spec['id']} -> {name}")
    (a.recipes_out / "masters.json").write_text(json.dumps(mmap, ensure_ascii=False, indent=1), encoding="utf-8")
    print(f"{len(mmap['masters'])} masters, {len(mmap['specs'])} pictures")
    return 0


def cmd_diff(a) -> int:
    orig = Originals(a.src)
    mpath = a.recipes_out / "masters.json"
    mmap = json.loads(mpath.read_text(encoding="utf-8"))
    ddir = a.recipes_out / "diff"
    used: set[Path] = set()
    rows = []
    problems = 0
    for name in list(mmap["masters"]):
        im = Image.open(a.masters / name).convert("RGBA")
        mmap["masters"][name] = {"sha1": rgba_sha(im), "size": list(im.size)}
    for _, rec in load_recipes(a.recipes_src):
        out = {k: v for k, v in rec.items() if k != "images"}
        out["note"] = ("빌드용 레시피(tools/masters.py diff가 만든다 — 손으로 고치지 말 것). 그림은 마스터(완성 PNG, 비공개)를 "
                       "원본과 같은 형식으로 인코드해 넣고, 리포에는 마스터와 사용자 원본 텍스처의 RGBA XOR 차분만 있다. "
                       "그린 방법은 translations/images-src/" + f"{rec['title']}.json. " + rec.get("note", ""))
        out["images"] = []
        for spec in rec["images"]:
            key = f"{rec['title']}/{spec['id']}"
            name = mmap["specs"].get(key)
            if not name:
                print(f"NO MASTER for {key}")
                problems += 1
                continue
            m = Image.open(a.masters / name).convert("RGBA")
            msha = mmap["masters"][name]["sha1"]
            stem = name[:-4]
            bases: dict[tuple, dict] = {}
            for region in spec_regions(rec, spec):
                tid, rel, chain = base_of(rec, spec, region)
                fixed = bool(spec.get("source_file"))
                raw = orig.member(tid, rel, chain)
                if raw is None:
                    print(f"MISSING original {tid}/{rel} {chain} ({key}, {region})")
                    problems += 1
                    continue
                o = texture.decode_any(raw).convert("RGBA")
                if o.size != m.size:
                    print(f"{key} {region}: original {o.size} != master {m.size}, no diff for this base")
                    continue
                ssha = hashlib.sha1(raw).hexdigest()
                bkey = (tid if fixed else "{T}", rel if fixed else spec["file"], tuple(chain))
                b = bases.setdefault(bkey, {"title": bkey[0], "file": bkey[1], "source": list(chain), "diffs": {}})
                if ssha in b["diffs"]:
                    continue
                diff = zlib.compress(bi.xor_bytes(o.tobytes(), m.tobytes()), 9)
                dp = ddir / f"{stem}.{ssha[:8]}.xor.z"
                dp.parent.mkdir(parents=True, exist_ok=True)
                if not dp.is_file() or dp.read_bytes() != diff:
                    dp.write_bytes(diff)
                used.add(dp.resolve())
                b["diffs"][ssha] = dp.relative_to(a.recipes_out).as_posix()
            if not bases:
                problems += 1
                continue
            o_spec = {"id": spec["id"], "master": name, "master_sha1": msha, "size": list(m.size),
                      "file": spec["file"], "targets": spec.get("targets", [spec["source"]]),
                      "bases": list(bases.values())}
            if "regions" in spec:
                o_spec["regions"] = spec["regions"]
            o_spec.update({k: spec[k] for k in KEEP if k in spec})
            out["images"].append(o_spec)
            for region in spec_regions(rec, spec):
                ex = expander(rec, region)
                tg = []
                for t in o_spec["targets"]:
                    s = "/".join(ex(x) for x in t)
                    if "{L}" in s:
                        s = s.replace("{L}", "{" + ",".join(rec.get("langs", {}).get(region, [])) + "}")
                    tg.append(s)
                rows.append((name, msha, bi.region_tid(rec["title"], region), ex(spec["file"]), tg))
        (a.recipes_out / f"{rec['title']}.json").write_text(json.dumps(out, ensure_ascii=False, indent=1) + "\n",
                                                           encoding="utf-8")
    mrows: list = []
    problems += manual_jpeg_diff(a, used, mrows)
    for p in ddir.rglob("*.xor.z"):
        if p.resolve() not in used:
            p.unlink()
    mpath.write_text(json.dumps(mmap, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")
    lines = ["# 한국어 그림 마스터 목록",
             "",
             "`tools/masters.py diff`가 만든다. 마스터 = 완성 한국어 PNG(비공개 `<masters>/<경로>`, 리포에 없음). "
             "sha1 = 마스터 RGBA 픽셀의 sha1. 한 마스터가 아래 모든 지역·언어 칸에 들어간다(크기가 다른 칸은 축소·확대).",
             "",
             "글꼴 출처: 그림 글자는 Wii U 내장 한국어 글꼴 CafeKr(Tae-Gothic), Wii 메뉴 그림은 한국판 Wii 글꼴, 3DS 화면은 한국판 3DS 실제 화면. "
             "손글씨: 나눔손글씨 펜(NAVER, SIL OFL 1.1) — `user-settings/acsCreateLA_GuideToNA_001A2.png`의 낙서 「안녕~!!」(글꼴 파일은 리포에 없음).",
             "",
             "| 마스터 | 크기 | sha1 | 타이틀 | 파일 | 넣는 텍스처 |",
             "|---|---|---|---|---|---|"]
    for name, msha, tid, rel, tg in sorted(rows):
        lines.append(f"| `{name}` | {'x'.join(map(str, mmap['masters'][name]['size']))} | `{msha[:12]}` | {tid} | `{rel}` | "
                     + "<br>".join(f"`{t}`" for t in tg) + " |")
    if mrows:
        lines += ["", "## 전자 설명서 화면 그림 (JPEG, `manual-jpeg.json`)", "",
                  "sha1 = 마스터 RGB 픽셀의 sha1. 같은 이름·같은 크기의 그림이 있는 모든 지역·언어 묶음(Common 포함)에 들어간다.", "",
                  "| 마스터 | 크기 | sha1 | 설명서 | 파일 | 넣는 묶음 |", "|---|---|---|---|---|---|"]
        for name, msha, mn, fn, places, size in sorted(mrows):
            lines.append(f"| `{name}` | {'x'.join(map(str, size))} | `{msha[:12]}` | {mn} | `{fn}` | {', '.join(places)} |")
    (a.recipes_out / "MASTERS.md").write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"{len(mmap['masters'])} masters, {len(rows)} placements, {len(used)} diffs, problems {problems}")
    return 1 if problems else 0


def main() -> int:
    container.require_oead()
    sys.stdout.reconfigure(encoding="utf-8")
    ap = argparse.ArgumentParser()
    ap.add_argument("cmd", choices=["export", "diff"])
    ap.add_argument("--src", type=Path, action="append", required=True)
    ap.add_argument("--fonts", type=Path, help="CafeKr.ttf folder (export only)")
    ap.add_argument("--masters", type=Path, required=True, help="master PNG folder (private)")
    ap.add_argument("--recipes-src", type=Path, default=SRC_RECIPES)
    ap.add_argument("--recipes-out", type=Path, default=OUT_RECIPES)
    a = ap.parse_args()
    a.recipes_out.mkdir(parents=True, exist_ok=True)
    return cmd_export(a) if a.cmd == "export" else cmd_diff(a)


if __name__ == "__main__":
    sys.exit(main())
