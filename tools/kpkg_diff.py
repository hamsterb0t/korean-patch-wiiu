"""KDF1 / KDF2 binary diff (docs/package-format.md, "차분 파일 (.kdf)") — own implementation.

  "KDF1" | varint target_size | varint source_count | ops ... | 00 (END) | sha1(target) 20 bytes
  COPY 01 varint src, varint offset, varint length    bytes [offset, offset+length) of source src
  ADD  02 varint length, bytes                         new bytes
  FILL 03 varint length, 1 byte                        one byte repeated
  varint = unsigned LEB128, at most 5 bytes, value <= 0xFFFFFFFF

KDF2 (nested compressed parts, tools/kpkg_nest.py) adds, after source_count:
  varint derived_count, then per derived source: u8 kind, varint parent, varint offset, varint length,
  varint plain_size  -- source (source_count + i) = the parent source's bytes [offset, offset+length)
  unpacked by kind (1 zlib, 2 Yaz0, 3 LH); the parent is a base source or an earlier derived one
and one op:
  GROUP 04 u8 kind, varint arg, varint plain_size, ops ..., 00
        the ops build plain_size bytes, which are compressed (1 zlib level arg, 2 Yaz0 with alignment arg by
        the console engine's encoder, 3 LH with arg 0) and appended. Groups may nest (at most 8 deep).

make_diff() uses simple block matching: every source is indexed at a fixed stride (dict keyed by the
block's bytes, first occurrence wins, source 0 before the refs), the target is scanned position by
position; at each position the "continuation" of the previous COPY is tried first (same-length edit:
source resumes at the same distance; insertion: source resumes where the COPY ended), then the
index. A candidate is extended forward (chunked slice compares) and backward into the pending ADD;
the longest wins. Runs of >= 16 identical bytes become FILL. Pure Python, no external diff code.

  python -I tools/kpkg_diff.py make <target> <source> [<ref> ...] --out <diff>
  python -I tools/kpkg_diff.py apply <diff> <source> [<ref> ...] --out <target>
  python -I tools/kpkg_diff.py stats <diff>
"""
from __future__ import annotations

import argparse
import hashlib
import re
import sys
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import kpkg_wrap as kw  # noqa: E402
import lh  # noqa: E402

MAGIC = b"KDF1"
MAGIC2 = b"KDF2"
OP_END, OP_COPY, OP_ADD, OP_FILL, OP_GROUP = 0, 1, 2, 3, 4
K_ZLIB, K_YAZ0, K_LH = 1, 2, 3
KIND_NAMES = {K_ZLIB: "zlib", K_YAZ0: "yaz0", K_LH: "lh"}
KIND_IDS = {v: k for k, v in KIND_NAMES.items()}
MAX_GROUP_DEPTH = 8
MAX_DERIVED = 4096
MAX_U32 = 0xFFFFFFFF
FILL_MIN = 16          # runs of at least this many identical bytes become FILL
CONT_MIN = 8           # a continuation candidate must match this many bytes to be tried
CONT_WINDOW = 256      # continuation is tried only this far past the end of the previous COPY
_RUN = re.compile(rb"(.)\1{%d,}" % (FILL_MIN - 1), re.S)


class KdfError(ValueError):
    pass


# ---------------------------------------------------------------- varints
def put_varint(out: bytearray, v: int) -> None:
    if not 0 <= v <= MAX_U32:
        raise KdfError(f"varint out of range: {v}")
    while v >= 0x80:
        out.append((v & 0x7F) | 0x80)
        v >>= 7
    out.append(v)


def varint(v: int) -> bytes:
    b = bytearray()
    put_varint(b, v)
    return bytes(b)


def get_varint(d: bytes, p: int) -> tuple[int, int]:
    """-> (value, next position); at most 5 bytes, value <= 0xFFFFFFFF (overlong forms are accepted)"""
    v = 0
    for k in range(5):
        if p >= len(d):
            raise KdfError("truncated varint")
        b = d[p]
        p += 1
        v |= (b & 0x7F) << (7 * k)
        if not b & 0x80:
            if v > MAX_U32:
                raise KdfError("varint > 0xFFFFFFFF")
            return v, p
    raise KdfError("varint longer than 5 bytes")


