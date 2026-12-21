"""Wii U electronic manuals (.bfma): extract the text, re-lay it out in Korean, write it back.

Format (independent analysis of the JPN/USA/EUR files):
  .bfma = SARC { <REG>_<lang>_{textset,text_title,middle,index,texture,jpeg}.arc (zlib SARC), BfmaInfo.* }
  textset  Page_NNN_middle_textset_<Box>.bin  = a sequence of glyph runs, one per line or per colour /
           position change inside a line:
             u16 1, u16 0, u16 n, f32 x, f32 y, f32 font w, f32 font h, f32 char space,
             u8 r, g, b, 0, u32 0, n UTF-16BE chars   (34-byte header)
           Line breaks, justification (per-line char space) and positions are precomputed:
           a glyph advances (advance/em * font w + char space). Coordinates are in the frame of the
           text pane: page position = record + pane translate + all ancestors' translates
           (middle_<n>.bflyt), y grows upwards, the record y is the top of the line.
  text_title Page_NNN_title_text_<Box>.bin = plain UTF-16BE title; Page_NNN_title_tag_<Box>.bin =
           one 33-byte record per run: u8 1, u32 n, f32 x, f32 y, f32 font w, f32 font h, f32 char space,
           u8 r,g,b, u32 ?, u8 ?. Titles with furigana have several runs (base text, reading, base text...).
           The n of all records must add up to the length of the text: the viewer reads past the end and
           stops when they do not.
  middle_link Page_NNN_middle_link.bflyt: `_JumpToPageNN_MM` parts (86.4 x 43.2, centre-based) sit in
           gaps left inside the text lines; moving the words moves these parts by the same delta.

Translation file (translations/manual/<name>.ko.json):
  {"bfma": "<file name>", "strings": {"<Page_NNN>/<Box>": {"<REG_lang>": {"src": ..., "ko": ...}}}}
  src/ko markup: "\\n" paragraph, "\\t" ends a hanging marker (※, ●, 1. ...), [c:rrggbb]..[/c] colour
  span, [link] in-line page link, [b:e040] button glyph (private-use character of the system font).

  python -I tools/manual.py extract <bfma> --out <json> [--lang JPN_ja]
  python -I tools/manual.py build <bfma> --tr <ko.json> --fonts <dir with CafeStd.ttf, CafeKr.ttf> --out <bfma> [--report r.json]
  python -I tools/manual.py selftest <bfma>          # parse -> write of every text file and link layout is identical
  python -I tools/manual.py render <bfma> --lang JPN_ja --page 001 --fonts <dir> --out page.png
  python -I tools/manual.py release --region JPN --translations translations/manual --src <mlc or cdn> ... --fonts <dir> --out <storage_mlc>
"""
from __future__ import annotations

import argparse
import hashlib
import io
import json
import re
import struct
import sys
import zlib
from dataclasses import dataclass, field
from pathlib import Path

try:
    import oead  # SARC listing/writing; the record, layout and paragraph code works without it
except ImportError:  # pragma: no cover
    oead = None

sys.path.insert(0, str(Path(__file__).resolve().parent))
import container  # noqa: E402

HDR = 34
LINK_GAP = 87.88  # measured gap left for a 86.4-wide link part
TAG = re.compile(r"\[c:([0-9a-fA-F]{6}(?:[0-9a-fA-F]{10})?)\]|\[/c\]|\[link\]|\[img\]|\[b:([0-9a-fA-F]{4})\]")


# ---------------------------------------------------------------- records
@dataclass
class Rec:
    x: float
    y: float
    fx: float
    fy: float
    cs: float
    col: str  # rrggbb + 5 more bytes (alpha / flags, kept as found)
    text: str


def read_recs(b: bytes) -> list[Rec]:
    out, p = [], 0
    while p < len(b):
        if b[p:p + 4] != b"\0\1\0\0":
            raise ValueError(f"bad record at {p:#x}")
        n = struct.unpack(">H", b[p + 4:p + 6])[0]
        x, y, fx, fy, cs = struct.unpack(">5f", b[p + 6:p + 26])
        out.append(Rec(x, y, fx, fy, cs, b[p + 26:p + 34].hex(), b[p + 34:p + 34 + 2 * n].decode("utf-16-be")))
        p += HDR + 2 * n
    return out


