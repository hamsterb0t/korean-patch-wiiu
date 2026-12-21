"""Compressed streams nested inside a file (docs/package-format.md, "KDF2"): find them, and say whether
the console engine can make the same bytes again.

A Wii U file often holds compressed parts inside: zlib .arc members of a manual (.bfma), Yaz0 layout
archives inside a .pack, the zlib payload of an NWF .oma, a whole LH (.arc.lh) file. When one member inside
such a part changes, the whole part is compressed again, and a diff between the compressed bytes would carry
every unchanged Nintendo member of it. The package therefore describes such a part by its plain content
(KDF2 GROUP: the console compresses it again) and offers the original's parts unpacked as COPY sources
(KDF2 derived sources).

  find(data)     -> [Stream]   top-level streams of `data`, each with its own nested streams (children)
  flatten(...)   -> every stream with the index of its parent (for derived sources)

Recognised (from the bytes, never from the name):
  LH           whole data (type byte 0x40, tools/lh.py)
  Yaz0         whole data ("Yaz0"; only below the top level - a whole-file Yaz0 is the manifest's wrap)
  NWF .oma     zlib payload + footer (tools/container.py, "OMA")
  zlib         stream at offset 0 (bytes after it stay plain), or a 4-byte BE size + stream (szlib)
  SARC / SA01  each member is looked at in turn

Stream.exact (worked out on first use) says whether our encoder gives the very same bytes from the plain content (zlib: some level
0..9 of zlib.compress; Yaz0: kpkg_wrap.yaz0_compress_kp with the stream's alignment; LH: lh.compress).
Only exact streams can be rebuilt on the console. Nintendo's own streams are never exact - that does not
matter, they are only sources; the patched streams come from our build tools.
"""
from __future__ import annotations

import hashlib
import struct
import zlib
from dataclasses import dataclass, field

import kpkg_wrap as kw
import lh

try:
    import oead          # faster Yaz0 decoding when present; the pure-Python decoder gives the same bytes
except ImportError:      # pragma: no cover
    oead = None

KINDS = {"zlib": 1, "yaz0": 2, "lh": 3}
MAX_DEPTH = 6
MIN_STREAM = 16          # smaller parts are left as they are
_ZLIB_TRY = {0x01: (1, 0, 2, 3, 4, 5, 6, 7, 8, 9), 0x5E: (2, 3, 4, 5, 6, 1, 7, 8, 9, 0),
             0x9C: (6, 5, 7, 4, 8, 3, 9, 2, 1, 0), 0xDA: (9, 7, 8, 6, 5, 4, 3, 2, 1, 0)}


@dataclass(eq=False)
class Stream:
    kind: str                 # zlib | yaz0 | lh
    start: int                # compressed bytes [start, end) in the parent's data
    end: int
    plain: bytes
    packed_bytes: bytes = field(repr=False, default=b"")   # the compressed bytes themselves
    align: int = 0            # Yaz0 alignment field
    label: str = ""
    children: list = field(default_factory=list)
    packed: str = ""          # sha1 of the compressed bytes
    _arg: int | None = field(default=None, repr=False)

    @property
    def arg(self) -> int:
        """zlib: the level whose zlib.compress gives these bytes (-1: none does); Yaz0: alignment; LH: 0.
        Worked out on first use (Nintendo's streams never need it)."""
        if self._arg is None:
            if self.kind == "zlib":
                self._arg = _zlib_level(self.packed_bytes, self.plain)
            elif self.kind == "yaz0":
                self._arg = self.align if kw.yaz0_compress_kp(self.plain, self.align) == self.packed_bytes else -1
            else:
                self._arg = 0 if lh.compress(self.plain) == self.packed_bytes else -1
        return self.align if self.kind == "yaz0" and self._arg >= 0 else self._arg

    @property
    def exact(self) -> bool:
        """our encoder gives the very same bytes from plain (so the console can rebuild it)"""
        return self.arg >= 0


def _zlib_level(stream: bytes, plain: bytes) -> int:
    for lv in _ZLIB_TRY.get(stream[1], range(10)):
        if zlib.compress(plain, lv) == stream:
            return lv
    return -1


def _inflate(data: bytes, at: int):
    """-> (plain, end of the stream) or None"""
    d = zlib.decompressobj()
    try:
        plain = d.decompress(data[at:]) + d.flush()
    except zlib.error:
        return None
    if not d.eof:
        return None
    return plain, len(data) - len(d.unused_data)


def _is_zlib(b: bytes, at: int = 0) -> bool:
    return len(b) >= at + 2 and b[at] == 0x78 and b[at + 1] in kw.ZLIB_FLG


def _oma_comp(raw: bytes):
    if not _is_zlib(raw) or len(raw) < 0x80 or len(raw) % 0x40:
        return None
    foff = struct.unpack_from("<I", raw, len(raw) - 0x40 + 0x34)[0]
    if foff != len(raw) - 0x40:
        return None
    comp, _plain = struct.unpack_from("<II", raw, foff - 8)
    return comp if 0 < comp <= foff - 8 and foff - 8 - comp < 0x40 else None