# ---------------------------------------------------------------- matching helpers
def _fwd(a: bytes, ai: int, b: bytes, bi: int, limit: int) -> int:
    """length of the common prefix of a[ai:] and b[bi:], at most limit (chunked compares)"""
    n, step = 0, 32
    while n < limit:
        m = min(step, limit - n)
        if a[ai + n:ai + n + m] == b[bi + n:bi + n + m]:
            n += m
            if step < 1 << 20:
                step <<= 1
        elif m == 1:
            break
        else:
            step = m >> 1
    return n


def _bwd(a: bytes, ai: int, b: bytes, bi: int, limit: int) -> int:
    """length of the common suffix of a[:ai] and b[:bi], at most limit"""
    limit = min(limit, ai, bi)
    n, step = 0, 16
    while n < limit:
        m = min(step, limit - n)
        if a[ai - n - m:ai - n] == b[bi - n - m:bi - n]:
            n += m
            if step < 1 << 20:
                step <<= 1
        elif m == 1:
            break
        else:
            step = m >> 1
    return n


def _emit_literal(out: bytearray, data: bytes) -> None:
    """ADD, with runs of >= FILL_MIN identical bytes as FILL"""
    pos = 0
    for m in _RUN.finditer(data):
        if m.start() > pos:
            out.append(OP_ADD)
            put_varint(out, m.start() - pos)
            out += data[pos:m.start()]
        out.append(OP_FILL)
        put_varint(out, m.end() - m.start())
        out.append(data[m.start()])
        pos = m.end()
    if pos < len(data):
        out.append(OP_ADD)
        put_varint(out, len(data) - pos)
        out += data[pos:]


def build_index(sources: list[bytes], block: int) -> dict:
    """block bytes -> (src << 40) | offset, sources indexed at stride `block`, first occurrence wins"""
    idx: dict = {}
    sd = idx.setdefault
    for si, s in enumerate(sources):
        base = si << 40
        for off in range(0, len(s) - block + 1, block):
            sd(s[off:off + block], base | off)
    return idx


# ---------------------------------------------------------------- make
def make_diff(target: bytes, sources: list[bytes], block: int = 16) -> bytes:
    if block < CONT_MIN:
        raise ValueError("block must be >= 8")
    target = bytes(target)
    sources = [bytes(s) for s in sources]
    if not sources:
        raise ValueError("at least one source (the unpacked original) is needed")
    T = len(target)
    if T > MAX_U32 or any(len(s) > MAX_U32 for s in sources):
        raise KdfError("target or source larger than 4 GiB - 1")
    out = bytearray(MAGIC)
    put_varint(out, T)
    put_varint(out, len(sources))
    _encode(out, target, sources, build_index(sources, block).get, block)
    out.append(OP_END)
    out += hashlib.sha1(target).digest()
    return bytes(out)


