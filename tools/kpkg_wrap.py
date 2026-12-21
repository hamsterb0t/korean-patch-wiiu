"""Wrappers of the KOPATCH 1 package (docs/package-format.md, "wrap"): detect, unwrap, rewrap.

  none            raw bytes as they are
  yaz0 <align>    "Yaz0" + u32 BE plain size + u32 BE align + u32 0 + stream   (pure-Python codec here)
  zlib <level>    zlib stream (RFC 1950), nothing after it
  szlib <level>   u32 BE plain size + zlib stream
  bfttf <magic>   u32 BE magic^key, u32 BE size^key, content XOR key (4-byte BE words, tail with the key's
                  first bytes); the key is passed in by the caller and never stored anywhere

Wrappers the package format does not know (LH, NWF .oma, zlib with bytes after the stream) are reported
as `none` with a warning: the diff is then made between the compressed bytes.

  python -I tools/kpkg_wrap.py detect <file> [--bfttf-key-file f]
  python -I tools/kpkg_wrap.py unwrap <file> --out <file> [--bfttf-key-file f]
"""
from __future__ import annotations

import argparse
import struct
import sys
import zlib
from dataclasses import dataclass
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import lh  # noqa: E402  (pure Python, only used to recognise LH files)

KINDS = ("none", "yaz0", "zlib", "szlib", "bfttf")
ZLIB_FLG = (0x01, 0x5E, 0x9C, 0xDA)
YAZ0_MAX = 0x111          # longest Yaz0 match (0xFF + 0x12)
YAZ0_WINDOW = 0x1000


class WrapError(ValueError):
    pass


@dataclass(frozen=True)
class Wrap:
    kind: str
    arg: int = 0                   # yaz0: align, zlib/szlib: level, bfttf: magic, none: 0
    warning: str | None = None     # set when an unknown wrapper fell back to none

    def text(self) -> str:
        """manifest form: 'none', 'yaz0 0', 'zlib 6', 'szlib 9', 'bfttf 1a2b3c4d'"""
        if self.kind == "none":
            return "none"
        if self.kind == "bfttf":
            return f"bfttf {self.arg:08x}"
        return f"{self.kind} {self.arg}"


def parse_wrap(tokens: list[str]) -> Wrap:
    """strict parse of the manifest's `wrap` values"""
    if not tokens or tokens[0] not in KINDS:
        raise WrapError(f"unknown wrap {' '.join(tokens)!r}")
    k = tokens[0]
    if k == "none":
        if len(tokens) != 1:
            raise WrapError("wrap none takes no value")
        return Wrap("none")
    if len(tokens) != 2:
        raise WrapError(f"wrap {k} takes one value")
    v = tokens[1]
    if k == "bfttf":
        if len(v) != 8 or any(c not in "0123456789abcdefABCDEF" for c in v):
            raise WrapError("bfttf magic must be 8 hex digits")
        return Wrap(k, int(v, 16))
    if not v.isascii() or not v.isdigit():
        raise WrapError(f"wrap {k}: {v!r} is not a decimal number")
    n = int(v)
    if k == "yaz0" and n > 0xFFFFFFFF:
        raise WrapError("yaz0 align > 0xFFFFFFFF")
    if k in ("zlib", "szlib") and n > 9:
        raise WrapError("zlib level must be 0..9")
    return Wrap(k, n)