def write_recs(recs: list[Rec]) -> bytes:
    out = bytearray()
    for r in recs:
        t = r.text.encode("utf-16-be")
        out += b"\0\1\0\0" + struct.pack(">H5f", len(t) // 2, r.x, r.y, r.fx, r.fy, r.cs)
        out += bytes.fromhex(r.col) + t
    return bytes(out)


# ---------------------------------------------------------------- bfma / layouts
def groups(bfma: bytes) -> list[str]:
    names = [f.name for f in oead.Sarc(bfma).get_files()]
    return sorted({m.group(1) for n in names if (m := re.match(r"([A-Z]{3}_[a-z]{2})_textset\.arc$", n))})


def arc(bfma: bytes, name: str) -> dict[str, bytes]:
    d = container.get(bfma, [name])
    if d[:1] == b"\x78":
        d = zlib.decompress(d)
    return {f.name: bytes(f.data) for f in oead.Sarc(d).get_files()}


@dataclass
class Pane:
    kind: str
    name: str
    off: int  # byte offset of the pane section in the layout
    t: tuple
    w: float
    h: float
    abs: tuple = (0.0, 0.0)  # translate + ancestors


def panes(data: bytes) -> list[Pane]:
    hdr = struct.unpack(">H", data[6:8])[0]
    n = struct.unpack(">H", data[0x10:0x12])[0]
    off, out, stack, last = hdr, [], [], None
    for _ in range(n):
        k = data[off:off + 4].decode("latin-1")
        sz = struct.unpack(">I", data[off + 4:off + 8])[0]
        s = data[off:off + sz]
        if k == "pas1":
            stack.append(last)
        elif k == "pae1":
            stack.pop()
        elif k in ("pan1", "pic1", "txt1", "wnd1", "bnd1", "prt1"):
            name = s[12:36].split(b"\0")[0].decode("latin-1")
            tx, ty = struct.unpack(">2f", s[0x2C:0x34])
            w, h = struct.unpack(">2f", s[0x4C:0x54])
            par = stack[-1] if stack else None
            ab = (tx + (par.abs[0] if par else 0), ty + (par.abs[1] if par else 0))
            last = Pane(k, name, off, (tx, ty), w, h, ab)
            out.append(last)
        off += sz
    return out


def set_translate(data: bytearray, p: Pane, tx: float, ty: float) -> None:
    struct.pack_into(">2f", data, p.off + 0x2C, tx, ty)


# ---------------------------------------------------------------- metrics
class Metrics:
    def __init__(self, fonts: Path):
        from fontTools.ttLib import TTFont
        self.f, self.glyf = [], []
        for name in ("CafeStd.ttf", "CafeKr.ttf"):
            t = TTFont(str(fonts / name), lazy=True)
            self.f.append((t.getBestCmap(), t["hmtx"], t["head"].unitsPerEm))
            self.glyf.append(t["glyf"] if "glyf" in t else None)

    @staticmethod
    def _order(c: str) -> tuple:
        o = ord(c)
        return (1, 0) if 0xAC00 <= o <= 0xD7A3 or 0x3131 <= o <= 0x318E or 0x1100 <= o <= 0x11FF else (0, 1)

    def adv(self, c: str) -> float:
        for i in self._order(c):
            cmap, hm, upm = self.f[i]
            g = cmap.get(ord(c))
            if g:
                return hm[g][0] / upm
        return 1.0

    def lead(self, c: str) -> float | None:
        """left side bearing (ink start) of a glyph in em; None for a blank glyph (space). 0 without outlines."""
        if not hasattr(self, "f"):  # a stand-in without fonts (tests)
            return 0.0 if c.strip() else None
        for i in self._order(c):
            cmap, _hm, upm = self.f[i]
            g = cmap.get(ord(c))
            if g:
                gl = self.glyf[i][g] if getattr(self, "glyf", None) and self.glyf[i] is not None else None
                if gl is None:
                    return 0.0 if c.strip() else None
                return gl.xMin / upm if gl.numberOfContours else None
        return 0.0 if c.strip() else None

    def width(self, t: str, fx: float, cs: float) -> float:
        return sum(self.adv(c) * fx + cs for c in t)


# ---------------------------------------------------------------- model of one text box
@dataclass
class Line:
    y: float
    runs: list  # Rec, or ("link", part name, gap width)


@dataclass
class Para:
    lines: list
    marker: list = field(default_factory=list)  # Recs up to and including the empty run
    body_x: float = 0.0
    first_x: float = 0.0
    soft: bool = False  # ends at a designer's short line in mid-sentence (English): joined with the next one


def is_pua(c: str) -> bool:
    return 0xE000 <= ord(c) <= 0xF8FF


def lines_of(recs: list[Rec]) -> list[Line]:
    out: list[Line] = []
    for r in recs:
        if out and out[-1].y == r.y:
            out[-1].runs.append(r)
        else:
            out.append(Line(r.y, [r]))
    return out


def run_end(r: Rec, m: Metrics | None) -> float:
    if m is None:
        return r.x + len(r.text) * (r.fx + r.cs)
    return r.x + m.width(r.text, r.fx, r.cs)


def attach_links(lines: list[Line], links: list[Pane], off: tuple, used: set, lay: str, m: Metrics | None) -> None:
    """in-line page links: ("link", part name, centre x, gap width, layout)"""
    for ln in lines:
        recs = [r for r in ln.runs if isinstance(r, Rec)]
        fy = recs[0].fy
        cy = ln.y - fy / 2
        for p in links:
            if p.name in used:
                continue
            rx, ry = p.t[0] - off[0], p.t[1] - off[1]
            if abs(ry - cy) < 6 and recs[0].x - 200 < rx < run_end(recs[-1], m) + 150:
                pos = next((i for i, r in enumerate(ln.runs) if isinstance(r, Rec) and r.x > rx), len(ln.runs))
                ln.runs.insert(pos, ("link", p.name, rx, LINK_GAP, lay))
                used.add(p.name)


def attach_imgs(lines: list[Line], pics: list, off: tuple, m: Metrics | None, rep: dict) -> None:
    """a gap between two runs of a line that is not a link = an in-line picture (icon):
    ("img", pane name or None, centre x, gap width, layout)"""
    right = max(run_end([r for r in ln.runs if isinstance(r, Rec)][-1], m) for ln in lines)
    for ln in lines:
        i = 0
        while i + 1 < len(ln.runs):
            a, c = ln.runs[i], ln.runs[i + 1]
            if isinstance(a, Rec) and isinstance(c, Rec) and a.text:
                g = c.x - run_end(a, m)
                if g > 0.8 * a.fx:
                    cx, cy = (run_end(a, m) + c.x) / 2, ln.y - a.fy / 2
                    hit = None
                    for lay, p in pics:
                        for px, py in ((p.abs[0], p.abs[1]), (p.abs[0] + p.w / 2, p.abs[1] - p.h / 2)):
                            if abs(px - off[0] - cx) < 8 and abs(py - off[1] - cy) < 10:
                                hit = (lay, p.name)
                    if hit is None:
                        rep["img_unmatched"] = rep.get("img_unmatched", 0) + 1
                    ln.runs.insert(i + 1, ("img", hit[1] if hit else None, cx, g, hit[0] if hit else None))
                    i += 1
            i += 1
        # a picture just before the first run or just after the last run of the line
        recs = [r for r in ln.runs if isinstance(r, Rec)]
        if not recs:
            continue
        cy = ln.y - recs[0].fy / 2
        taken = {r[1] for r in ln.runs if isinstance(r, tuple)}
        # a wide button picture only counts where the sentence plainly runs through it: the line above is full
        k = next(j for j, q in enumerate(lines) if q is ln)
        above = [r for r in lines[k - 1].runs if isinstance(r, Rec)] if k else []
        runs_on = bool(above) and run_end(above[-1], m) > right - above[-1].fx
        for lay, p in pics:
            if p.name in taken:
                continue
            wide = p.w > 4 * recs[0].fx
            if wide and not (runs_on and p.h <= 1.5 * recs[0].fy
                                             and recs[0].x - above[0].x > 0.8 * p.w):
                continue
            for px, py in ((p.abs[0], p.abs[1]), (p.abs[0] + p.w / 2, p.abs[1] - p.h / 2)):
                rx, ry = px - off[0], py - off[1]
                if abs(ry - cy) >= 10:
                    continue
                first, last = recs[0], recs[-1]
                if (-2 if wide else 0) < first.x - (rx + p.w / 2) < (12 if wide else 6) and isinstance(ln.runs[0], Rec):
                    ln.runs.insert(0, ("img", p.name, rx, first.x - (rx - p.w / 2), lay))
                    break
                e = run_end(last, m)  # (a full, justified line ends at the box edge: a picture there is not in the text)
                if 0 < (rx - p.w / 2) - e < 6 and isinstance(ln.runs[-1], Rec) and e < right - last.fx:
                    ln.runs.append(("img", p.name, rx, (rx + p.w / 2) - e, lay))
                    break


def ink_start(x: float, text: str, fx: float, cs: float, m: Metrics | None) -> float | None:
    """x where the ink of the first visible glyph of a run starting at x begins (None: nothing visible)"""
    for c in text:
        lb = m.lead(c) if m is not None and hasattr(m, "lead") else (None if c in " \xa0" else 0.0)
        if lb is not None:
            return x + lb * fx
        x += (m.adv(c) if m is not None else 1.0) * fx + cs
    return None


def hangul_lead(m: Metrics | None) -> float:
    return (m.lead("\uac00") or 0.0) if m is not None and hasattr(m, "lead") else 0.0


def col_start(runs: list, m: Metrics | None) -> float:
    """x for Korean text that takes the place of these runs. Nintendo sets each line's x by its first glyph so that the
    ink lines up (a line that begins with り, I or a full-width 「 starts further left; a hanging 「 by half a cell): the
    Korean starts where a Hangul syllable's ink lands on the original's ink, not at the original x. In-line pictures and
    links before the text keep their left edge."""
    lead = 0.0
    for r in runs:
        if not isinstance(r, Rec):
            lead += r[3]
            continue
        if lead:
            return r.x - lead
        ink = ink_start(r.x, r.text, r.fx, r.cs, m)
        if ink is None:
            continue
        return ink - hangul_lead(m) * r.fx
    first = next((r for r in runs if isinstance(r, Rec)), None)
    return first.x - lead if first else 0.0


def line_start(ln: Line) -> float:
    """x where the line begins, in-line pictures / links before the first run included"""
    x, lead = None, 0.0
    for r in ln.runs:
        if isinstance(r, Rec):
            x = r.x
            break
        lead += r[3]
    return x - lead


BULLETS = "・•"  # list items written as text (no empty run after them): every line that begins with one is a new item


def is_bullet(ln: Line) -> bool:
    c = first_char(ln)
    return bool(c) and c in BULLETS


def first_char(ln: Line) -> str:
    for r in ln.runs:
        if not isinstance(r, Rec):
            return ""
        t = r.text.lstrip(" \xa0\u3000")
        if t:
            return t[0]
    return ""


def after_bullet(ln: Line, m: Metrics | None) -> float:
    """col_start of the text after the bullet a line begins with (where a wrapped item goes on)"""
    for i, r in enumerate(ln.runs):
        if isinstance(r, Rec) and r.text.strip():
            n = len(r.text) - len(r.text.lstrip(" \xa0\u3000")) + 1
            x = r.x + sum((m.adv(c) if m is not None else 1.0) * r.fx + r.cs for c in r.text[:n])
            return col_start([Rec(x, r.y, r.fx, r.fy, r.cs, r.col, r.text[n:])] + ln.runs[i + 1:], m)
    return line_start(ln)


def paragraphs(lines: list[Line], right: float, m: Metrics | None) -> list[Para]:
    paras: list[Para] = []
    for ln in lines:
        recs = [r for r in ln.runs if isinstance(r, Rec)]
        # a head marker (※, ・, ♦ ...) = text then an empty run at the start of the line; an empty run after an
        # in-line link is only a spacer between links
        k0 = next((i for i, r in enumerate(ln.runs[:3]) if isinstance(r, Rec) and r.text == ""), None)
        starts_marker = k0 is not None and all(isinstance(r, Rec) for r in ln.runs[:k0])
        bullet = not starts_marker and is_bullet(ln)
        # an English bullet item broken by the designer before the right edge goes on under its text ("・If ... Output-Cable"
        # / "Settings, sound will ..."): the indented line is not a new paragraph
        if (paras and paras[-1].lines[-1] is None and not starts_marker and not bullet and not paras[-1].marker
                and is_bullet(paras[-1].lines[0])
                and isinstance(ln.runs[0], Rec) and abs(col_start(ln.runs, m) - paras[-1].body_x) < 0.3 * recs[0].fx):
            paras[-1].lines.pop()
        new = not paras or starts_marker or bullet or paras[-1].lines[-1] is None
        if new:
            paras.append(Para([]))
            P = paras[-1]
            if starts_marker:
                k = next(i for i, r in enumerate(ln.runs) if isinstance(r, Rec) and r.text == "")
                P.marker = ln.runs[:k + 1]
                rest = [r for r in ln.runs[k + 1:] if isinstance(r, Rec)]
                P.first_x = P.body_x = col_start(rest, m) if rest else P.marker[-1].x
            else:
                P.first_x = P.body_x = col_start(ln.runs, m)
                if bullet:
                    P.body_x = after_bullet(ln, m)
        P = paras[-1]
        P.lines.append(ln)
        if len(P.lines) == 2 and not P.marker and isinstance(ln.runs[0], Rec):
            P.body_x = col_start(ln.runs, m) if recs[0].text[:1] not in "「『（(｢" else P.body_x
        # a line that does not reach the right edge ends its paragraph
        last = recs[-1]
        trail_link = isinstance(ln.runs[-1], tuple)
        if not trail_link and run_end(last, m) < right - 1.5 * last.fx:
            P.lines.append(None)
    for P in paras:
        if P.lines and P.lines[-1] is None:
            P.lines.pop()
    # a designer's short line inside an English sentence ("... could lead to accidents," / "injuries, ...") is not a
    # paragraph end: the next paragraph has no marker and starts with a lower-case letter -> Korean joins them
    for A, B in zip(paras, paras[1:]):
        if B.marker or not A.lines or not B.lines:
            continue
        a = "".join(r.text for r in A.lines[-1].runs if isinstance(r, Rec)).rstrip()
        b = "".join(r.text for r in B.lines[0].runs if isinstance(r, Rec)).lstrip()
        if a and b and a[-1] not in ".!?:;)" and b[0].isascii() and b[0].islower():
            A.soft = True
    return paras


def color_of(P: Para) -> str:
    cnt: dict = {}
    for ln in P.lines:
        for r in ln.runs:
            if isinstance(r, Rec):
                cnt[r.col] = cnt.get(r.col, 0) + len(r.text)
    for r in P.marker:
        if isinstance(r, Rec):
            cnt.setdefault(r.col, 0)
    return max(cnt, key=cnt.get) if cnt else "3c3c3c0000000000"


def enc(t: str) -> str:
    return "".join(f"[b:{ord(c):04x}]" if is_pua(c) else (" " if c == "\xa0" else c) for c in t)


def src_of(P: Para) -> str:
    base = color_of(P)
    out = ""
    if P.marker:
        out += "".join(r.text for r in P.marker if isinstance(r, Rec)) + "\t"
    prev_end_ascii = False
    for i, ln in enumerate(P.lines):
        for r in ln.runs:
            if isinstance(r, tuple):
                out += f"[{r[0]}]"
                continue
            if any(r is q for q in P.marker):
                continue
            t = enc(r.text)
            if i > 0 and r is ln.runs[0] and prev_end_ascii and t[:1].isascii() and t[:1].isalnum():
                out += " "
            # same RGB = same colour (byte 4 differs on characters that carried ruby)
            out += t if r.col[:6] == base[:6] else f"[c:{r.col[:6] if r.col[6:] == base[6:] else r.col}]{t}[/c]"
        lastrec = [r for r in ln.runs if isinstance(r, Rec)][-1]
        prev_end_ascii = lastrec.text[-1:].isascii() and lastrec.text[-1:].isalnum()
    return out


@dataclass
class Box:
    page: str
    name: str
    recs: list
    lines: list
    paras: list
    right: float
    off: tuple
    pitch: float
    pw: float = 0.0  # text pane width
    pics: list = field(default_factory=list)  # pictures the text flows around: (x0, top, x1, bottom, pane name), box units


COL_GAP = 8.0  # between a widened one-line box and the text right of it
PIC_GAP = 16.0  # room kept between Korean text and a picture beside it (the sources keep about 20)


def beside(lines: list[Line], pics: list, off: tuple, m: Metrics | None) -> list[tuple]:
    """pictures inside the area of a box that the source text does not touch (it was broken around them by hand)"""
    ext = []
    for ln in lines:
        recs = [r for r in ln.runs if isinstance(r, Rec)]
        ext.append((recs[0].x, run_end(recs[-1], m), ln.y, ln.y - recs[0].fy))
    left, right = min(e[0] for e in ext), max(e[1] for e in ext)
    out = []
    for _, p in pics:
        x0, top = p.abs[0] - off[0], p.abs[1] - off[1]  # pictures: origin top left, y upwards
        x1, bottom = x0 + p.w, top - p.h
        if x1 <= left or x0 >= off_right(right, ext) or top <= ext[-1][3] or bottom >= ext[0][2]:
            continue
        if any(min(e[1], x1) - max(e[0], x0) > 1 and min(e[2], top) - max(e[3], bottom) > 1 for e in ext):
            continue  # text on the picture (a button, a background)
        out.append((x0, top, x1, bottom, p.name))
    return out


def off_right(right: float, ext: list) -> float:
    """a picture starting right of all the text still limits a one-line box that is going to be widened"""
    return right if len(ext) > 1 else float("inf")


def body_beside_picture(box: "Box", m: Metrics | None, rep: dict) -> None:
    """The second line of a paragraph gives its body column, unless only it was pushed right by a picture beside it (the
    Health and Safety icon at the start of an English line): then the third line does, and Flow keeps the Korean line
    that comes beside the picture clear of it."""
    for P in box.paras:
        if len(P.lines) < 3 or P.marker or not all(isinstance(ln.runs[0], Rec) for ln in P.lines[1:3]):
            continue
        l2, l3 = P.lines[1], P.lines[2]
        x2, x3 = col_start(l2.runs, m), col_start(l3.runs, m)
        fx = [r for r in l2.runs if isinstance(r, Rec)][0].fx
        if abs(P.body_x - x2) > 0.01 or x2 - x3 < fx or P.first_x - x3 > 1.5 * fx:
            continue  # (a first line pushed right as well: the text flows around a big picture, keep its columns)
        fy = [r for r in l2.runs if isinstance(r, Rec)][0].fy
        if any(x3 - 1 <= a and b <= l2.runs[0].x + 1 and top > l2.y - fy and bottom < l2.y for a, top, b, bottom, _ in box.pics):
            P.body_x = x3
            rep["body_beside_picture"] = rep.get("body_beside_picture", 0) + 1


class Flow:
    """room of each line of a paragraph beside the pictures of its box: line(j) -> (y, x start, right edge)"""

    def __init__(self, box: "Box", y: float, body_x: float, right: float, fy: float, pics: list):
        self.box, self.body_x, self.right, self.fy, self.pics = box, body_x, right, fy, pics
        self.at = [self._fit(y)]

    def line(self, j: int) -> tuple:
        while len(self.at) <= j:
            self.at.append(self._fit(self.at[-1][0] - self.box.pitch))
        return self.at[j]

    def _fit(self, y: float) -> tuple:
        for _ in range(8):
            x0, x1, down = self.body_x, self.right, None
            for a, top, b, bottom, _n in self.pics:
                if y - self.fy >= top - 1 or y <= bottom + 1 or a >= x1 or b <= x0:
                    continue
                if a - self.body_x >= 0.35 * (self.right - self.body_x):
                    x1 = min(x1, a - PIC_GAP)
                elif self.right - b >= 0.35 * (self.right - self.body_x):
                    x0 = max(x0, b + PIC_GAP / 2)
                else:  # the picture fills the column: go on below it, where the source did
                    under = [ln.y for ln in self.box.lines if ln.y <= bottom + 1]
                    down = min(max(under, default=bottom - 4), down if down is not None else y)
            if down is None:
                break
            y = min(down, y - 1)
        return y, x0, x1


def main_fx(recs: list[Rec]) -> float:
    """body glyph width: the largest size that carries >= 30% of the characters (a short label can have more
    ruby characters than body characters: 保護者による使用制限 / ほごしゃしようせいげん)"""
    cnt: dict = {}
    for r in recs:
        cnt[r.fx] = cnt.get(r.fx, 0) + len(r.text)
    tot = sum(cnt.values()) or 1
    most = max(cnt, key=cnt.get)
    big = [f for f, c in cnt.items() if c >= 0.3 * tot and most <= 0.55 * f]  # ruby is half the body size
    return max(big) if big else most


def load(bfma: bytes, lang: str, m: Metrics | None = None, rep: dict | None = None) -> tuple[dict, dict, dict]:
    """-> boxes {"Page_NNN/Box": Box}, titles {"Page_NNN/Box": (text, tag bytes)},
    layouts {"blyt/Page_NNN_middle_<x>.bflyt": bytes} (link and numbered middle layouts)"""
    rep = {} if rep is None else rep
    ts = arc(bfma, f"{lang}_textset.arc")
    mid = arc(bfma, f"{lang}_middle.arc")
    tt = arc(bfma, f"{lang}_text_title.arc") if f"{lang}_text_title.arc" in {f.name for f in oead.Sarc(bfma).get_files()} else {}
    pane_by: dict = {}
    links: dict = {}
    pics: dict = {}
    lays: dict = {}
    for n, d in mid.items():
        mm = re.match(r"blyt/Page_(\d+)_middle_(\w+)\.bflyt$", n)
        if not mm:
            continue
        pg, part = mm.groups()
        if part == "link":
            links[pg] = (n, d)
            lays[n] = d
        elif part not in ("bg", "info"):
            lays[n] = d
            for p in panes(d):
                if p.kind == "txt1":
                    pane_by[(pg, p.name)] = p
                elif p.kind == "pic1":
                    pics.setdefault(pg, []).append((n, p))
    boxes: dict = {}
    used: dict = {}
    for n in sorted(ts):
        mm = re.match(r"Page_(\d+)_middle_textset_(.+)\.bin$", n)
        if not mm:
            continue
        pg, bn = mm.groups()
        recs = read_recs(ts[n])
        if not recs:
            continue
        p = pane_by.get((pg, bn))
        off = (p.abs[0], p.abs[1]) if p else (0.0, 0.0)
        fx0 = main_fx(recs)
        body = [r for r in recs if r.fx >= 0.7 * fx0]  # smaller runs are ruby (furigana): dropped in Korean
        if len(body) < len(recs):
            rep["ruby_runs"] = rep.get("ruby_runs", 0) + len(recs) - len(body)
        lines = lines_of(body)
        if p and pg in links:
            lp = [q for q in panes(links[pg][1]) if q.kind == "prt1"]
            attach_links(lines, lp, off, used.setdefault(pg, set()), links[pg][0], m)
        if p:
            attach_imgs(lines, pics.get(pg, []), off, m, rep)
        ends = [run_end([r for r in ln.runs if isinstance(r, Rec)][-1], m) for ln in lines]
        # links / pictures after the last text of a line belong to the line width too
        tails = [ln.runs[-1][2] + ln.runs[-1][3] / 2 for ln in lines if isinstance(ln.runs[-1], tuple)]
        right = max(ends)
        ys = [ln.y for ln in lines]
        pitch = min((a - b for a, b in zip(ys, ys[1:]) if a - b > 1), default=body[0].fy * 1.4375)
        boxes[f"Page_{pg}/{bn}"] = Box(pg, bn, recs, lines, paragraphs(lines, right, m), max([right] + tails), off,
                                       pitch, p.w if p else 0.0, beside(lines, pics.get(pg, []), off, m) if p else [])
        body_beside_picture(boxes[f"Page_{pg}/{bn}"], m, rep)
    # a box whose paragraphs are all one line (headings, list items) may use the width of the column it sits in:
    # the narrowest right edge of the wrapped boxes on the page that span its left edge
    wrapped = [b for b in boxes.values() if any(len(P.lines) > 1 for P in b.paras)]
    for b in boxes.values():
        if b in wrapped:
            continue
        left = b.off[0] + min(line_start(ln) for ln in b.lines)
        cands = [w.off[0] + w.right for w in wrapped if w.page == b.page
                 and w.off[0] + min(line_start(ln) for ln in w.lines) - 4 <= left < w.off[0] + w.right]
        if cands and min(cands) - b.off[0] > b.right:
            b.right = min(cands) - b.off[0]
        elif not cands and b.pw:
            # no column to follow: stay inside the text pane, measured from the middle of the source text (the
            # pane's own left edge is not known in text coordinates; source text ends >= 26 inside the pane width)
            mid = (left - b.off[0] + b.right) / 2
            b.right = max(b.right, mid + b.pw / 2 - 26)
    # ... but not into the next column: text boxes right of it on the same height
    span = {id(b): (b.off[0] + min(line_start(ln) for ln in b.lines), -(b.off[1] + b.lines[0].y),
                    -(b.off[1] + b.lines[-1].y) + main_fx(b.recs)) for b in boxes.values()}
    for b in boxes.values():
        if b in wrapped:
            continue
        end = b.off[0] + max(run_end([r for r in ln.runs if isinstance(r, Rec)][-1], m) for ln in b.lines)
        _, top, bottom = span[id(b)]
        near = [span[id(w)][0] for w in boxes.values() if w.page == b.page and w is not b
                and span[id(w)][0] > end and span[id(w)][1] < bottom and span[id(w)][2] > top]
        if near:
            b.right = max(min(b.right, min(near) - COL_GAP - b.off[0]), end - b.off[0])
    titles: dict = {}
    for n in sorted(tt):
        mm = re.match(r"Page_(\d+)_title_text_(.+)\.bin$", n)
        if mm:
            tag = tt.get(n.replace("_title_text_", "_title_tag_"))
            titles[f"Page_{mm.group(1)}/title_{mm.group(2)}"] = (tt[n].decode("utf-16-be"), tag)
    return boxes, titles, lays


# ---------------------------------------------------------------- Korean layout
def atoms(text: str, base: str) -> list[tuple]:
    """markup -> [(kind, value, colour)] kind = 'c' char, 'link' """
    out, col, p = [], base, 0
    for mt in TAG.finditer(text):
        out += [("c", c, col) for c in text[p:mt.start()]]
        s = mt.group(0)
        if s.startswith("[c:"):
            col = mt.group(1).lower()
            col = col if len(col) == 16 else col + base[6:]
        elif s == "[/c]":
            col = base
        elif s in ("[link]", "[img]"):
            out.append((s[1:-1], None, col))
        else:
            out.append(("c", chr(int(mt.group(2), 16)), col))
        p = mt.end()
    out += [("c", c, col) for c in text[p:]]
    return out


NO_START = set("、。，．,.)）」』】!?！？:;・ー〜~%")


def words(at: list[tuple]) -> list[list[tuple]]:
    """break opportunities: after a space, around links; Wii U stays together (nbsp)"""
    out: list = [[]]
    for i, a in enumerate(at):
        out[-1].append(a)
        nxt = at[i + 1] if i + 1 < len(at) else None
        if a[0] != "c" or (nxt and nxt[0] != "c"):
            out.append([])
        elif a[1] == " " and nxt and nxt[1] not in NO_START:
            out.append([])
    return [w for w in out if w]


def layout_para(at: list[tuple], x0: float, body_x: float, right: float, fx: float, cs: float,
                m: Metrics, obj_w, flow: Flow | None = None) -> list[list[tuple]]:
    """-> lines of placed atoms (x, kind, value, colour, width); obj_w: widths of [link] in order, or
    {"link": [...], "img": [...]}; flow: start and right edge of each line beside pictures"""
    if isinstance(obj_w, list):
        obj_w = {"link": obj_w}
    it = {k: iter(v) for k, v in obj_w.items()}

    def wa(a):
        if a[0] != "c":
            return next(it.get(a[0], iter(())), LINK_GAP if a[0] == "link" else 30.0)
        return m.adv(a[1]) * fx + cs

    hl = hangul_lead(m)

    def ink_fix(a):  # x0 / body_x are where a Hangul syllable starts: other first glyphs move so that their ink is there
        lb = m.lead(a[1]) if a[0] == "c" and hasattr(m, "lead") else None
        return (hl - lb) * fx if lb is not None else 0.0

    full = right

    def start(j, x):  # -> x start, right edge of line j
        if flow is None:
            return x, full
        _, a, b = flow.line(j)
        return (a if a > body_x else x), b

    lines: list = [[]]
    x, right = start(0, x0)
    for w in words(at):
        ws = [(a, wa(a)) for a in w]
        total = sum(v for _, v in ws)
        trail = ws[-1][1] if ws[-1][0][1] == " " else 0
        if lines[-1] and x + total - trail > right + 0.5:
            nx, nr = start(len(lines), body_x)
            if total - trail <= nr - nx:
                lines.append([])
                x, right = nx, nr
        for a, v in ws:
            if lines[-1] and x + v > right + 0.5 and not (a[0] == "c" and (a[1] in NO_START or a[1] == " ")):
                lines.append([])
                x, right = start(len(lines) - 1, body_x)
            if not lines[-1] and a[1] == " " and len(lines) > 1:
                continue
            if not lines[-1]:
                x += ink_fix(a)
            lines[-1].append((x, a[0], a[1], a[2], v))
            x += v
    return [ln for ln in lines if ln]


def emit(placed: list, y: float, fx: float, fy: float, cs: float) -> tuple[list[Rec], list]:
    recs: list[Rec] = []
    links = []
    for x, kind, val, col, v in placed:
        if kind != "c":
            links.append((kind, x + v / 2, y - fy / 2))
            recs.append(None)
            continue
        ch = "\xa0" if val == " " and False else val
        if recs and recs[-1] is not None and recs[-1].col == col:
            recs[-1].text += ch
        else:
            recs.append(Rec(x, y, fx, fy, cs, col, ch))
    out = [r for r in recs if r is not None]
    for r in out:  # no trailing spaces at line end
        pass
    if out:
        out[-1].text = out[-1].text.rstrip(" ")
    return [r for r in out if r.text], links


def build_box(box: Box, ko: str, m: Metrics, rep: dict) -> tuple[list[Rec], list]:
    paras_ko = ko.split("\n")
    P0 = box.paras
    if len(paras_ko) != len(P0):
        rep.setdefault("para_count", []).append(f"Page_{box.page}/{box.name} {len(P0)}->{len(paras_ko)}")
    else:  # join the Korean of paragraphs the source only split at a designer's short line
        i = 0
        while i + 1 < len(paras_ko):
            if P0[i].soft and "\t" not in paras_ko[i + 1]:
                paras_ko[i] = paras_ko[i].rstrip() + " " + paras_ko.pop(i + 1).lstrip()
                P0 = P0[:i] + [Para(P0[i].lines + P0[i + 1].lines, P0[i].marker, P0[i].body_x, P0[i].first_x,
                                    P0[i + 1].soft)] + P0[i + 2:]
                rep["soft_joined"] = rep.get("soft_joined", 0) + 1
            else:
                i += 1
    orig_lines = sum(len(P.lines) for P in P0)
    # in-line pictures that the Korean has no [img] for stay where they are: flow around them as well
    inline = {r[1] for ln in box.lines for r in ln.runs if isinstance(r, tuple) and r[0] == "img"}
    pics = [p for p in box.pics if p[4] not in inline or ko.count("[img]") < len(inline)]
    if pics:
        rep["beside_pictures"] = rep.get("beside_pictures", 0) + 1
    box_cs = min((r.cs for ln in box.lines for r in ln.runs if isinstance(r, Rec)), key=abs)
    # uniform shrink first; then narrower glyphs (horizontal scale) at the smallest size
    for shrink, narrow in ((1.0, 1.0), (0.95, 1.0), (0.9, 1.0), (0.85, 1.0), (0.85, 0.9), (0.85, 0.8)):
        out, links, y, nlines = [], [], None, 0
        for i, text in enumerate(paras_ko):
            P = P0[min(i, len(P0) - 1)]
            first = [r for r in P.lines[0].runs if isinstance(r, Rec) and not any(r is q for q in P.marker)] or P.marker
            fx, fy = first[0].fx * shrink * narrow, first[0].fy * shrink
            cs = min((r.cs for ln in P.lines for r in ln.runs if isinstance(r, Rec)), key=abs)
            if len(P.lines) == 1 and cs > 0:  # one source line spread out (ruby, a designer's short line): no wider than
                cs = max(min(cs, box_cs), 0.0)  # the box's tightest line
            if shrink < 1:
                cs = min(cs, 0.0)
            base = color_of(P)
            link_w: dict = {}
            for ln in P.lines:
                for r in ln.runs:
                    if isinstance(r, tuple):
                        link_w.setdefault(r[0], []).append(r[3])
            if i == 0 or i >= len(P0):
                y = P.lines[0].y if i < len(P0) else y - box.pitch
            else:
                prev = P0[i - 1]
                gap = prev.lines[-1].y - P.lines[0].y - box.pitch
                y = y - box.pitch - max(gap, 0)
            mk = ""
            if "\t" in text:
                mk, text = text.split("\t", 1)
            if P.marker:
                orig_mk = "".join(r.text for r in P.marker if isinstance(r, Rec))
                for r in P.marker:
                    if isinstance(r, Rec):
                        t = r.text if mk == orig_mk else (mk if r is P.marker[0] else r.text)
                        out.append(Rec(r.x, y, r.fx, r.fy, r.cs, r.col, t))
            elif mk:
                text = mk + " " + text
            at = atoms(text.replace("Wii U", "Wii\xa0U"), base)
            flow = Flow(box, y, P.body_x, box.right, fy, pics) if pics else None
            placed = layout_para(at, P.first_x, P.body_x, box.right, fx, cs, m, link_w, flow)
            if flow:
                y = flow.line(0)[0]
            for j, pl in enumerate(placed):
                if j:
                    y = flow.line(j)[0] if flow else y - box.pitch
                recs, lk = emit(pl, y, fx, fy, cs)
                out += recs
                links += lk
                nlines += 1
        low = bool(pics) and y < box.lines[-1].y - 0.6 * box.pitch  # pushed below the end of the source text
        if nlines <= orig_lines and not low:
            break
    if shrink < 1:
        rep.setdefault("shrunk", []).append(f"Page_{box.page}/{box.name} x{shrink}" + (f" w{narrow}" if narrow < 1 else ""))
    if narrow < 1 and nlines <= orig_lines:
        rep.setdefault("narrowed", []).append(f"Page_{box.page}/{box.name} x{shrink} w{narrow}")
    if low:
        rep.setdefault("below", []).append(f"Page_{box.page}/{box.name} {box.lines[-1].y - y:.0f}")
    if nlines > orig_lines:
        rep.setdefault("overflow", []).append(f"Page_{box.page}/{box.name} {orig_lines}->{nlines} lines")
    return out, links


def orig_link_pos(box: Box) -> list:
    """[(kind, pane name, centre x, centre y, layout)] of the in-line links and pictures"""
    out = []
    for ln in box.lines:
        fy = [r for r in ln.runs if isinstance(r, Rec)][0].fy
        for r in ln.runs:
            if isinstance(r, tuple):
                out.append((r[0], r[1], r[2], ln.y - fy / 2, r[4]))
    return out


# ---------------------------------------------------------------- commands
def extract(bfma: bytes, lang: str | None, m: Metrics | None) -> dict:
    out: dict = {}
    for g in ([lang] if lang else groups(bfma)):
        boxes, titles, _ = load(bfma, g, m)
        for k, (t, _) in titles.items():
            out.setdefault(k, {})[g] = {"src": enc(t), "ko": ""}
        for k, b in boxes.items():
            out.setdefault(k, {})[g] = {"src": "\n".join(src_of(P) for P in b.paras), "ko": ""}
    return out


TITLE_REC = 33


def title_runs(text: str, tag: bytes) -> list[tuple[str, tuple]]:
    """[(run text, (x, y, font w, font h, char space))]; the counts have to cover the text exactly"""
    out, i = [], 0
    if len(tag) % TITLE_REC:
        raise ValueError(f"title tag of {len(tag)} bytes")
    for o in range(0, len(tag), TITLE_REC):
        n = struct.unpack_from(">I", tag, o + 1)[0]
        out.append((text[i:i + n], struct.unpack_from(">5f", tag, o + 5)))
        i += n
    if i != len(text):
        raise ValueError(f"title records cover {i} of {len(text)} characters")
    return out


def title_width(runs: list, m: Metrics) -> float:
    """width of the title without its furigana (the runs that stand higher than the first one)"""
    x0, y0 = runs[0][1][:2]
    return max(p[0] + m.width(t, p[2], p[4]) - x0 for t, p in runs if p[1] <= y0)


def build_title(ko: str, tag: bytes, width: float, m: Metrics, orig: str = "") -> tuple[bytes, float]:
    """one run for the whole Korean title, in the place and font of the first original run; smaller (down to
    0.75) when it is wider than `width`. -> (tag bytes, scale)
    Nintendo places each title by its first glyph's ink (x -24 for a 40 px title that begins with the full-width 「, whose
    ink starts 0.617 em into the cell; -4 for ご): the Korean title moves so that its first ink is where the original's
    was (a half-width ｢ or a Hangul syllable at the original x would stick out, in the title and in the contents list)."""
    tg = bytearray(tag[:TITLE_REC])
    struct.pack_into(">I", tg, 1, len(ko))
    fw, fh, cs = struct.unpack_from(">3f", tg, 13)
    w, s = m.width(ko, fw, cs), 1.0
    if w > width and w > 0:
        s = max(width / w, 0.75)
        struct.pack_into(">ff", tg, 13, fw * s, fh * s)
    x = struct.unpack_from(">f", tg, 5)[0]
    o_ink, k_ink = ink_start(x, orig, fw, cs, m), ink_start(x, ko, fw * s, cs, m)
    if orig and o_ink is not None and k_ink is not None:
        struct.pack_into(">f", tg, 5, x + o_ink - k_ink)
    return bytes(tg), s


def build(bfma: bytes, tr: dict, m: Metrics, rep: dict, clone: dict | None = None) -> bytes:
    """clone {"USA_en": "*" | [groups]}: after translating USA_en, its arcs replace the other USA groups"""
    items = []
    for g in groups(bfma):
        todo = {k: v[g]["ko"] for k, v in tr.items() if g in v and v[g].get("ko")}
        if not todo:
            continue
        boxes, titles, lays = load(bfma, g, m, rep)
        link_new: dict = {}
        title_kind = lambda k, tag: (k.split("/")[1], tag[9:21])  # the same box name, height and font size
        widest: dict = {}                                        # the longest original title of each kind fits its place
        for k, (text, tag) in titles.items():
            if tag:
                widest[title_kind(k, tag)] = max(widest.get(title_kind(k, tag), 0), title_width(title_runs(text, tag), m))
        for k, ko in todo.items():
            pg, bn = k.split("/", 1)
            if k in titles:
                text, tag = titles[k]
                ko_t = ko.replace("\n", " ")
                items.append(([f"{g}_text_title.arc", f"{pg}_title_text_{bn[6:]}.bin"], ko_t.encode("utf-16-be")))
                if tag:
                    tg, sc = build_title(ko_t, tag, max(title_width(title_runs(text, tag), m) * 1.15, widest[title_kind(k, tag)]), m, text)
                    if sc < 1:
                        rep.setdefault("title_shrunk", []).append(f"{k} x{sc:.2f}")
                    title_runs(ko_t, tg)
                    items.append(([f"{g}_text_title.arc", f"{pg}_title_tag_{bn[6:]}.bin"], tg))
                continue
            box = boxes.get(k)
            if box is None:
                rep.setdefault("unknown", []).append(k)
                continue
            recs, lk = build_box(box, ko, m, rep)
            items.append(([f"{g}_textset.arc", f"{pg}_middle_textset_{bn}.bin"], write_recs(recs)))
            old = orig_link_pos(box)
            for kind in ("link", "img"):
                o = [x for x in old if x[0] == kind]
                n = [x for x in lk if x[0] == kind]
                if len(o) != len(n):
                    rep.setdefault("object_count", []).append(f"{k} {kind} {len(o)}->{len(n)}")
                for (_, name, ox, oy, lay), (_, nx, ny) in zip(o, n):
                    if name and lay:
                        link_new.setdefault(lay, {})[name] = (nx - ox, ny - oy)
        for lay, moves in link_new.items():
            d = bytearray(lays[lay])
            for p in panes(lays[lay]):
                if p.name in moves:
                    dx, dy = moves[p.name]
                    set_translate(d, p, p.t[0] + dx, p.t[1] + dy)
            items.append(([f"{g}_middle.arc", lay], bytes(d)))
        rep.setdefault("groups", {})[g] = len(todo)
    out = container.put_many(bfma, items) if items else bfma
    for g, spec in (clone or {}).items():
        if g in rep.get("groups", {}):
            out = clone_group(out, g, [t for t in groups(out) if t != g and t not in rep["groups"]
                                       and t.split("_")[0] == g.split("_")[0] and (spec == "*" or t in spec)], rep)
    return out


def clone_group(bfma: bytes, g: str, targets: list[str], rep: dict) -> bytes:
    """Copy the (translated) arcs of language group g over the arcs of the target groups of the same manual:
    every group keeps its own <REG>_<lang>_*.arc names, BfmaInfo.xml is untouched, and the copied arcs only
    reference files inside themselves (text files are found by pane name), so each language shows the same
    pages. Arcs a target lacks are added; arcs only the target has stay (nothing in the copy refers to them)."""
    if not targets:
        return bfma
    top = {f.name: bytes(f.data) for f in oead.Sarc(bfma).get_files()}
    kinds = sorted(n[len(g) + 1:] for n in top if n.startswith(g + "_") and n.endswith(".arc"))
    repl, add = [], {}
    for t in targets:
        for k in kinds:
            (repl.append(([f"{t}_{k}"], top[f"{g}_{k}"])) if f"{t}_{k}" in top else add.__setitem__(f"{t}_{k}", top[f"{g}_{k}"]))
    out = container.put_many(bfma, repl)
    if add:
        w = oead.SarcWriter.from_sarc(oead.Sarc(out))
        for n, d in add.items():
            w.files[n] = d
        out = bytes(w.write()[1])
        rep.setdefault("clone_added", []).extend(sorted(add))
    rep.setdefault("cloned", {})[g] = targets
    return out


# ---------------------------------------------------------------- pictures (screen captures in *_jpeg.arc)
def jpegs(bfma: bytes) -> list[tuple[str, str, bytes]]:
    """(arc name, file name, JPEG bytes) of every picture in the manual's <group>_jpeg.arc members"""
    out = []
    for f in oead.Sarc(bfma).get_files():
        if f.name.endswith("_jpeg.arc"):
            d = bytes(f.data)
            if d[:1] == b"\x78":
                d = zlib.decompress(d)
            out += [(f.name, j.name, bytes(j.data)) for j in oead.Sarc(d).get_files()]
    return out


def rgb_sha(im) -> str:
    return hashlib.sha1(im.convert("RGB").tobytes()).hexdigest()


def encode_like(orig: bytes, im) -> bytes:
    """encode im as JPEG with the original's quantisation tables, chroma subsampling and mode"""
    from PIL import Image, JpegImagePlugin
    o = Image.open(io.BytesIO(orig))
    kw: dict = {"qtables": o.quantization}
    ss = JpegImagePlugin.get_sampling(o)
    if ss >= 0:
        kw["subsampling"] = ss
    if o.info.get("progressive") or o.info.get("progression"):
        kw["progressive"] = True
    buf = io.BytesIO()
    im.convert("L" if o.mode == "L" else "RGB").save(buf, "JPEG", **kw)
    return buf.getvalue()


def master_jpeg(spec: dict, orig: bytes, masters: Path | None, recipes: Path):
    """the Korean picture for one original JPEG: the master PNG (--masters) or original XOR the recipe's diff"""
    from PIL import Image
    if masters and (masters / spec["master"]).is_file():
        im = Image.open(masters / spec["master"]).convert("RGB")
        if rgb_sha(im) != spec["master_sha1"]:
            print(f"note: master {spec['master']} differs from the recipe (edited; run tools/masters.py diff)")
        return im
    d = spec["diffs"].get(hashlib.sha1(orig).hexdigest())
    if not d:
        return None
    o = Image.open(io.BytesIO(orig)).convert("RGB")
    raw = zlib.decompress((recipes / d).read_bytes())
    out = (int.from_bytes(o.tobytes(), "big") ^ int.from_bytes(raw, "big")).to_bytes(len(raw), "big")
    if hashlib.sha1(out).hexdigest() != spec["master_sha1"]:
        raise ValueError(f"{spec['master']}: restored picture differs from the master's sha1")
    return Image.frombytes("RGB", o.size, out)


def apply_jpegs(bfma: bytes, man: str, specs: list[dict], masters: Path | None, recipes: Path, rep: dict) -> bytes:
    """replace every picture of this manual named in specs (all language groups and Common; the size must
    match the master) with the Korean master, re-encoded like the original"""
    by_name = {s["file"]: s for s in specs if s["manual"] == man}
    items = []
    for arcname, fn, data in jpegs(bfma) if by_name else []:
        s = by_name.get(fn)
        if not s:
            continue
        im = master_jpeg(s, data, masters, recipes)
        if im is None:
            rep.setdefault("jpeg_no_diff", []).append(f"{arcname}/{fn}")
            continue
        from PIL import Image
        if Image.open(io.BytesIO(data)).size != im.size:
            rep.setdefault("jpeg_size", []).append(f"{arcname}/{fn}")
            continue
        items.append(([arcname, fn], encode_like(data, im)))
        rep.setdefault("jpeg", []).append(f"{arcname}/{fn}")
    return container.put_many(bfma, items) if items else bfma


def selftest(bfma: bytes) -> bool:
    ok = True
    for g in groups(bfma):
        ts = arc(bfma, f"{g}_textset.arc")
        for n, d in ts.items():
            if write_recs(read_recs(d)) != d:
                print("textset differs:", g, n)
                ok = False
        rep: dict = {}
        boxes, titles, lays = load(bfma, g, None, rep)
        for n, d in lays.items():
            b = bytearray(d)
            for p in panes(d):
                set_translate(b, p, *p.t)
            if bytes(b) != d:
                print("layout differs:", g, n)
                ok = False
        objs = [o for b in boxes.values() for o in orig_link_pos(b)]
        nl = sum(1 for o in objs if o[0] == "link")
        ni = sum(1 for o in objs if o[0] == "img")
        nim = sum(1 for o in objs if o[0] == "img" and o[1])
        tot = sum(1 for n, d in lays.items() if n.endswith("_link.bflyt") for p in panes(d) if p.kind == "prt1")
        print(f"{g}: {len(ts)} text files, {len(boxes)} boxes, {len(titles)} titles, links in text {nl}/{tot}, "
              f"in-line pictures {ni} (pane found {nim}), ruby runs {rep.get('ruby_runs', 0)}")
    same = container.put_many(bfma, [([f"{g}_textset.arc", n], d) for g in groups(bfma)
                                     for n, d in list(arc(bfma, f"{g}_textset.arc").items())[:3]])
    print("rewrite unchanged members -> identical file:", same == bfma)
    return ok and same == bfma


def render(bfma: bytes, lang: str, page: str, fonts: Path, out: Path, scale: float = 0.5) -> None:
    from PIL import Image, ImageDraw, ImageFont
    m = Metrics(fonts)
    boxes, titles, links = load(bfma, lang, m)
    mid = arc(bfma, f"{lang}_middle.arc")
    lay = mid.get(f"blyt/Page_{page}_middle_bg.bflyt") or next(iter(mid.values()))
    W, H = struct.unpack(">2f", lay[0x14:0x1C]) if lay[:4] == b"FLYT" else (688.0, 2000.0)
    W, H = 688, int(max(-min((b.off[1] + b.lines[-1].y - 60) for k, b in boxes.items() if b.page == page), 400))
    img = Image.new("RGB", (int(W * scale), int(H * scale)), "white")
    dr = ImageDraw.Draw(img)
    fcache: dict = {}

    def font(i, px):
        key = (i, round(px))
        if key not in fcache:
            fcache[key] = ImageFont.truetype(str(fonts / ("CafeKr.ttf" if i else "CafeStd.ttf")), max(round(px), 4))
        return fcache[key]
    for k, b in boxes.items():
        if b.page != page:
            continue
        for r in b.recs:
            x = (b.off[0] + r.x) * scale
            col = "#" + r.col[:6]
            if col.lower() in ("#ffffff", "#ffff7d", "#ffff00"):
                dr.rectangle([x, (-(b.off[1] + r.y)) * scale, x + m.width(r.text, r.fx, r.cs) * scale,
                              (-(b.off[1] + r.y) + r.fy) * scale], fill="#555555")
            for c in r.text:
                kr = 0xAC00 <= ord(c) <= 0xD7A3
                dr.text((x, (-(b.off[1] + r.y)) * scale), c, font=font(kr, r.fx * scale * (1.0 if kr else 1.0)), fill=col)
                x += (m.adv(c) * r.fx + r.cs) * scale
    lk = links.get(f"blyt/Page_{page}_middle_link.bflyt")
    if lk:
        for p in panes(lk):
            if p.kind == "prt1":
                cx, cy = p.t[0] * scale, -p.t[1] * scale
                dr.rectangle([cx - p.w / 2 * scale, cy - p.h / 2 * scale, cx + p.w / 2 * scale, cy + p.h / 2 * scale],
                             outline="#0096c8", width=2)
    img.save(out)


# translation name -> (title id with {d} = region digit, path inside the title)
MANUALS = {
    "wup": ("0005001b1005900{d}", "meta/WUP-N-HAS{code}.bfma"),
    "safe": ("000500101004e{d}00", "content/saferes/barista-safe.bfma"),
    "miistudio": ("000500101004a{d}00", "meta/Manual.bfma"),
    "chat": ("000500101005a{d}00", "meta/Manual.bfma"),
    "browser": ("0005003010012{d}0a", "meta/Manual.bfma"),
    "error": ("0005003010017{d}0a", "content/devmanual/Error.bfma"),
}
WUP_CODE = {"JPN": "J-JPN", "USA": "E-USZ", "EUR": "P-EUR"}
DIGIT = {"JPN": "0", "USA": "1", "EUR": "2"}


def find_src(roots: list[Path], tid: str, rel: str) -> Path | None:
    hi, lo = tid[:8], tid[8:]
    for r in roots:
        for c in (r / "sys/title" / hi / lo / rel, r / hi / lo / rel, r / tid.upper() / "files" / rel, r / tid / "files" / rel):
            if c.exists() and c.stat().st_size:
                return c
    return None


def release(region: str, trdir: Path, roots: list[Path], fonts: Path, out: Path, report: Path | None,
            images: Path | None = None, masters: Path | None = None) -> int:
    """images: translations/images (manual-jpeg.json + diffs, made by tools/masters.py diff)"""
    m = Metrics(fonts)
    allrep: dict = {}
    jspec = images / "manual-jpeg.json" if images else None
    specs = json.loads(jspec.read_text(encoding="utf-8"))["images"] if jspec and jspec.is_file() else []
    for f in sorted(trdir.glob("*.ko.json")):
        name = f.name.split(".")[0]
        if name not in MANUALS:
            continue
        tidt, relt = MANUALS[name]
        tid = tidt.format(d=DIGIT[region])
        rel = relt.format(code=WUP_CODE[region])
        if name == "wup":  # 0005001b10059x00
            tid = f"0005001b10059{DIGIT[region]}00"
        src = find_src(roots, tid, rel)
        if src is None:
            print(f"manual {name}: original {tid}/{rel} not found (install it with a CDN download tool (not included))")
            allrep[name] = {"missing": f"{tid}/{rel}"}
            continue
        doc = json.loads(f.read_text(encoding="utf-8"))
        rep: dict = {}
        new = build(src.read_bytes(), doc["strings"], m, rep, doc.get("clone"))
        if specs:
            new = apply_jpegs(new, name, specs, masters, images, rep)
        if not rep.get("groups") and not rep.get("jpeg"):
            print(f"manual {name} {region}: no translated language group, left as is")
            allrep[name] = rep
            continue
        dst = out / "sys/title" / tid[:8] / tid[8:] / rel
        dst.parent.mkdir(parents=True, exist_ok=True)
        dst.write_bytes(new)
        allrep[name] = rep
        print(f"manual {name} {region}: {rep.get('groups', {})}, cloned {rep.get('cloned', {})}, "
              f"shrunk {len(rep.get('shrunk', []))}, overflow {len(rep.get('overflow', []))}, "
              f"pictures {len(rep.get('jpeg', []))} -> {dst}")
        if rep.get("jpeg_no_diff"):
            print(f"  pictures without a diff for this original: {len(rep['jpeg_no_diff'])} (left as is)")
    if report:
        report.write_text(json.dumps(allrep, ensure_ascii=False, indent=1), encoding="utf-8")
    return 0


def main() -> int:
    container.require_oead()
    sys.stdout.reconfigure(encoding="utf-8")
    if len(sys.argv) > 1 and sys.argv[1] == "release":
        ap = argparse.ArgumentParser()
        ap.add_argument("cmd")
        ap.add_argument("--region", choices=sorted(DIGIT), required=True)
        ap.add_argument("--translations", type=Path, required=True, help="translations/manual")
        ap.add_argument("--src", type=Path, action="append", default=[])
        ap.add_argument("--fonts", type=Path, required=True)
        ap.add_argument("--out", type=Path, required=True, help="storage_mlc")
        ap.add_argument("--report", type=Path)
        ap.add_argument("--images", type=Path, help="translations/images (manual-jpeg.json: Korean screen pictures)")
        ap.add_argument("--masters", type=Path, help="private master PNG folder (use the PNGs instead of the diffs)")
        a = ap.parse_args()
        return release(a.region, a.translations, a.src, a.fonts, a.out, a.report, a.images, a.masters)
    ap = argparse.ArgumentParser()
    ap.add_argument("cmd", choices=["extract", "build", "selftest", "render"])
    ap.add_argument("bfma", type=Path)
    ap.add_argument("--lang")
    ap.add_argument("--page")
    ap.add_argument("--tr", type=Path)
    ap.add_argument("--fonts", type=Path)
    ap.add_argument("--out", type=Path)
    ap.add_argument("--report", type=Path)
    a = ap.parse_args()
    raw = a.bfma.read_bytes()
    if a.cmd == "selftest":
        return 0 if selftest(raw) else 1
    m = Metrics(a.fonts) if a.fonts else None
    if a.cmd == "extract":
        a.out.write_text(json.dumps({"bfma": a.bfma.name, "strings": extract(raw, a.lang, m)}, ensure_ascii=False, indent=1),
                         encoding="utf-8")
        return 0
    if a.cmd == "render":
        render(raw, a.lang, a.page, a.fonts, a.out)
        return 0
    rep: dict = {}
    doc = json.loads(a.tr.read_text(encoding="utf-8"))
    a.out.write_bytes(build(raw, doc["strings"], m, rep, doc.get("clone")))
    if a.report:
        a.report.write_text(json.dumps(rep, ensure_ascii=False, indent=1), encoding="utf-8")
    print({k: (len(v) if isinstance(v, (list, dict)) else v) for k, v in rep.items()})
    return 0


if __name__ == "__main__":
    sys.exit(main())
