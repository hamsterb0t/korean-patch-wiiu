"""Build the complete Korean patch for one region from the user's own original files.

  python -I tools/build_release.py --region JPN --orig "<JPN original storage_mlc>" --cdn <cdn cache> --out dist/v2.0-JPN
  python -I tools/build_release.py --region USA --cdn <cdn cache> --out dist/v2.0-USA

Inputs (never in the repo): JPN originals (storage_mlc backup or CDN cache via a CDN download tool (not included)),
USA/EUR originals from the CDN cache (<cdn>/<TID>/files/...), the system font title 0005001B10042400
(CafeStd.ttf + CafeKr.ttf), the HOME button menu 000500301001x00A (Hbm.pack, meta.xml),
the error viewer 0005001B10051000 (erreula.pack), the country/region names 0005001B10052000 and the
software keyboard 0005001B1004F000 (swkbd.pack; both from --orig, --mlc or the CDN cache, skipped when
missing), and for the redrawn pictures (translations/images:
Miiverse 000500301001600A, Nintendo eShop 1001400A, Internet Browser 1001200A, transfer 0005001010062000,
System Settings 0005001010047x00 plus, for every region, the Japanese 0005001010047000 (base of the
Korean capture diffs) and the American 0005001010047100 (base of two small TV-remote pictures);
x = region digit) those titles installed with a CDN download tool (not included) into <dir>, passed as --mlc <dir>.
Output: <out>/storage_mlc/sys/title/... — the files to copy over the console's MLC (see README).
"""
from __future__ import annotations

import argparse
import json
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
DIGIT = {"JPN": "0", "USA": "1", "EUR": "2"}
LANGS = {"JPN": ["JpJapanese"], "USA": ["UsEnglish", "UsFrench", "UsSpanish", "UsPortuguese"],
         "EUR": ["EuEnglish", "EuFrench", "EuGerman", "EuItalian", "EuSpanish", "EuPortuguese", "EuDutch", "EuRussian"]}


# titles with every region's languages in one copy: 0005001B10052000 (country/region names),
# 0005001B1004F000 (software keyboard, swkbd.pack) and 0005001B10051000 (error viewer, erreula.pack). Every language is made Korean in every build, so the
# JPN/USA/EUR results stay byte-identical (one path = one result for the patch package).
COUNTRY_TID, SWKBD_TID = "0005001B10052000", "0005001B1004F000"
PACK_LANGS = [lang for langs in LANGS.values() for lang in langs]


def korean_names(data: bytes, country: bool) -> bytes:
    """One country/region name file of 0005001B10052000 with the original's own Korean column copied over the
    other languages'. u32 count, then records: header (country.bin 12 bytes, else 4), 16 language slots of 0x80
    bytes (UTF-16BE, slot 7 = Korean), 16 sort-order bytes (one per language), rest."""
    size, head = (2108, 12) if country else (2072, 4)
    if (len(data) - 4) % size:
        raise ValueError("unexpected country/region name file size")
    out = bytearray(data)
    for o in range(4 + head, len(data), size):
        ko, order = data[o + 7 * 0x80:o + 8 * 0x80], data[o + 0x807]
        if not ko[:2].strip(b"\0"):
            continue  # no Korean name: keep the original record
        out[o:o + 0x800] = ko * 16
        out[o + 0x800:o + 0x810] = bytes([order]) * 16
    return bytes(out)


