"""Draw the Korean versions of texts baked into system textures, from the user's own originals.

A recipe (translations/images/<JPN title>.json) says, per image: which texture to start from, what
to erase, which Korean text to draw (font, size, box, colour, alignment, letter spacing) and which
textures receive the result. Only recipes, never Nintendo pixels, are kept in the repository; the
pictures are generated at build time and re-encoded with the original's size, format, tile mode and
swizzle (tools/texture.py), then written back into the same place of the same archive
(tools/container.py: SARC/Yaz0/zlib/OMA/SA01, unchanged members byte for byte).

  python -I tools/build_images.py --region JPN --src <root> [--src <root> ...] --fonts <dir> \
      --recipes translations/images --out dist/v2.x-JPN/storage_mlc [--preview <dir>]

A source root is searched as <root>/<TID>/files/<path> (CDN cache), <root>/sys/title/<hi>/<lo>/<path>
(storage_mlc backup) or <root>/<hi>/<lo>/<path> (mlc01/sys/title). If the output already holds the
file (an earlier build step changed it), that file is patched instead.

Recipe format (all coordinates in texture pixels, boxes are [x0, y0, x1, y1), exclusive end):
{
 "title": "00050030-1001600a",           JPN title id; USA/EUR = region digit 1/2 at low part [5]
 "regions": ["JPN", "USA", "EUR"],
 "images": [{
   "id": "...", "file": "content/initial.oma",
   "source": ["layouts/bodies/Boot.arc", "timg/Logo_JP^l.bflim"],   member chain inside the file
   "source_sha1": "...",                  sha1 of the original texture bytes (input check)
   "targets": [[...chain...], ...],       textures that receive the result (same size)
   "ops": [
     {"op": "base", "from": [...chain...]},          start from another texture of the same size
     {"op": "erase", "box": [...], "fill": "clear" | "rowfill" | [r, g, b, a], "margin": 8},
     {"op": "move", "box": [...], "dx": n, "dy": 0, "fill": "rowfill"},
     {"op": "text", "text": "미버스", "font": "CafeKr.ttf", "box": [...], "size": "fit" | n,
      "align": "center" | "left" | "right", "valign": "center" | "top" | "bottom" | "baseline",
      "color": "sample" | "#rrggbb" | [r, g, b], "sample_box": [...], "sample_from": "source",
      "stroke": 0, "tracking": 0 | "fill", "max_width": 1.0, "dx": 0, "dy": 0},
     {"op": "xor", "data": "diff/<name>.xor.z", "sha1": "..."}   capture-type picture: RGBA XOR difference
                                          against the decoded source (tools/image_diff.py); sha1 = result check
   ]}]
}
Optional, for pictures shared by all regions/languages:
 "region_dirs": {"JPN": "Jp", ...}  -> "{R}" in "file"/"targets";  "region_suffix": {"JPN": "JpJa", ...} -> "{S}"
 "langs": {"USA": ["UsEn", ...]}     -> a target containing "{L}" is written once per language of the region
 image "source_title" + "source_file": draw from that title's file (e.g. the JPN capture for every region);
                                        the targets stay in the region's own "file"
 image "regions": [...]              -> build this image only for these regions (default: the recipe's)
A BFRES texture is addressed as [..., "gsys.bfres", "<texture name>"] (container.py hands out the FTEX).
"""
from __future__ import annotations

import argparse
import hashlib
import json
import sys
import zlib
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

sys.path.insert(0, str(Path(__file__).resolve().parent))
import bflyt  # noqa: E402
import container  # noqa: E402
import texture  # noqa: E402

DIGIT = {"JPN": "0", "USA": "1", "EUR": "2"}


def region_tid(jpn_tid: str, region: str) -> str:
    hi, lo = jpn_tid.lower().split("-")
    return f"{hi}-{lo[:5]}{DIGIT[region]}{lo[6:]}"


