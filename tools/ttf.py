"""Minimal TrueType reader: unitsPerEm, ascent/descent, cmap (format 4/12) and advance widths.
Enough to measure text widths without fontTools."""
from __future__ import annotations

import struct
from pathlib import Path


class Font:
    def __init__(self, path: Path):
        d = Path(path).read_bytes()
        self.data = d
        n = struct.unpack(">H", d[4:6])[0]
        self.tables = {}
        for i in range(n):
            tag, _, off, ln = struct.unpack(">4sIII", d[12 + 16 * i:28 + 16 * i])
            self.tables[tag.decode("latin-1")] = (off, ln)
        head = self.tables["head"][0]
        self.upem = struct.unpack(">H", d[head + 18:head + 20])[0]
        hh = self.tables["hhea"][0]
        self.ascent, self.descent, self.line_gap = struct.unpack(">hhh", d[hh + 4:hh + 10])
        nhm = struct.unpack(">H", d[hh + 34:hh + 36])[0]
        hm = self.tables["hmtx"][0]
        self.adv = [struct.unpack(">H", d[hm + 4 * i:hm + 4 * i + 2])[0] for i in range(nhm)]
        self.cmap = self._cmap()

    def _cmap(self) -> dict[int, int]:
        d = self.data
        base = self.tables["cmap"][0]
        n = struct.unpack(">H", d[base + 2:base + 4])[0]
        subs = []
        for i in range(n):
            pid, eid, off = struct.unpack(">HHI", d[base + 4 + 8 * i:base + 12 + 8 * i])
            fmt = struct.unpack(">H", d[base + off:base + off + 2])[0]
            subs.append((fmt, pid, eid, base + off))
        subs.sort(key=lambda s: (s[0] != 12, s[0] != 4))
        out: dict[int, int] = {}
        for fmt, _, _, o in subs:
            if fmt == 12:
                ng = struct.unpack(">I", d[o + 12:o + 16])[0]
                for g in range(ng):
                    s, e, gid = struct.unpack(">III", d[o + 16 + 12 * g:o + 28 + 12 * g])
                    for c in range(s, e + 1):
                        out.setdefault(c, gid + c - s)
            elif fmt == 4:
                segx2 = struct.unpack(">H", d[o + 6:o + 8])[0]
                seg = segx2 // 2
                ends = struct.unpack(f">{seg}H", d[o + 14:o + 14 + segx2])
                starts = struct.unpack(f">{seg}H", d[o + 16 + segx2:o + 16 + 2 * segx2])
                deltas = struct.unpack(f">{seg}h", d[o + 16 + 2 * segx2:o + 16 + 3 * segx2])
                ro_off = o + 16 + 3 * segx2
                ros = struct.unpack(f">{seg}H", d[ro_off:ro_off + segx2])
                for i in range(seg):
                    for c in range(starts[i], ends[i] + 1):
                        if c == 0xFFFF:
                            continue
                        if ros[i] == 0:
                            gid = (c + deltas[i]) & 0xFFFF
                        else:
                            p = ro_off + 2 * i + ros[i] + 2 * (c - starts[i])
                            gid = struct.unpack(">H", d[p:p + 2])[0]
                            if gid:
                                gid = (gid + deltas[i]) & 0xFFFF
                        if gid:
                            out.setdefault(c, gid)
            if out:
                break
        return out

    def has(self, ch: str) -> bool:
        return ord(ch) in self.cmap

    def advance(self, ch: str) -> float:
        """advance in em units (1.0 = font size)"""
        g = self.cmap.get(ord(ch))
        if g is None:
            return 1.0
        return self.adv[min(g, len(self.adv) - 1)] / self.upem