def system_data(roots: list[Path], translations: Path, digit: str, mlc: Path) -> None:
    """Titles no other build step covers: country/region names, the software keyboard's messages
    (translations/pack/swkbd.ko.json) and the names (meta.xml) build_pack.py cannot write: the 00050030
    applets, and titles whose original is in none of the folders build_pack.py reads (JPN: --orig, USA/EUR: CDN)."""
    sys.path.insert(0, str(HERE))
    import build_pack
    from apps import title_dir

    roots = [p / "sys/title" if (p / "sys/title").is_dir() else p for p in roots]

    def dest(tid: str, rel: str, data: bytes) -> None:
        f = mlc / "sys/title" / tid[:8].lower() / tid[8:].lower() / rel
        f.parent.mkdir(parents=True, exist_ok=True)
        f.write_bytes(data)

    src = title_dir(roots, COUNTRY_TID)
    files = sorted(src.glob("content/00/*/*.bin")) if src else []
    for f in files:
        dest(COUNTRY_TID, f.relative_to(src).as_posix(), korean_names(f.read_bytes(), f.name == "country.bin"))
    print(f"country/region names {COUNTRY_TID}: {len(files)} files" + ("" if files else " (MISSING original, skipped)"))

    src = title_dir(roots, SWKBD_TID)
    rel = "content/00/swkbd/swkbd.pack"
    if src and (src / rel).is_file():
        build_pack.INNER["swkbd"] = "Message/SWKBDMessage.szs"
        table = json.loads((translations / "pack/swkbd.ko.json").read_text(encoding="utf-8"))["strings"]
        tmp = mlc.parent / "swkbd.pack.tmp"
        tmp.write_bytes((src / rel).read_bytes())
        strings = mismatch = 0
        for lang in PACK_LANGS:
            cur, st = build_pack.build_one(tmp, "swkbd", lang, table,
                                          build_pack.load_regional(translations / "regional", lang))
            tmp.write_bytes(cur)
            strings, mismatch = strings + st["strings"], mismatch + st["tag_mismatch_kept"]
        dest(SWKBD_TID, rel, tmp.read_bytes())
        tmp.unlink()
        print(f"software keyboard {SWKBD_TID}: {strings} strings, tag mismatch kept {mismatch}")
    else:
        print(f"software keyboard {SWKBD_TID}: MISSING original, skipped")

    meta = json.loads((translations / "pack/meta.ko.json").read_text(encoding="utf-8"))["strings"]
    for key, fields in meta.items():
        if "-" not in key:
            continue  # "hbm": build_pack.py
        hi, low = key.split("-")
        tid = hi + (low if low == "1001a10a" else low[:5] + digit + low[6:]).upper()
        found = [f for f in (d / "meta/meta.xml" for d in (title_dir([p], tid) for p in roots) if d) if f.is_file()]
        if hi == "00050010" and (mlc / "sys/title" / tid[:8].lower() / tid[8:].lower() / "meta/meta.xml").is_file():
            continue  # build_pack.py wrote it (JPN: from --orig, USA/EUR: from the CDN cache)
        mx = found[0] if found else None
        if mx is None:
            print(f"meta {key}: MISSING original {tid}, skipped")
            continue
        raw = mx.read_bytes()
        bom = b"\xef\xbb\xbf" if raw.startswith(b"\xef\xbb\xbf") else b""
        xml = build_pack.patch_meta(raw.decode("utf-8-sig"), {f.replace("_ja", ""): e["ko"] for f, e in fields.items()})
        dest(tid, "meta/meta.xml", bom + xml.encode("utf-8"))
        print(f"meta {key}: {fields['shortname_ja']['ko']}")


