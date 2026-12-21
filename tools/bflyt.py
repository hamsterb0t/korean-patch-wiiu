"""Minimal BFLYT (Wii U, big endian) reader: text boxes (txt1) and parts (prt1) with hierarchy,
plus a collector that finds every .bflyt inside nested Yaz0/SARC containers (.pack/.szs/.arc)."""
from __future__ import annotations

import struct
from dataclasses import dataclass, field
from pathlib import Path

try:
    import oead  # only iter_layouts / collect need it; parse() works without
except ImportError:  # pragma: no cover
    oead = None


@dataclass
class Pane:
    kind: str
    name: str
    w: float
    h: float
    sx: float = 1.0
    sy: float = 1.0
    visible: bool = True
    parent: "Pane | None" = None
    children: list = field(default_factory=list)
    # txt1
    font: str = ""
    fsx: float = 0.0
    fsy: float = 0.0
    char_space: float = 0.0
    line_space: float = 0.0
    align: int = 0
    origin: int = 0
    text: str = ""
    # prt1
    part: str = ""
    magx: float = 1.0
    magy: float = 1.0
    overrides: dict = field(default_factory=dict)  # pane name -> Pane (txt1 replacement)


@dataclass
class Layout:
    name: str
    w: float
    h: float
    fonts: list
    panes: dict  # name -> Pane
    root: Pane | None = None


def _pane(kind: str, s: bytes, fonts: list) -> Pane:
    flags = s[8]
    name = s[12:36].split(b"\0")[0].decode("latin-1")
    sx, sy, w, h = struct.unpack(">ffff", s[68:84])
    p = Pane(kind, name, w, h, sx, sy, bool(flags & 1))
    if kind == "txt1":
        _, ts, _, fi, tp, ta, _, _ = struct.unpack(">HHHHBBBB", s[0x54:0x60])
        to = struct.unpack(">I", s[0x64:0x68])[0]
        p.fsx, p.fsy, p.char_space, p.line_space = struct.unpack(">ffff", s[0x70:0x80])
        p.font = fonts[fi] if fi < len(fonts) else ""
        p.align, p.origin = ta, tp
        if to and ts:
            p.text = s[to:to + ts].decode("utf-16-be", "replace").rstrip("\0")
    elif kind == "prt1":
        pc, p.magx, p.magy = struct.unpack(">Iff", s[0x54:0x60])
        p.part = s[0x60 + pc * 0x28:].split(b"\0")[0].decode("latin-1")
        for i in range(pc):
            e = s[0x60 + i * 0x28:0x60 + (i + 1) * 0x28]
            pname = e[:24].split(b"\0")[0].decode("latin-1")
            poff = struct.unpack(">I", e[28:32])[0]
            if poff and s[poff:poff + 4] == b"txt1":
                sz = struct.unpack(">I", s[poff + 4:poff + 8])[0]
                p.overrides[pname] = _pane("txt1", s[poff:poff + sz], fonts)
    return p


def parse(data: bytes, name: str) -> Layout:
    hdr = struct.unpack(">H", data[6:8])[0]
    n = struct.unpack(">H", data[0x10:0x12])[0]
    off = hdr
    fonts: list = []
    panes: dict = {}
    lw = lh = 0.0
    stack: list[Pane] = []
    last: Pane | None = None
    root = None
    for _ in range(n):
        if off + 8 > len(data):
            break
        mg = data[off:off + 4].decode("latin-1")
        sz = struct.unpack(">I", data[off + 4:off + 8])[0]
        if sz < 8:
            raise ValueError(f"{name}: section {mg!r} at 0x{off:x} has bad size {sz}")
        s = data[off:off + sz]
        if mg == "lyt1":
            lw, lh = struct.unpack(">ff", s[12:20])
        elif mg == "fnl1":
            cnt = struct.unpack(">H", s[8:10])[0]
            for i in range(cnt):
                o = struct.unpack(">I", s[12 + 4 * i:16 + 4 * i])[0] + 12
                fonts.append(s[o:].split(b"\0")[0].decode("latin-1"))
        elif mg in ("pan1", "txt1", "pic1", "wnd1", "bnd1", "prt1", "scr1", "ali1"):
            p = _pane(mg, s, fonts)
            if stack:
                p.parent = stack[-1]
                stack[-1].children.append(p)
            elif root is None:
                root = p
            panes.setdefault(p.name, p)
            last = p
        elif mg == "pas1":
            if last is not None:
                stack.append(last)
        elif mg == "pae1":
            if stack:
                stack.pop()
        off += sz
        if off >= len(data):
            break
    return Layout(name, lw, lh, fonts, panes, root)


def move_pane(data: bytes, name: str, old, new) -> bytes:
    """Change one pane's x, y translation (same length). `old` must be what the file has: a different
    layout (another system version) is an error, not a silent wrong move."""
    off, n, hits = struct.unpack(">H", data[6:8])[0], struct.unpack(">H", data[0x10:0x12])[0], []
    for _ in range(n):
        sz = struct.unpack(">I", data[off + 4:off + 8])[0]
        if sz < 8:
            raise ValueError(f"bad section size at 0x{off:x}")
        if data[off:off + 4] in (b"pan1", b"txt1", b"pic1", b"wnd1", b"bnd1", b"prt1") \
                and data[off + 12:off + 36].split(b"\0")[0] == name.encode("latin-1"):
            hits.append(off + 44)
        off += sz
    if len(hits) != 1:
        raise ValueError(f"pane {name}: found {len(hits)} times")
    cur = struct.unpack(">ff", data[hits[0]:hits[0] + 8])
    if all(abs(c - o) <= 0.01 for c, o in zip(cur, new)):
        return data                                       # built before: nothing left to do
    if any(abs(c - o) > 0.01 for c, o in zip(cur, old)):
        raise ValueError(f"pane {name}: at {cur}, expected {tuple(old)}")
    return data[:hits[0]] + struct.pack(">ff", *new) + data[hits[0] + 8:]


def iter_layouts(data: bytes, depth: int = 0):
    """yield (bflyt name, bytes) from any nesting of Yaz0 / SARC"""
    if data[:4] == b"Yaz0":
        data = bytes(oead.yaz0.decompress(data))
    if data[:4] != b"SARC" or depth > 6:
        return
    for f in oead.Sarc(data).get_files():
        d = bytes(f.data)
        if f.name.endswith(".bflyt") and d[:4] == b"FLYT":
            yield Path(f.name).stem, d
        elif d[:4] in (b"Yaz0", b"SARC"):
            yield from iter_layouts(d, depth + 1)


def collect(title_dir: Path) -> dict[str, Layout]:
    out: dict[str, Layout] = {}
    for p in sorted(Path(title_dir).rglob("*")):
        if not p.is_file() or p.suffix.lower() not in (".pack", ".szs", ".arc", ".sarc"):
            continue
        if p.name == "AllMessage.szs":
            continue
        try:
            for name, d in iter_layouts(p.read_bytes()):
                if name not in out:
                    out[name] = parse(d, name)
        except Exception:  # noqa: BLE001
            continue
    return out