def _encode(out: bytearray, target: bytes, sources: list[bytes], get, block: int, srcmap=None) -> None:
    """COPY/ADD/FILL ops that build target (no header, no END); srcmap renumbers COPY sources"""
    T = len(target)
    i = add_start = 0
    psrc, psend, ptend = 0, 0, 0      # previous COPY: source, source end, target end
    src = sources[0]
    ins_key = src[0:CONT_MIN]
    last = T - CONT_MIN
    while i <= last:
        best_len = best_back = 0
        best_src = best_off = 0
        gap = i - ptend
        if gap <= CONT_WINDOW:
            # same-length edit: the source resumes at the same distance
            cs = psend + gap
            if target[i:i + CONT_MIN] == src[cs:cs + CONT_MIN]:
                f = _fwd(target, i, src, cs, min(T - i, len(src) - cs))
                bk = _bwd(target, i, src, cs, i - add_start)
                best_len, best_back, best_src, best_off = f + bk, bk, psrc, cs
            # insertion: the source resumes where the previous COPY ended
            if gap and target[i:i + CONT_MIN] == ins_key:
                f = _fwd(target, i, src, psend, min(T - i, len(src) - psend))
                bk = _bwd(target, i, src, psend, i - add_start)
                if f + bk > best_len:
                    best_len, best_back, best_src, best_off = f + bk, bk, psrc, psend
        hit = get(target[i:i + block])
        if hit is not None:
            hs, ho = hit >> 40, hit & 0xFFFFFFFFFF
            if not (best_len and hs == best_src and ho == best_off):
                s = sources[hs]
                f = _fwd(target, i, s, ho, min(T - i, len(s) - ho))
                bk = _bwd(target, i, s, ho, i - add_start)
                if f + bk > best_len:
                    best_len, best_back, best_src, best_off = f + bk, bk, hs, ho
        if best_len < CONT_MIN:
            i += 1
            continue

        a = i - best_back
        b = a + best_len
        if a > add_start:
            _emit_literal(out, target[add_start:a])
        v = target[a]
        if best_len >= FILL_MIN and target.count(target[a:a + 1], a, b) == best_len:
            # a run of one byte: FILL it all, past the end of the matched source run
            pat = bytes([v]) * 4096
            while b < T:
                k = _fwd(target, b, pat, 0, min(T - b, 4096))
                b += k
                if k < 4096:
                    break
            out.append(OP_FILL)
            put_varint(out, b - a)
            out.append(v)
        else:
            out.append(OP_COPY)
            put_varint(out, srcmap[best_src] if srcmap is not None else best_src)
            put_varint(out, best_off - best_back)
            put_varint(out, best_len)
            psrc, psend, ptend = best_src, best_off - best_back + best_len, b
            src = sources[psrc]
            ins_key = src[psend:psend + CONT_MIN]
        i = add_start = b
    if add_start < T:
        _emit_literal(out, target[add_start:])


# ---------------------------------------------------------------- KDF2: nested compressed parts
def compress_kind(kind: int, arg: int, plain: bytes) -> bytes:
    """what the console engine makes of a GROUP (same bytes: zlib 1.3 deflate, engine Yaz0, tools/lh.py)"""
    if kind == K_ZLIB:
        if not 0 <= arg <= 9:
            raise KdfError(f"zlib level {arg}")
        return zlib.compress(plain, arg)
    if kind == K_YAZ0:
        return kw.yaz0_compress_kp(plain, arg)
    if kind == K_LH:
        if arg != 0 or not plain:
            raise KdfError("LH group: arg must be 0 and the plain part not empty")
        return lh.compress(plain)
    raise KdfError(f"unknown group kind {kind}")


def unpack_kind(kind: int, packed: bytes, plain_size: int) -> bytes:
    """a derived source: zlib must end exactly at the end of `packed`; Yaz0 and LH ignore bytes after the stream"""
    try:
        if kind == K_ZLIB:
            d = zlib.decompressobj()
            plain = d.decompress(packed) + d.flush()
            if not d.eof or d.unused_data:
                raise KdfError("derived zlib: stream does not end at the given length")
        elif kind == K_YAZ0:
            plain = kw.yaz0_decompress(packed)
        elif kind == K_LH:
            plain = lh.decompress(packed)
        else:
            raise KdfError(f"unknown derived kind {kind}")
    except (zlib.error, kw.WrapError, lh.LHError, IndexError, KeyError) as e:
        raise KdfError(f"derived {KIND_NAMES.get(kind, kind)}: {e}") from None
    if len(plain) != plain_size:
        raise KdfError(f"derived {KIND_NAMES.get(kind, kind)}: {len(plain)} bytes, plain_size {plain_size}")
    return plain