def find_source(roots: list[Path], tid: str, rel: str) -> Path | None:
    hi, lo = tid.split("-")
    for r in roots:
        for p in (r / (hi + lo).upper() / "files" / rel, r / "sys/title" / hi / lo / rel, r / hi / lo / rel):
            if p.is_file():
                return p
    return None


# ---------------------------------------------------------------- drawing
def _rgba(c):
    if isinstance(c, str):
        c = c.lstrip("#")
        return tuple(int(c[i:i + 2], 16) for i in (0, 2, 4)) + (255,)
    return tuple(c) + ((255,) if len(c) == 3 else ())


def row_colours(im: Image.Image, box) -> dict[int, tuple]:
    """alpha-weighted colour of the solid pixels of each row in box (for gradient text)"""
    px = im.load()
    out = {}
    for y in range(box[1], box[3]):
        acc, n = [0, 0, 0], 0
        for x in range(box[0], box[2]):
            r, g, b, a = px[x, y]
            if a >= 200:
                acc[0] += r
                acc[1] += g
                acc[2] += b
                n += 1
        if n:
            out[y] = tuple(v // n for v in acc)
    if not out:
        raise ValueError(f"no solid pixels to sample in {box}")
    return out


def _colour_at(rows: dict, y: int):
    if y in rows:
        return rows[y]
    k = min(rows, key=lambda r: abs(r - y))
    return rows[k]


def op_erase(im: Image.Image, op: dict) -> None:
    x0, y0, x1, y1 = op["box"]
    fill = op.get("fill", "clear")
    px = im.load()
    if fill == "clear":
        for y in range(y0, y1):
            for x in range(x0, x1):
                r, g, b, _ = px[x, y]
                px[x, y] = (r, g, b, 0)
    elif fill == "rowfill":  # horizontally uniform background (stripes, vertical gradient)
        m = op.get("margin", 8)
        for y in range(y0, y1):
            side = [px[x, y] for x in list(range(max(0, x0 - m), x0)) + list(range(x1, min(im.width, x1 + m)))]
            side.sort(key=lambda p: p[0] * 3 + p[1] * 6 + p[2])
            c = side[len(side) // 2]
            for x in range(x0, x1):
                px[x, y] = c
    else:
        c = _rgba(fill)
        for y in range(y0, y1):
            for x in range(x0, x1):
                px[x, y] = c


def op_move(im: Image.Image, op: dict) -> None:
    x0, y0, x1, y1 = op["box"]
    piece = im.crop((x0, y0, x1, y1))
    op_erase(im, {"box": op["box"], "fill": op.get("fill", "rowfill"), "margin": op.get("margin", 8)})
    im.paste(piece, (x0 + op.get("dx", 0), y0 + op.get("dy", 0)))


def _layout(font, text, tracking):
    """x positions of each character (left of its advance box) and total advance"""
    xs, x = [], 0.0
    for ch in text:
        xs.append(x)
        x += font.getlength(ch) + tracking
    return xs, x - tracking


def _ink(font, text, tracking, stroke):
    xs, _ = _layout(font, text, tracking)
    l = t = 10 ** 9
    r = b = -10 ** 9
    for ch, x in zip(text, xs):
        if ch.isspace():
            continue
        bl, bt, br, bb = font.getbbox(ch, stroke_width=stroke)
        l, t, r, b = min(l, x + bl), min(t, bt), max(r, x + br), max(b, bb)
    return l, t, r, b


def op_text(im: Image.Image, op: dict, fonts: Path, sample_img: Image.Image) -> dict:
    x0, y0, x1, y1 = op["box"]
    bw, bh = x1 - x0, y1 - y0
    font_path = fonts / op.get("font", "CafeKr.ttf")
    stroke = op.get("stroke", 0)
    text = op["text"]
    maxw = op.get("max_width", 1.0)
    trk = op.get("tracking", 0)

    def fit(size):
        f = ImageFont.truetype(str(font_path), size)
        t = 0 if trk == "fill" else trk
        l, tp, r, b = _ink(f, text, t, stroke)
        return f, (l, tp, r, b)

    if op.get("size", "fit") == "fit":
        size = bh + 16
        while size > 6:
            f, (l, tp, r, b) = fit(size)
            if b - tp <= bh and r - l <= bw * maxw:
                break
            size -= 1
    else:
        size = int(op["size"])
        f, (l, tp, r, b) = fit(size)
    tracking = 0 if trk == "fill" else trk
    if trk == "fill" and len(text) > 1:  # spread the characters over the box width
        tracking = (bw * maxw - (r - l)) / (len(text) - 1)
        l, tp, r, b = _ink(f, text, tracking, stroke)
    ink_w, ink_h = r - l, b - tp
    align, valign = op.get("align", "center"), op.get("valign", "center")
    ox = {"left": x0 - l, "right": x1 - r, "center": x0 + (bw - ink_w) / 2 - l}[align]
    if valign == "baseline":
        oy = y1 - f.getmetrics()[0]
    else:
        oy = {"top": y0 - tp, "bottom": y1 - b, "center": y0 + (bh - ink_h) / 2 - tp}[valign]
    ox += op.get("dx", 0)
    oy += op.get("dy", 0)
    mask = Image.new("L", im.size, 0)
    d = ImageDraw.Draw(mask)
    xs, _ = _layout(f, text, tracking)
    for ch, x in zip(text, xs):
        if not ch.isspace():
            d.text((ox + x, oy), ch, font=f, fill=255, stroke_width=stroke, stroke_fill=255)
    colour = op.get("color", "sample")
    layer = Image.new("RGBA", im.size, (0, 0, 0, 0))
    lp, mp = layer.load(), mask.load()
    bbox = mask.getbbox() or (0, 0, 0, 0)
    if colour == "sample":
        rows = row_colours(sample_img, op.get("sample_box", op["box"]))
        sy0, sy1 = min(rows), max(rows)
        ty0, ty1 = bbox[1], bbox[3] - 1
        for y in range(bbox[1], bbox[3]):  # map the text's rows onto the sampled rows (gradient)
            sy = sy0 + round((y - ty0) * (sy1 - sy0) / max(1, ty1 - ty0)) if op.get("sample_stretch", True) else y
            c = _colour_at(rows, sy)
            for x in range(bbox[0], bbox[2]):
                if mp[x, y]:
                    lp[x, y] = c + (mp[x, y],)
    else:
        c = _rgba(colour)
        for y in range(bbox[1], bbox[3]):
            for x in range(bbox[0], bbox[2]):
                if mp[x, y]:
                    lp[x, y] = c[:3] + (mp[x, y] * c[3] // 255,)
    im.alpha_composite(layer)
    rep = {"text": text, "size": size, "tracking": round(tracking, 2), "ink": list(bbox), "box": op["box"],
           "fits": bbox[0] >= x0 - 1 and bbox[2] <= x1 + 1 and bbox[1] >= y0 - 1 and bbox[3] <= y1 + 1}
    rc = op.get("recenter")
    if rc:  # the line got shorter/longer: move the whole group (icon + kept text + new text) back to centre
        left, (r0, r1) = rc["left"], rc["rows"]
        dx = round(rc["center"] - (left + bbox[2]) / 2)
        if dx:
            op_move(im, {"box": [left, r0, bbox[2] + 1, r1], "dx": dx, "fill": rc.get("fill", "rowfill"),
                         "margin": rc.get("margin", 8)})
        rep["recenter_dx"] = dx
        rep["ink"] = [bbox[0] + dx, bbox[1], bbox[2] + dx, bbox[3]]
    return rep


def xor_bytes(a: bytes, b: bytes) -> bytes:
    return (int.from_bytes(a, "big") ^ int.from_bytes(b, "big")).to_bytes(len(a), "big")


def op_xor(im: Image.Image, op: dict, recipes: Path) -> Image.Image:
    """apply a capture-type difference: RGBA bytes XOR (zlib), made by tools/image_diff.py"""
    raw = zlib.decompress((recipes / op["data"]).read_bytes())
    cur = im.convert("RGBA").tobytes()
    if len(raw) != len(cur):
        raise ValueError(f"{op['data']}: diff is {len(raw)} bytes, picture {len(cur)}")
    out = xor_bytes(cur, raw)
    if op.get("sha1") and hashlib.sha1(out).hexdigest() != op["sha1"]:
        raise ValueError(f"{op['data']}: result differs from the recipe's (wrong original?)")
    return Image.frombytes("RGBA", im.size, out)


def render(img_spec: dict, file_raw: bytes, fonts: Path, recipes: Path | None = None):
    src_raw = container.get(file_raw, img_spec["source"])
    want = img_spec.get("source_sha1")
    got = hashlib.sha1(src_raw).hexdigest()
    if want and want != got:
        raise ValueError(f"{img_spec['id']}: source texture differs from the recipe's (sha1 {got}, recipe {want})")
    orig = texture.decode_any(src_raw)
    im = orig.copy()
    report = []
    for op in img_spec["ops"]:
        kind = op["op"]
        if kind == "base":
            im = texture.decode_any(container.get(file_raw, op["from"])).copy()
        elif kind == "xor":
            im = op_xor(im, op, recipes or Path("."))
        elif kind == "erase":
            op_erase(im, op)
        elif kind == "move":
            op_move(im, op)
        elif kind == "text":
            report.append(op_text(im, op, fonts, orig))
        else:
            raise ValueError(kind)
    return orig, im, report


def master_picture(spec: dict, tid: str, roots: list[Path], masters: Path | None, recipes: Path,
                   cache: dict) -> Image.Image | None:
    """the finished Korean picture of a build recipe image: the master file itself (--masters), or the
    master restored from the user's original texture and the recipe's XOR difference (sha1-checked)"""
    want = spec["master_sha1"]
    if masters and (masters / spec["master"]).is_file():
        im = Image.open(masters / spec["master"]).convert("RGBA")
        if list(im.size) != spec["size"]:
            raise ValueError(f"{spec['master']}: master is {im.size}, recipe {spec['size']} (run tools/masters.py diff)")
        if hashlib.sha1(im.tobytes()).hexdigest() != want:
            print(f"note: master {spec['master']} differs from the recipe (edited; run tools/masters.py diff)")
            im.info["edited"] = True
        return im
    for b in spec["bases"]:
        b_tid = tid if b["title"] == "{T}" else b["title"]
        rel = b["file"] if b["title"] != "{T}" else spec["_file"]
        key = (b_tid, rel)
        if key not in cache:
            p = find_source(roots, b_tid, rel)
            cache[key] = p.read_bytes() if p else b""
        if not cache[key]:
            continue
        try:
            raw = container.get(cache[key], b["source"])
        except KeyError:
            continue
        d = b["diffs"].get(hashlib.sha1(raw).hexdigest())
        if not d:
            continue
        orig = texture.decode_any(raw).convert("RGBA")
        out = xor_bytes(orig.tobytes(), zlib.decompress((recipes / d).read_bytes()))
        if hashlib.sha1(out).hexdigest() != want:
            raise ValueError(f"{spec['master']}: restored picture differs from the master's sha1")
        return Image.frombytes("RGBA", orig.size, out)
    print(f"MISSING original for master {spec['master']} ({spec['id']}): need one of "
          + ", ".join(f"{b['title']}/{b['file']}" for b in spec["bases"]))
    return None


def side_by_side(orig: Image.Image, new: Image.Image, bg=(255, 255, 255, 255)) -> Image.Image:
    w, h = orig.size
    sheet = Image.new("RGBA", (w * 2 + 30, h + 20), bg)
    sheet.alpha_composite(orig.convert("RGBA"), (10, 10))
    sheet.alpha_composite(new.convert("RGBA"), (w + 20, 10))
    return sheet


def main() -> int:
    container.require_oead()
    sys.stdout.reconfigure(encoding="utf-8")
    ap = argparse.ArgumentParser()
    ap.add_argument("--region", choices=sorted(DIGIT), required=True)
    ap.add_argument("--src", type=Path, action="append", required=True)
    ap.add_argument("--fonts", type=Path, required=True, help="folder with CafeKr.ttf (system font title 0005001B10042400)")
    ap.add_argument("--recipes", type=Path, default=Path(__file__).resolve().parents[1] / "translations/images")
    ap.add_argument("--out", type=Path, required=True, help="storage_mlc output root")
    ap.add_argument("--preview", type=Path, help="write original | Korean PNGs here (private)")
    ap.add_argument("--masters", type=Path, help="use the master PNGs in this folder directly (default: restore "
                                                  "them from the recipes' diffs and the originals)")
    ap.add_argument("--only", action="append", default=[], help="recipe title id(s) to build")
    ap.add_argument("--strict", action="store_true", help="fail when an original is missing (default: skip it)")
    a = ap.parse_args()
    summary = {"written": [], "missing": [], "report": []}
    for rp in sorted(a.recipes.glob("*.json")):
        rec = json.loads(rp.read_text(encoding="utf-8"))
        if "title" not in rec:  # masters.json
            continue
        if a.only and rec["title"] not in a.only:
            continue
        if a.region not in rec.get("regions", list(DIGIT)):
            continue
        tid = region_tid(rec["title"], a.region)
        hi, lo = tid.split("-")
        mvp = a.recipes.parent / "layouts" / rp.name
        moves = json.loads(mvp.read_text(encoding="utf-8")) if mvp.is_file() else {}
        rdir = rec.get("region_dirs", {}).get(a.region, "")
        langs = rec.get("langs", {}).get(a.region, [])
        rsuf = rec.get("region_suffix", {}).get(a.region, "")
        expand = lambda s: s.replace("{R}", rdir).replace("{S}", rsuf)  # noqa: E731
        by_file: dict[str, list] = {}
        for spec in rec["images"]:
            if a.region not in spec.get("regions", rec.get("regions", list(DIGIT))):
                continue  # e.g. a texture the JPN copy of this title does not have
            by_file.setdefault(expand(spec["file"]), []).append(dict(spec, _file=expand(spec["file"])))
        src_cache: dict[tuple, bytes] = {}
        for rel, specs in by_file.items():
            dest = a.out / "sys/title" / hi / lo / rel
            srcp = dest if dest.is_file() else find_source(a.src, tid, rel)
            if not srcp:
                summary["missing"].append(f"{tid}/{rel}")
                print(f"MISSING original {tid}/{rel}")
                continue
            raw = srcp.read_bytes()
            writes = []
            parents: dict[tuple, bytes] = {}

            def member(chain, _raw=raw, _parents=parents):
                pre = tuple(chain[:-1])
                if pre not in _parents:
                    _parents[pre] = container.get(_raw, list(pre))
                return container.get(_parents[pre], list(chain[-1:])) if chain else _raw
            for spec in specs:
                if "master" in spec:  # finished Korean picture (tools/masters.py)
                    im = master_picture(spec, tid, a.src, a.masters, a.recipes, src_cache)
                    if im is None:
                        summary["missing"].append(f"{tid}:{spec['master']}")
                        continue
                    rep = []
                    if im.info.get("edited"):
                        summary.setdefault("edited_masters", []).append(spec["master"])
                else:  # drawing recipe (translations/images-src): only used to make the first masters
                    s_raw = raw
                    if spec.get("source_file"):  # picture drawn from another title's texture (e.g. the JPN capture)
                        s_tid = spec.get("source_title", tid)
                        key = (s_tid, spec["source_file"])
                        if key not in src_cache:
                            p = find_source(a.src, s_tid, spec["source_file"])
                            if not p:
                                summary["missing"].append(f"{s_tid}/{spec['source_file']}")
                                print(f"MISSING original {s_tid}/{spec['source_file']} (source of {spec['id']})")
                                src_cache[key] = b""
                            else:
                                src_cache[key] = p.read_bytes()
                        s_raw = src_cache[key]
                        if not s_raw:
                            continue
                    _, im, rep = render(spec, s_raw, a.fonts, a.recipes)
                tgts = []
                for tgt in spec["targets"] if "targets" in spec else [spec["source"]]:
                    tgt = [expand(t) for t in tgt]
                    if any("{L}" in t for t in tgt):
                        tgts += [[t.replace("{L}", lg) for t in tgt] for lg in langs]
                    else:
                        tgts.append(tgt)
                for tgt in tgts:
                    try:
                        t_orig = member(tgt)
                    except KeyError:
                        summary["missing"].append(f"{tid}/{rel}:{'/'.join(tgt)}")
                        print(f"MISSING texture {tid}/{rel} {tgt}")
                        continue
                    t_size = texture.size_of(t_orig)
                    t_im = im
                    if t_size != im.size:  # e.g. one language's capture stored at 1280x720 instead of 854x480
                        t_im = im.resize(t_size, Image.LANCZOS)
                        summary.setdefault("resized", []).append(f"{tid}/{rel}:{'/'.join(tgt)} {im.size}->{t_size}")
                        print(f"{tid} {spec['id']}: {tgt[-1]} is {t_size[0]}x{t_size[1]}, picture scaled from {im.size[0]}x{im.size[1]}")
                    enc = texture.encode_like(t_orig, t_im)
                    if len(enc) != len(t_orig):
                        raise ValueError(f"{spec['id']}: re-encoded length differs")
                    writes.append((tgt, enc))
                    if a.preview:
                        a.preview.mkdir(parents=True, exist_ok=True)
                        leaf = (tgt[-1] if tgt else rel).split("/")[-1].split("^")[0].split(".")[0]
                        name = f"{a.region}_{tid}_{spec['id']}_{leaf}.png"
                        side_by_side(texture.decode_any(t_orig), texture.decode_any(enc),
                                     tuple(spec.get("preview_bg", (255, 255, 255))) + (255,)).save(a.preview / name)
                    summary.setdefault("textures", []).append(f"{tid}/{rel}:{'/'.join(tgt)}")
                for r in rep:
                    r.update({"region": a.region, "title": tid, "id": spec["id"]})
                    summary["report"].append(r)
                    print(f"{tid} {spec['id']}: '{r['text']}' size {r['size']} tracking {r['tracking']} ink {r['ink']} "
                          f"box {r['box']}{'' if r['fits'] else '  OUT OF BOX'}")
            if writes and moves.get("file") == rel:  # parts drawn over the pictures (translations/layouts)
                laid: dict[tuple, bytes] = {}
                for mv in moves["moves"]:
                    for lg in mv["langs"]:
                        tgt = tuple(t.replace("{L}", lg) for t in mv["layout"])
                        laid[tgt] = bflyt.move_pane(laid.get(tgt) or member(tgt), mv["pane"], mv["from"], mv["to"])
                writes += [(list(t), b) for t, b in laid.items()]
                print(f"{tid}: {len(moves['moves'])} pane(s) moved in {len(laid)} layouts")
            if not writes:
                continue
            new_raw = container.put_many(raw, writes)
            inner: dict[tuple, bytes] = {}
            for tgt, enc in writes:  # read back through the re-wrapped archive (each parent unwrapped once)
                pre = tuple(tgt[:-1])
                if pre not in inner:
                    inner[pre] = container.get(new_raw, list(pre))
                if container.get(inner[pre], tgt[-1:]) != enc:
                    raise ValueError(f"{tid}/{rel}: {tgt} did not read back")
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(new_raw)
            summary["written"].append(f"{tid}/{rel}")
            print(f"wrote {dest} ({len(writes)} textures)")
    if a.preview:
        (a.preview / f"images-{a.region}.json").write_text(json.dumps(summary, ensure_ascii=False, indent=1), encoding="utf-8")
    if summary["missing"]:
        print(f"skipped {len(summary['missing'])} file(s) without an original: install those titles (a CDN download tool, not included) and pass --src/--mlc")
    return 1 if summary["missing"] and a.strict else 0


if __name__ == "__main__":
    sys.exit(main())