# ---------------------------------------------------------------- Yaz0
def yaz0_decompress(raw: bytes) -> bytes:
    raw = bytes(raw)
    if len(raw) < 16 or raw[:4] != b"Yaz0":
        raise WrapError("not a Yaz0 stream")
    size = struct.unpack_from(">I", raw, 4)[0]
    out = bytearray()
    p, n = 16, len(raw)
    while len(out) < size:
        if p >= n:
            raise WrapError("Yaz0 stream truncated")
        code = raw[p]
        p += 1
        if code == 0xFF and p + 8 <= n and len(out) + 8 <= size:
            out += raw[p:p + 8]
            p += 8
            continue
        for bit in range(7, -1, -1):
            if len(out) >= size:
                break
            if code >> bit & 1:
                if p >= n:
                    raise WrapError("Yaz0 stream truncated")
                out.append(raw[p])
                p += 1
                continue
            if p + 2 > n:
                raise WrapError("Yaz0 stream truncated")
            b0, b1 = raw[p], raw[p + 1]
            p += 2
            dist = ((b0 & 0x0F) << 8 | b1) + 1
            if b0 >> 4:
                ln = (b0 >> 4) + 2
            else:
                if p >= n:
                    raise WrapError("Yaz0 stream truncated")
                ln = raw[p] + 0x12
                p += 1
            if dist > len(out):
                raise WrapError("Yaz0 back-reference before the start")
            if len(out) + ln > size:
                raise WrapError("Yaz0 back-reference past the plain size")
            start = len(out) - dist
            if dist >= ln:
                out += out[start:start + ln]
            else:                       # overlapping: repeat the last `dist` bytes
                pat = out[start:]
                out += (pat * (ln // dist + 1))[:ln]
    return bytes(out)


def _match(d: bytes, p: int, i: int, limit: int) -> int:
    n, step = 0, 16
    while n < limit:
        m = min(step, limit - n)
        if d[p + n:p + n + m] == d[i + n:i + n + m]:
            n += m
            step <<= 1
        elif m == 1:
            break
        else:
            step = m >> 1
    return n


def yaz0_compress(data: bytes, align: int = 0, chain: int = 16) -> bytes:
    """greedy LZ77 with a 3-byte hash chain; valid Yaz0 (bytes differ from Nintendo's encoder)"""
    data = bytes(data)
    n = len(data)
    if n > 0xFFFFFFFF or not 0 <= align <= 0xFFFFFFFF:
        raise WrapError("Yaz0: size or align out of range")
    out = bytearray(b"Yaz0" + struct.pack(">III", n, align, 0))
    heads: dict = {}
    i = 0
    while i < n:
        flag_pos = len(out)
        out.append(0)
        flags = 0
        for bit in range(8):
            if i >= n:
                break
            best_len = best_d = 0
            if i + 3 <= n:
                cands = heads.get(data[i:i + 3])
                if cands:
                    limit = min(YAZ0_MAX, n - i)
                    for p in reversed(cands):
                        d = i - p
                        if d > YAZ0_WINDOW:
                            break
                        ln = _match(data, p, i, limit)
                        if ln > best_len:
                            best_len, best_d = ln, d
                            if ln == limit:
                                break
            step = best_len if best_len >= 3 else 1
            for k in range(i, min(i + step, n - 2)):
                lst = heads.setdefault(data[k:k + 3], [])
                lst.append(k)
                if len(lst) > 2 * chain:
                    del lst[:chain]
            if best_len >= 3:
                dd = best_d - 1
                if best_len <= 0x11:
                    out += bytes(((best_len - 2) << 4 | dd >> 8, dd & 0xFF))
                else:
                    out += bytes((dd >> 8, dd & 0xFF, best_len - 0x12))
                i += best_len
            else:
                flags |= 0x80 >> bit
                out.append(data[i])
                i += 1
        out[flag_pos] = flags
    return bytes(out)


KP_HBITS, KP_CHAIN = 15, 96


def yaz0_compress_kp(data: bytes, align: int = 0) -> bytes:
    """the console engine's Yaz0 encoder (engine/src/yaz0.c, kp_yaz0_compress) byte for byte: a 3-byte
    hash chain over a 0x1000 window, at most 96 candidates, one-step lazy matching. A Yaz0 stream nested in
    another file must be made with this encoder: the package rebuilds it on the console (KDF2 GROUP yaz0)
    and the result's sha1 covers the compressed bytes."""
    data = bytes(data)
    n = len(data)
    if n > 0xFFFFFFFF or not 0 <= align <= 0xFFFFFFFF:
        raise WrapError("Yaz0: size or align out of range")
    head = [-1] * (1 << KP_HBITS)
    prev = [-1] * YAZ0_WINDOW
    shift = 32 - KP_HBITS
    hashes = [(((data[p] << 16 | data[p + 1] << 8 | data[p + 2]) * 2654435761) & 0xFFFFFFFF) >> shift
              for p in range(n - 2)]
    state = [0]                                 # positions < state[0] are in the chains

    def find(pos: int) -> tuple[int, int]:
        maxlen = n - pos
        if maxlen < 3:
            return 0, 0
        if maxlen > YAZ0_MAX:
            maxlen = YAZ0_MAX
        ins = state[0]
        while ins < pos:                       # mf_insert_upto
            if ins + 3 <= n:
                h = hashes[ins]
                prev[ins & 0xFFF] = head[h]
                head[h] = ins
            ins += 1
        state[0] = ins
        best = bestd = 0
        cand = head[hashes[pos]]
        depth = KP_CHAIN
        while cand >= 0 and depth > 0:
            depth -= 1
            if pos - cand > YAZ0_WINDOW:
                break
            if data[cand + best] == data[pos + best]:
                ln = _match(data, cand, pos, maxlen)
                if ln > best:
                    best, bestd = ln, pos - cand
                    if ln == maxlen:
                        break
            nxt = prev[cand & 0xFFF]
            if nxt >= cand:
                break
            cand = nxt
        return (best, bestd) if best >= 3 else (0, 0)

    out = bytearray(b"Yaz0" + struct.pack(">III", n, align, 0))
    pos = nitems = 0
    flag_at = 16
    while pos < n:
        if nitems == 0:
            flag_at = len(out)
            out.append(0)
        ln, dist = find(pos)
        if ln and ln < YAZ0_MAX and pos + 1 < n:
            l2, _ = find(pos + 1)
            if l2 > ln + 1:
                ln = 0
        if ln:
            r = dist - 1
            if ln < 0x12:
                out += bytes((((ln - 2) << 4) | (r >> 8), r & 0xFF))
            else:
                out += bytes((r >> 8, r & 0xFF, ln - 0x12))
            pos += ln
        else:
            out[flag_at] |= 0x80 >> nitems
            out.append(data[pos])
            pos += 1
        nitems = (nitems + 1) & 7
    return bytes(out)


# ---------------------------------------------------------------- zlib
def _inflate_exact(stream: bytes) -> bytes:
    d = zlib.decompressobj()
    try:
        inner = d.decompress(stream) + d.flush()
    except zlib.error as e:
        raise WrapError(f"zlib: {e}") from None
    if not d.eof:
        raise WrapError("zlib stream truncated")
    if d.unused_data:
        raise WrapError(f"{len(d.unused_data)} bytes after the zlib stream")
    return inner


def _is_zlib_head(b: bytes) -> bool:
    return len(b) >= 2 and b[0] == 0x78 and b[1] in ZLIB_FLG


def _zlib_level(stream: bytes, inner: bytes) -> int:
    """the level that reproduces the stream exactly, else the one the header's FLEVEL suggests"""
    group = {0x01: (1, 0), 0x5E: (5, 2, 3, 4), 0x9C: (6,), 0xDA: (9, 7, 8)}[stream[1]]   # by FLEVEL
    for lv in group:
        if zlib.compress(inner, lv) == stream:
            return lv
    return group[0]


# ---------------------------------------------------------------- bfttf
def _xor_key(data: bytes, key: int) -> bytes:
    n = len(data)
    if not n:
        return b""
    pat = (key.to_bytes(4, "big") * (n // 4 + 1))[:n]
    return (int.from_bytes(data, "big") ^ int.from_bytes(pat, "big")).to_bytes(n, "big")


def bfttf_decrypt(raw: bytes, key: int) -> tuple[int, bytes]:
    """-> (magic, content)"""
    if len(raw) < 8:
        raise WrapError("bfttf shorter than its header")
    w0, w1 = struct.unpack_from(">II", raw, 0)
    magic, size = w0 ^ key, w1 ^ key
    if size != len(raw) - 8:
        raise WrapError(f"bfttf size {size} != content {len(raw) - 8} (wrong key?)")
    return magic, _xor_key(raw[8:], key)


def bfttf_encrypt(content: bytes, key: int, magic: int) -> bytes:
    if len(content) > 0xFFFFFFFF:
        raise WrapError("bfttf content too large")
    return struct.pack(">II", magic ^ key, len(content) ^ key) + _xor_key(content, key)


def read_key_file(path: Path) -> int:
    t = path.read_text(encoding="utf-8").strip()
    if len(t) != 8 or any(c not in "0123456789abcdefABCDEF" for c in t):
        raise WrapError(f"{path}: the key must be 8 hex digits")
    return int(t, 16)


# ---------------------------------------------------------------- detect / unwrap / rewrap
def _unknown(raw: bytes) -> str | None:
    """name of a wrapper the package format does not support, or None"""
    if lh.looks_like(raw):
        try:
            lh.decompress(raw)
            return "LH"
        except (lh.LHError, IndexError, KeyError, ValueError):
            pass
    if _is_zlib_head(raw) and len(raw) >= 0x80 and len(raw) % 0x40 == 0:
        foff = struct.unpack_from("<I", raw, len(raw) - 0x40 + 0x34)[0]
        if foff == len(raw) - 0x40:
            return "NWF .oma"
    return None


def detect(raw: bytes, name: str = "", key: int | None = None) -> Wrap:
    """wrapper of an original file, by its bytes (and the name for bfttf). Raises WrapError for a
    file that claims a wrapper but is broken, or a .bfttf without a key."""
    raw = bytes(raw)
    low = name.lower()
    if low.endswith((".bfttf", ".bfotf")):
        if key is None:
            raise WrapError(f"{name}: bfttf needs the key (--bfttf-key-file)")
        magic, _ = bfttf_decrypt(raw, key)
        return Wrap("bfttf", magic)
    if raw[:4] == b"Yaz0":
        if len(raw) < 16:
            raise WrapError("Yaz0 header truncated")
        return Wrap("yaz0", struct.unpack_from(">I", raw, 8)[0])     # the stream is checked by unwrap()
    other = _unknown(raw)
    if other:
        return Wrap("none", 0, f"{other} compression is not supported by the package format: diffing the packed bytes")
    if _is_zlib_head(raw):
        try:
            inner = _inflate_exact(raw)
        except WrapError as e:
            return Wrap("none", 0, f"looks like zlib but {e}: diffing the packed bytes")
        return Wrap("zlib", _zlib_level(raw, inner))
    if len(raw) > 6 and _is_zlib_head(raw[4:]):
        try:
            inner = _inflate_exact(raw[4:])
        except WrapError as e:
            return Wrap("none", 0, f"looks like size+zlib but {e}: diffing the packed bytes")
        if struct.unpack_from(">I", raw, 0)[0] != len(inner):
            return Wrap("none", 0, "looks like size+zlib but the size field differs: diffing the packed bytes")
        return Wrap("szlib", _zlib_level(raw[4:], inner))
    return Wrap("none")


def unwrap(raw: bytes, w: Wrap, key: int | None = None) -> bytes:
    raw = bytes(raw)
    if w.kind == "none":
        return raw
    if w.kind == "yaz0":
        return yaz0_decompress(raw)
    if w.kind == "zlib":
        if not _is_zlib_head(raw):
            raise WrapError("not a zlib stream")
        return _inflate_exact(raw)
    if w.kind == "szlib":
        if len(raw) < 6 or not _is_zlib_head(raw[4:]):
            raise WrapError("not size + zlib")
        inner = _inflate_exact(raw[4:])
        if struct.unpack_from(">I", raw, 0)[0] != len(inner):
            raise WrapError("szlib size field differs from the content")
        return inner
    if w.kind == "bfttf":
        if key is None:
            raise WrapError("bfttf needs the key")
        magic, inner = bfttf_decrypt(raw, key)
        if magic != w.arg:
            raise WrapError(f"bfttf magic {magic:08x} != {w.arg:08x} (wrong key?)")
        return inner
    raise WrapError(f"unknown wrap {w.kind}")


def rewrap(inner: bytes, w: Wrap, key: int | None = None) -> bytes:
    if w.kind == "none":
        return bytes(inner)
    if w.kind == "yaz0":
        return yaz0_compress(inner, w.arg)
    if w.kind == "zlib":
        return zlib.compress(inner, w.arg)
    if w.kind == "szlib":
        if len(inner) > 0xFFFFFFFF:
            raise WrapError("szlib content too large")
        return struct.pack(">I", len(inner)) + zlib.compress(inner, w.arg)
    if w.kind == "bfttf":
        if key is None:
            raise WrapError("bfttf needs the key")
        return bfttf_encrypt(inner, key, w.arg)
    raise WrapError(f"unknown wrap {w.kind}")


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("cmd", choices=("detect", "unwrap"))
    ap.add_argument("file", type=Path)
    ap.add_argument("--out", type=Path)
    ap.add_argument("--bfttf-key-file", type=Path)
    a = ap.parse_args(argv)
    key = read_key_file(a.bfttf_key_file) if a.bfttf_key_file else None
    raw = a.file.read_bytes()
    w = detect(raw, a.file.name, key)
    print(w.text() + (f"   WARN {w.warning}" if w.warning else ""))
    if a.cmd == "unwrap":
        if not a.out:
            ap.error("--out is required")
        a.out.write_bytes(unwrap(raw, w, key))
    return 0


if __name__ == "__main__":
    sys.exit(main())