def make_diff_nested(target: bytes, sources: list[bytes], orig_streams: list, target_streams: list,
                     use_group, block: int = 16) -> bytes:
    """KDF2: like make_diff, but the original's nested streams (kpkg_nest.find of sources[0]) are offered
    unpacked as derived sources, and every target stream with use_group(stream) true is written as a GROUP
    of its plain content (recursively). Derived sources that no COPY uses are left out."""
    import kpkg_nest as kn                                  # local: kpkg_nest imports kpkg_wrap only
    target = bytes(target)
    sources = [bytes(s) for s in sources]
    flat = kn.flatten(orig_streams)
    nb = len(sources)
    if len(flat) > MAX_DERIVED:
        raise KdfError(f"{len(flat)} derived sources (at most {MAX_DERIVED})")
    if len(target) > MAX_U32 or any(len(s) > MAX_U32 for s in sources):
        raise KdfError("target or source larger than 4 GiB - 1")
    # derived i (0-based) is source nb + i; its parent is 0 (sources[0]) or derived (p - 1)
    parents = [0 if p == 0 else nb + p - 1 for p, _ in flat]
    every = sources + [s.plain for _, s in flat]

    def body(srcs, srcmap):
        get = build_index(srcs, block).get
        out = bytearray()

        def enc(data: bytes, streams: list, depth: int):
            pos = 0
            for s in streams:
                if not use_group(s):
                    continue
                if depth >= MAX_GROUP_DEPTH:
                    raise KdfError("groups nested too deep")
                _encode(out, data[pos:s.start], srcs, get, block, srcmap)
                out.append(OP_GROUP)
                out.append(KIND_IDS[s.kind])
                put_varint(out, s.arg)
                put_varint(out, len(s.plain))
                enc(s.plain, s.children, depth + 1)
                out.append(OP_END)
                pos = s.end
            _encode(out, data[pos:], srcs, get, block, srcmap)

        enc(target, target_streams, 0)
        return out

    def used_sources(ops: bytes) -> set:
        hdr = bytearray(MAGIC2)
        put_varint(hdr, len(target))
        put_varint(hdr, len(every))
        put_varint(hdr, 0)
        d = bytes(hdr) + ops + b"\0" + bytes(20)
        return {s for op, s, *_ in iter_ops(d, check_size=False) if op == OP_COPY}

    used = used_sources(body(every, None))
    keep = set(range(nb))
    for s in sorted(used):
        while s >= nb and s not in keep:                     # a derived source needs its parents
            keep.add(s)
            s = parents[s - nb]
    order = sorted(keep)
    srcmap = {old: new for new, old in enumerate(order)}
    srcs = [every[i] for i in order]
    ops = body(srcs, None)                                  # re-encode against the kept sources only
    out = bytearray(MAGIC2)
    put_varint(out, len(target))
    put_varint(out, nb)
    put_varint(out, len(order) - nb)
    for old in order[nb:]:
        p, s = flat[old - nb]
        out.append(KIND_IDS[s.kind])
        put_varint(out, srcmap[parents[old - nb]])
        put_varint(out, s.start)
        put_varint(out, s.end - s.start)
        put_varint(out, len(s.plain))
    out += ops
    out.append(OP_END)
    out += hashlib.sha1(target).digest()
    return bytes(out)


# ---------------------------------------------------------------- read / apply
def parse_header(diff: bytes) -> tuple[int, int, int]:
    """-> (target_size, source_count, position after source_count) for KDF1 and KDF2"""
    if diff[:4] not in (MAGIC, MAGIC2):
        raise KdfError("not a KDF1/KDF2 diff")
    t, p = get_varint(diff, 4)
    n, p = get_varint(diff, p)
    if n < 1:
        raise KdfError("source_count 0")
    return t, n, p


def parse_derived(diff: bytes) -> tuple[list[tuple[int, int, int, int, int]], int]:
    """-> ([(kind, parent, offset, length, plain_size)], position of the first op); [] for KDF1"""
    _t, n, p = parse_header(diff)
    if diff[:4] == MAGIC:
        return [], p
    cnt, p = get_varint(diff, p)
    if cnt > MAX_DERIVED:
        raise KdfError(f"derived_count {cnt} > {MAX_DERIVED}")
    out = []
    for i in range(cnt):
        if p >= len(diff):
            raise KdfError("truncated derived source")
        kind = diff[p]
        p += 1
        if kind not in KIND_NAMES:
            raise KdfError(f"derived source {i}: unknown kind {kind}")
        par, p = get_varint(diff, p)
        off, p = get_varint(diff, p)
        ln, p = get_varint(diff, p)
        ps, p = get_varint(diff, p)
        if par >= n + i:
            raise KdfError(f"derived source {i}: parent {par} is not an earlier source")
        if ln == 0:
            raise KdfError(f"derived source {i}: length 0")
        out.append((kind, par, off, ln, ps))
    return out, p