def run(*args: str) -> None:
    print(">", " ".join(args[2:4]), "...")
    subprocess.run([sys.executable, "-I", *args], check=True)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--region", choices=sorted(DIGIT), required=True)
    ap.add_argument("--orig", type=Path, help="JPN original storage_mlc (for --region JPN)")
    ap.add_argument("--cdn", type=Path, required=True, help="CDN cache with <TID>/files/...")
    ap.add_argument("--translations", type=Path, default=HERE.parent / "translations")
    ap.add_argument("--fonts", type=Path, help="folder with CafeStd.ttf and CafeKr.ttf (default: <cdn>/0005001B10042400/files/content)")
    ap.add_argument("--erreula", type=Path, help="original erreula.pack (default: <cdn>/0005001B10051000/files/content/00/erreula/erreula.pack)")
    ap.add_argument("--mlc", type=Path, action="append", default=[],
                    help="extra original source: an installed mlc01/sys/title tree (installed with a CDN download tool, not included) "
                         "for the titles whose pictures are redrawn (translations/images)")
    ap.add_argument("--no-images", action="store_true", help="skip the redrawn pictures (translations/images)")
    ap.add_argument("--masters", type=Path, help="Korean picture masters folder (private): use those PNGs directly "
                                                 "instead of restoring them from translations/images/diff + originals")
    ap.add_argument("--out", type=Path, required=True)
    a = ap.parse_args()
    mlc = a.out / "storage_mlc"
    d = DIGIT[a.region]
    fonts = a.fonts or a.cdn / "0005001B10042400/files/content"
    erreula = a.erreula or a.cdn / "0005001B10051000/files/content/00/erreula/erreula.pack"
    hbm_tid = f"0005003010010{d}0A"
    hbm = a.cdn / hbm_tid / "files/content/Common/Package/Hbm.pack"

    if a.region == "JPN":
        if not a.orig:
            ap.error("--orig is required for JPN")
        run(str(HERE / "build.py"), "--orig", str(a.orig), "--translations", str(a.translations), "--out", str(mlc))
        meta_root = a.orig
    else:
        run(str(HERE / "port_region.py"), "--cdn", str(a.cdn), "--translations", str(a.translations), "--out", str(mlc),
            "--region", a.region)
        meta_root = None
    font_out = mlc / "sys/title/0005001b/10042400/content/CafeStd.ttf"
    font_out.parent.mkdir(parents=True, exist_ok=True)
    run(str(HERE / "font_merge.py"), "--std", str(fonts / "CafeStd.ttf"), "--kr", str(fonts / "CafeKr.ttf"),
        "--translations", str(a.translations), "--out", str(font_out))
    pack = [str(HERE / "build_pack.py"), "--hbm", str(hbm), "--hbm-tid", hbm_tid.lower(), "--erreula", str(erreula),
            "--translations", str(a.translations / "pack"), "--out", str(mlc), "--meta-digit", d]
    for lang in LANGS[a.region]:
        pack += ["--lang", lang]
    for lang in PACK_LANGS:
        pack += ["--erreula-lang", lang]
    if meta_root:
        pack += ["--meta-root", str(meta_root)]
    else:
        metas = a.out / "_meta"  # work copies in the mlc layout; the originals' folder is only read
        pack += ["--meta-root", str(metas)]
        for tid_dir in sorted(a.cdn.glob(f"00050010*")):
            mx = tid_dir / "files/meta/meta.xml"
            if mx.exists() and tid_dir.name[13] == d:
                dest = metas / "sys/title" / tid_dir.name[:8].lower() / tid_dir.name[8:].lower() / "meta/meta.xml"
                dest.parent.mkdir(parents=True, exist_ok=True)
                dest.write_bytes(mx.read_bytes())
    eula = a.cdn / "0005001B10050000/files/content/00"
    if eula.exists():
        pack += ["--eula", str(eula)]
    run(*pack)
    system_data(([a.orig] if a.orig else []) + a.mlc + [a.cdn], a.translations, d, mlc)
    if any((a.translations / "apps").glob("*.ko.json")):
        # built-in apps outside AllMessage.szs (Mii Studio, transfer, eShop add-on content, DRMApp, ...)
        apps = [str(HERE / "apps.py"), "build", "--region", a.region, "--translations", str(a.translations / "apps"),
                "--out", str(mlc), "--src", str(a.cdn)]
        for root in ([a.orig] if a.orig else []) + a.mlc:
            apps += ["--src", str(root)]
        run(*apps)
    if any((a.translations / "manual").glob("*.ko.json")):
        # electronic manuals (.bfma): Wii U e-Manual, health & safety, Mii Studio, Wii U Chat, browser
        man = [str(HERE / "manual.py"), "release", "--region", a.region, "--translations", str(a.translations / "manual"),
               "--fonts", str(fonts), "--out", str(mlc), "--src", str(a.cdn)]
        for root in ([a.orig] if a.orig else []) + a.mlc:
            man += ["--src", str(root)]
        if not a.no_images and (a.translations / "images/manual-jpeg.json").is_file():
            man += ["--images", str(a.translations / "images")]  # Korean screen pictures inside the manuals
            if a.masters:
                man += ["--masters", str(a.masters)]
        run(*man)
    if not a.no_images and any((a.translations / "images").glob("*.json")):
        img = [str(HERE / "build_images.py"), "--region", a.region, "--fonts", str(fonts),
               "--recipes", str(a.translations / "images"), "--out", str(mlc), "--src", str(a.cdn)]
        for root in ([a.orig] if a.orig else []) + a.mlc:
            img += ["--src", str(root)]
        if a.masters:
            img += ["--masters", str(a.masters)]
        run(*img)
    print("done:", mlc)
    return 0


if __name__ == "__main__":
    sys.exit(main())