def yaz0_plain(raw: bytes) -> bytes:
    """Yaz0 decoding: oead when it is there (fast), the pure-Python decoder otherwise or when oead refuses"""
    if oead is not None and len(raw) >= 16 and raw[:4] == b"Yaz0":
        try:
            plain = bytes(oead.yaz0.decompress(raw))
            if len(plain) == struct.unpack_from(">I", raw, 4)[0]:
                return plain
        except (RuntimeError, ValueError):
            pass
    return kw.yaz0_decompress(raw)


def _sarc_members(raw: bytes):
    """[(name, offset, size)] or None when it is not a SARC we can read"""
    try:
        be = raw[6:8] == b"\xfe\xff"
        e = ">" if be else "<"
        data_start = struct.unpack_from(e + "I", raw, 0x0C)[0]
        node_count = struct.unpack_from(e + "H", raw, 0x14 + 6)[0]
        nodes = 0x14 + 0x0C
        names_off = nodes + node_count * 0x10 + 8
        out = []
        for i in range(node_count):
            h, attr, beg, end = struct.unpack_from(e + "IIII", raw, nodes + i * 0x10)
            if attr & 0x01000000:
                p = names_off + (attr & 0xFFFF) * 4
                name = raw[p:raw.index(b"\0", p)].decode("utf-8", "replace")
            else:
                name = f"#{h:08x}"
            if not beg <= end or data_start + end > len(raw):
                return None
            out.append((name, data_start + beg, end - beg))
        return out
    except (struct.error, ValueError):
        return None


def _sa01_members(d: bytes):
    try:
        n, align = struct.unpack(">II", d[4:12])
        offs = struct.unpack(f">{n}I", d[12:12 + 4 * n])
        sizes = struct.unpack(f">{n}I", d[12 + 4 * n:12 + 8 * n])
    except struct.error:
        return None
    out = []
    for i in range(n):
        o, s = align + offs[i], sizes[i]
        if o + s > len(d):
            return None
        out.append((f"#{i}", o, s))
    return out


def _whole(data: bytes, top: bool, label: str):
    """the stream that the whole of `data` is (LH, Yaz0, OMA, zlib, szlib), or None"""
    if len(data) < MIN_STREAM:
        return None
    if lh.looks_like(data):
        try:
            plain = lh.decompress(data)
        except (lh.LHError, IndexError, KeyError, ValueError):
            plain = None
        if plain is not None:
            return Stream("lh", 0, len(data), plain, data, 0, label)
    if data[:4] == b"Yaz0" and not top:
        try:
            plain = yaz0_plain(data)
        except Exception:  # noqa: BLE001 - a broken nested Yaz0 is just bytes to us
            return None
        if len(plain) != struct.unpack_from(">I", data, 4)[0]:
            return None
        return Stream("yaz0", 0, len(data), plain, data, struct.unpack_from(">I", data, 8)[0], label)
    comp = _oma_comp(data)
    if comp:
        r = _inflate(data[:comp], 0)
        if r and r[1] == comp:
            return Stream("zlib", 0, comp, r[0], data[:comp], 0, label)
    if _is_zlib(data):
        r = _inflate(data, 0)
        if r:
            return Stream("zlib", 0, r[1], r[0], data[:r[1]], 0, label)
    if len(data) > 6 and _is_zlib(data, 4):
        r = _inflate(data, 4)
        if r and struct.unpack_from(">I", data, 0)[0] == len(r[0]):
            return Stream("zlib", 4, r[1], r[0], data[4:r[1]], 0, label)
    return None


def find(data: bytes, label: str = "", top: bool = True, depth: int = 0) -> list[Stream]:
    """top-level compressed streams of data (sorted, not overlapping), each with its children"""
    data = bytes(data)
    if depth > MAX_DEPTH:
        return []
    s = _whole(data, top, label)
    if s is not None:
        s.packed = hashlib.sha1(s.packed_bytes).hexdigest()
        s.children = find(s.plain, label, False, depth + 1)
        return [s]
    mem = None
    if data[:4] == b"SARC":
        mem = _sarc_members(data)
    elif data[:4] == b"SA01":
        mem = _sa01_members(data)
    out: list[Stream] = []
    for name, off, size in sorted(mem or [], key=lambda m: m[1]):
        if out and off < out[-1].end:
            continue                                    # overlapping members: keep the first
        for c in find(data[off:off + size], f"{label}/{name}" if label else name, False, depth + 1):
            c.start += off
            c.end += off
            out.append(c)
    return out


def flatten(streams: list[Stream], parent: int = 0, out: list | None = None) -> list[tuple[int, Stream]]:
    """[(parent source index, stream)] in parent-before-child order; parent 0 is the data find() was given,
    the i-th entry of the list is source 1 + i"""
    if out is None:
        out = []
    for s in streams:
        out.append((parent, s))
        me = len(out)                                   # this stream's source index
        flatten(s.children, me, out)
    return out


def walk(streams: list[Stream]):
    for s in streams:
        yield s
        yield from walk(s.children)