def iter_ops(diff: bytes, check_size: bool = True):
    """yield (op, src, offset, length, target_pos, data_pos, depth) for every COPY/ADD/FILL (no source
    needed), and for GROUP (op 4, src = kind, offset = arg, length = plain_size) before its own ops.
    COPY: src/offset set; ADD: data_pos = position of the bytes in diff; FILL: offset = fill byte.
    target_pos counts within the innermost group's plain part. Checks the structure (lengths, bounds against
    target_size / plain_size, END, trailing sha1); a KDF2 top level with groups is checked by apply only."""
    t_size, n_src, _ = parse_header(diff)
    derived, p = parse_derived(diff)
    n_all = n_src + len(derived)
    stack = [[t_size, 0, False]]                 # per level: size, filled, has groups (size unknown)
    while True:
        if p >= len(diff):
            raise KdfError("missing END")
        op = diff[p]
        p += 1
        lvl = stack[-1]
        depth = len(stack) - 1
        if op == OP_END:
            if depth == 0:
                break
            if not lvl[2] and lvl[1] != lvl[0]:   # a level holding groups: lower bound only
                raise KdfError(f"group plain part {lvl[1]} bytes, plain_size {lvl[0]}")
            stack.pop()
            stack[-1][2] = True
            continue
        if op == OP_COPY:
            s, p = get_varint(diff, p)
            off, p = get_varint(diff, p)
            ln, p = get_varint(diff, p)
            if s >= n_all:
                raise KdfError(f"COPY source {s} >= source count {n_all}")
            item = (op, s, off, ln, lvl[1], -1, depth)
        elif op == OP_ADD:
            ln, p = get_varint(diff, p)
            if p + ln > len(diff):
                raise KdfError("ADD runs past the end of the diff")
            item = (op, 0, 0, ln, lvl[1], p, depth)
            p += ln
        elif op == OP_FILL:
            ln, p = get_varint(diff, p)
            if p >= len(diff):
                raise KdfError("truncated FILL")
            item = (op, 0, diff[p], ln, lvl[1], -1, depth)
            p += 1
        elif op == OP_GROUP and diff[:4] == MAGIC2:
            if depth >= MAX_GROUP_DEPTH:
                raise KdfError("groups nested too deep")
            if p >= len(diff):
                raise KdfError("truncated GROUP")
            kind = diff[p]
            p += 1
            if kind not in KIND_NAMES:
                raise KdfError(f"unknown group kind {kind}")
            arg, p = get_varint(diff, p)
            ps, p = get_varint(diff, p)
            if ps == 0:
                raise KdfError("group with plain_size 0")
            yield (op, kind, arg, ps, lvl[1], -1, depth)
            stack.append([ps, 0, False])
            continue
        else:
            raise KdfError(f"unknown op 0x{op:02x}")
        if ln == 0:
            raise KdfError("op with length 0")
        if lvl[1] + ln > lvl[0]:              # at the top level after a group: a lower bound only
            raise KdfError("result longer than target_size" if not depth else "group longer than plain_size")
        lvl[1] += ln
        yield item
    if check_size and not stack[0][2] and stack[0][1] != t_size:
        raise KdfError(f"result {stack[0][1]} bytes, target_size {t_size}")
    if len(diff) - p < 20:
        raise KdfError("missing sha1 after END")
    if len(diff) - p > 20:
        raise KdfError("trailing bytes after sha1")


def apply_diff(diff: bytes, sources: list[bytes]) -> bytes:
    """apply with every check of the spec; raises KdfError, never returns a partial result"""
    diff = bytes(diff)
    t_size, n_src, _ = parse_header(diff)
    if n_src != len(sources):
        raise KdfError(f"diff expects {n_src} sources, {len(sources)} given")
    derived, _p = parse_derived(diff)
    srcs = list(sources)
    for kind, par, off, ln, ps in derived:
        parent = srcs[par]
        if off + ln > len(parent):
            raise KdfError(f"derived source [{off}, {off + ln}) outside source {par} ({len(parent)} bytes)")
        srcs.append(unpack_kind(kind, parent[off:off + ln], ps))
    stack = [bytearray()]
    groups = []                                   # (kind, arg, plain_size) of the open groups
    for op, s, off, ln, _tpos, dp, depth in iter_ops(diff, check_size=False):
        while depth < len(groups):                # groups that ended before this op
            kind, arg, _ps = groups.pop()
            packed = compress_kind(kind, arg, bytes(stack.pop()))
            stack[-1] += packed
        out = stack[-1]
        if op == OP_COPY:
            src = srcs[s]
            if off + ln > len(src):
                raise KdfError(f"COPY [{off}, {off + ln}) outside source {s} ({len(src)} bytes)")
            out += src[off:off + ln]
        elif op == OP_ADD:
            out += diff[dp:dp + ln]
        elif op == OP_FILL:
            out += bytes([off]) * ln
        else:
            groups.append((s, off, ln))
            stack.append(bytearray())
        if len(stack[0]) > t_size:
            raise KdfError("result longer than target_size")
    while groups:
        kind, arg, _ps = groups.pop()
        packed = compress_kind(kind, arg, bytes(stack.pop()))
        stack[-1] += packed
    out = stack[0]
    if len(out) != t_size:
        raise KdfError(f"result {len(out)} bytes, target_size {t_size}")
    if hashlib.sha1(out).digest() != diff[-20:]:
        raise KdfError("result sha1 mismatch")
    return bytes(out)


def stats(diff: bytes) -> dict:
    t_size, n_src, _ = parse_header(diff)
    derived, _p = parse_derived(diff)
    n_all = n_src + len(derived)
    st = {"target_size": t_size, "source_count": n_src, "derived": len(derived), "diff_size": len(diff),
          "copy_ops": 0, "copy_bytes": 0, "add_ops": 0, "add_bytes": 0, "fill_ops": 0, "fill_bytes": 0,
          "groups": 0, "copy_bytes_by_source": [0] * n_all}
    for op, s, _off, ln, _t, _dp, _depth in iter_ops(diff):
        if op == OP_COPY:
            st["copy_ops"] += 1
            st["copy_bytes"] += ln
            st["copy_bytes_by_source"][s] += ln
        elif op == OP_ADD:
            st["add_ops"] += 1
            st["add_bytes"] += ln
        elif op == OP_FILL:
            st["fill_ops"] += 1
            st["fill_bytes"] += ln
        else:
            st["groups"] += 1
    return st


def add_runs(diff: bytes, min_len: int = 1):
    """yield (target_pos, bytes) of every ADD op of at least min_len bytes (inside groups too: there the
    bytes are plain, and target_pos counts within the group)"""
    for op, _s, _off, ln, tpos, dp, _depth in iter_ops(diff):
        if op == OP_ADD and ln >= min_len:
            yield tpos, diff[dp:dp + ln]


# ---------------------------------------------------------------- CLI
def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    m = sub.add_parser("make")
    m.add_argument("target", type=Path)
    m.add_argument("sources", type=Path, nargs="+")
    m.add_argument("--out", type=Path, required=True)
    m.add_argument("--block", type=int, default=16)
    a = sub.add_parser("apply")
    a.add_argument("diff", type=Path)
    a.add_argument("sources", type=Path, nargs="+")
    a.add_argument("--out", type=Path, required=True)
    s = sub.add_parser("stats")
    s.add_argument("diff", type=Path)
    args = ap.parse_args(argv)
    if args.cmd == "make":
        d = make_diff(args.target.read_bytes(), [p.read_bytes() for p in args.sources], args.block)
        args.out.write_bytes(d)
        print(stats(d))
    elif args.cmd == "apply":
        args.out.write_bytes(apply_diff(args.diff.read_bytes(), [p.read_bytes() for p in args.sources]))
    else:
        print(stats(args.diff.read_bytes()))
    return 0


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8")      # redirected or in Git Bash, a Korean Windows writes cp949 (no ｢ ｣ or long dash)
    sys.exit(main())
