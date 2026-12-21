"""Nintendo "LH" compression (type byte 0x40: LZ77 whose tokens are Huffman coded), as used by the
Nintendo TVii layout archives content/layouts/*.arc.lh. Independent implementation; the format below was
worked out from those files (decoding all of them reproduces their exact plain size and a valid SARC).

  header   u32 LE = 0x40 | plain_size << 8            (plain size < 16 MiB; size 0 is refused)
  tree A   literal/length symbols, 9-bit nodes: u16 LE n, the table takes (n + 1) * 4 bytes counting
           those two bytes; the nodes follow as a bit string
  tree B   distance-bit-count symbols, 5-bit nodes: u8 n, (n + 1) * 4 bytes counting that byte
  stream   Huffman codes, then the stream is zero-padded to a multiple of 4 bytes
  bits     everywhere MSB-first within each byte

Tree tables (w = node width): node 1 is the root, node 0 does not exist. An inner node holds
  bit w-1 = its left child is a leaf, bit w-2 = its right child is a leaf, low w-2 bits = offset;
its children are nodes (i & ~1) + 2 * offset + 2 (bit 0 -> left) and the one after (bit 1 -> right).
A leaf node's value is the symbol. Offsets are at most 127 (tree A) / 7 (tree B) pairs ahead.

Symbols: tree A value < 0x100 is a literal byte; otherwise a copy of (value - 0x100 + 3) bytes
(3..258) follows, with tree B giving n: distance d = n for n < 2, else (1 << (n-1)) | next n-1 bits;
the copy starts d + 1 bytes back (byte by byte, so it may overlap what it writes).

compress() writes a valid stream (greedy hash-chain LZ77, Huffman trees laid out earliest-deadline
first). It is not Nintendo's encoder, so the bytes differ from the originals; decompress(compress(x)) == x.
decompress() looks codes up FAST_BITS bits at a time (longer codes fall back to one bit at a time).

  python -I tools/lh.py d <in.lh> <out>       decompress
  python -I tools/lh.py c <in> <out.lh>       compress
  python -I tools/lh.py selftest <in.lh> ...  decompress, recompress, decompress again -> must match
"""
from __future__ import annotations

import heapq
import struct
import sys
from pathlib import Path

MAGIC = 0x40
A_BITS, B_BITS = 9, 5
MIN_LEN, MAX_LEN = 3, 0xFF + 3
MAX_DBITS = 15          # largest distance-bit count written (= the originals' largest: 32 KiB window)


class LHError(ValueError):
    pass


# ---------------------------------------------------------------- decode
class _Bits:
    __slots__ = ("d", "p", "buf", "n")

    def __init__(self, d: bytes, p: int):
        self.d, self.p, self.buf, self.n = d, p, 0, 0

    def bit(self) -> int:
        if self.n == 0:
            if self.p >= len(self.d):
                raise LHError("stream ends early")
            self.buf = self.d[self.p]
            self.p += 1
            self.n = 8
        self.n -= 1
        return (self.buf >> self.n) & 1

    def read(self, k: int) -> int:
        v = 0
        for _ in range(k):
            v = (v << 1) | self.bit()
        return v


def _read_table(d: bytes, pos: int, w: int, size_bytes: int):
    if pos + size_bytes > len(d):
        raise LHError("tree table past end of data")
    n =struct.unpack_from("<H", d, pos)[0] if size_bytes == 2 else d[pos]
    end = pos + (n + 1) * 4
    if end > len(d):
        raise LHError("tree table past end of data")
    br = _Bits(d, pos + size_bytes)
    tab = [0]
    nbits = (end - pos - size_bytes) * 8
    for _ in range(nbits // w):
        tab.append(br.read(w))
    return tab, end


def _decoder(tab: list, w: int) -> dict:
    """{(code length, code): symbol} from a tree table"""
    lf, rf, om = 1 << (w - 1), 1 << (w - 2), (1 << (w - 2)) - 1
    out = {}
    stack = [(1, 0, 0)]
    seen = 0
    while stack:
        i, ln, code = stack.pop()
        node = tab[i]
        seen += 1
        if seen > 4096 or ln > 64:
            raise LHError("bad tree")
        base = (i & ~1) + ((node & om) << 1) + 2
        for b, flag in ((0, lf), (1, rf)):
            c = base + b
            if c >= len(tab):
                raise LHError("tree child out of table")
            if node & flag:
                out[(ln + 1, (code << 1) | b)] = tab[c]
            else:
                stack.append((c, ln + 1, (code << 1) | b))
    return out


def _sym(br: _Bits, codes: dict) -> int:
    ln = code = 0
    while True:
        code = (code << 1) | br.bit()
        ln += 1
        s = codes.get((ln, code))
        if s is not None:
            return s
        if ln > 64:
            raise LHError("no such code")


def plain_size(raw: bytes) -> int:
    if len(raw) < 8 or raw[0] != MAGIC:
        raise LHError("not LH")
    return struct.unpack_from("<I", raw, 0)[0] >> 8


FAST_BITS = 14         # decode table width; longer codes fall back to the bit-by-bit lookup


def _fast_table(codes: dict, k: int) -> list:
    """codes {(length, code): symbol} -> list of 1 << k entries, entry = symbol << 6 | length for every
    k-bit window that starts with a code of length <= k, 0 where the code is longer"""
    tab = [0] * (1 << k)
    for (ln, code), s in codes.items():
        if ln <= k:
            lo = code << (k - ln)
            e = s << 6 | ln
            for j in range(lo, lo + (1 << (k - ln))):
                tab[j] = e
    return tab


def decompress(raw: bytes) -> bytes:
    size = plain_size(raw)
    if size == 0:
        raise LHError("size 0 (extended header) not supported")
    ta, p = _read_table(raw, 4, A_BITS, 2)
    tb, p = _read_table(raw, p, B_BITS, 1)
    ca, cb = _decoder(ta, A_BITS), _decoder(tb, B_BITS)
    ka = min(FAST_BITS, max(ln for ln, _ in ca))
    kb = min(FAST_BITS, max(ln for ln, _ in cb))
    fa, fb = _fast_table(ca, ka), _fast_table(cb, kb)
    ma, mb = (1 << ka) - 1, (1 << kb) - 1
    d = raw + bytes(16)                     # peeks may run a little past the end; checked below
    end = len(raw) * 8
    pos = p * 8
    frombytes = int.from_bytes

    def slow(pos: int, codes: dict):
        ln = code = 0
        while True:
            if pos >= end:
                raise LHError("stream ends early")
            code = (code << 1) | ((raw[pos >> 3] >> (7 - (pos & 7))) & 1)
            pos += 1
            ln += 1
            s = codes.get((ln, code))
            if s is not None:
                return s, pos
            if ln > 64:
                raise LHError("no such code")

    out = bytearray()
    olen = 0
    while olen < size:
        q = pos >> 3
        v = frombytes(d[q:q + 8], "big")    # 64 bits: enough for a code plus the distance and its bits
        sh = 64 - (pos & 7)
        e = fa[(v >> (sh - ka)) & ma]
        if e:
            s = e >> 6
            pos += e & 63
        else:
            s, pos = slow(pos, ca)
        if s < 0x100:
            out.append(s)
            olen += 1
            if pos > end:
                raise LHError("stream ends early")
            continue
        ln = s - 0x100 + MIN_LEN
        used = pos - (q << 3)
        if used + kb <= 64:
            e = fb[(v >> (64 - used - kb)) & mb]
        else:
            e = 0
        if e:
            n = e >> 6
            pos += e & 63
        else:
            n, pos = slow(pos, cb)
        if n < 2:
            dist = n
        else:
            k = n - 1
            q2 = pos >> 3
            w = frombytes(d[q2:q2 + 8], "big")
            dist = (1 << k) | ((w >> (64 - (pos & 7) - k)) & ((1 << k) - 1))
            pos += k
        if pos > end:
            raise LHError("stream ends early")
        src = olen - dist - 1
        if src < 0:
            raise LHError("copy before start")
        if src + ln <= olen:
            out += out[src:src + ln]
        else:
            for j in range(ln):
                out.append(out[src + j])
        olen += ln
    if olen != size:
        raise LHError("copy runs past the plain size")
    return bytes(out)


def looks_like(raw: bytes) -> bool:
    """cheap check before trying decompress (header + table sizes plausible)"""
    if len(raw) < 16 or raw[0] != MAGIC or len(raw) % 4:
        return False
    size = struct.unpack_from("<I", raw, 0)[0] >> 8
    na = struct.unpack_from("<H", raw, 4)[0]
    ea = 4 + (na + 1) * 4
    return size > 0 and 8 <= (na + 1) * 4 <= 1160 and ea < len(raw) and (raw[ea] + 1) * 4 <= 44


# ---------------------------------------------------------------- encode
def _lz(data: bytes, window: int, chain: int = 24):
    """greedy LZ77 -> list of int (literal) / (length, distance-1).
    prev[i] = the previous position with the same 3 bytes; every position is looked at in order, so
    this chain is the same as one built while scanning, and it can be built in one pass first."""
    n = len(data)
    prev = [-1] * n
    last: dict = {}
    get = last.get
    for j in range(n - 2):
        k = data[j:j + 3]
        prev[j] = get(k, -1)
        last[k] = j
    toks = []
    append = toks.append
    i = 0
    maxd = window
    while i < n:
        best_l, best_d = 0, 0
        if i + MIN_LEN <= n:
            c = prev[i]
            tries = chain
            maxl = min(MAX_LEN, n - i)
            while c >= 0 and tries and i - c <= maxd:
                tries -= 1
                if data[c + best_l] == data[i + best_l] if best_l < maxl else False:
                    ln = 0
                    while ln + 32 <= maxl and data[c + ln:c + ln + 32] == data[i + ln:i + ln + 32]:
                        ln += 32
                    while ln < maxl and data[c + ln] == data[i + ln]:
                        ln += 1
                    if ln > best_l:
                        best_l, best_d = ln, i - c
                        if ln == maxl:
                            break
                c = prev[c]
        if best_l >= MIN_LEN:
            append((best_l, best_d - 1))
            i += best_l
        else:
            append(data[i])
            i += 1
    return toks


def _huff_tree(freq: dict):
    """Huffman tree from {symbol: count}: leaf = int, inner = (left, right)"""
    items = [(f, k, s) for k, (s, f) in enumerate(sorted(freq.items())) if f]
    if len(items) == 1:  # a tree needs two leaves; add an unused one
        s = items[0][2]
        items.append((0, 1 << 20, 0 if s else 1))
    heapq.heapify(items)
    seq = 1 << 21
    while len(items) > 1:
        f1, _, a = heapq.heappop(items)
        f2, _, b = heapq.heappop(items)
        heapq.heappush(items, (f1 + f2, seq, (a, b)))
        seq += 1
    return items[0][2]


def _chain_tree(freq: dict):
    """fallback: a comb (every inner node has a leaf on the left); always fits any offset width"""
    syms = sorted((s for s in freq if freq[s]), key=lambda s: -freq[s]) or [0]
    if len(syms) == 1:
        syms.append(0 if syms[0] else 1)
    t = syms[-1]
    for s in reversed(syms[:-1]):
        t = (s, t)
    return t


def _layout(tree, w: int):
    """tree -> table (index 0 unused) with each inner node's children within the offset range,
    or None if earliest-deadline-first placement does not fit"""
    maxoff = (1 << (w - 2)) - 1
    lf, rf = 1 << (w - 1), 1 << (w - 2)
    tab = [0, None]
    heap = [((1 >> 1) + 1 + maxoff, 1, 0, tree)]
    seq = 1
    k = 1
    while heap:
        dl, idx, _, node = heapq.heappop(heap)
        if k > dl:
            return None
        left, right = node
        tab += [None, None]
        v = k - (idx >> 1) - 1
        for c, child, flag in ((2 * k, left, lf), (2 * k + 1, right, rf)):
            if isinstance(child, tuple):
                heapq.heappush(heap, (k + 1 + maxoff, c, seq, child))
                seq += 1
            else:
                tab[c] = child
                v |= flag
        tab[idx] = v
        k += 1
    return tab


def _codes(tree) -> dict:
    out = {}
    stack = [(tree, 0, 0)]
    while stack:
        node, ln, code = stack.pop()
        if isinstance(node, tuple):
            stack.append((node[0], ln + 1, code << 1))
            stack.append((node[1], ln + 1, (code << 1) | 1))
        else:
            out[node] = (ln, code)
    return out


class _BitWriter:
    def __init__(self):
        self.out = bytearray()
        self.acc = 0
        self.n = 0

    def write(self, v: int, k: int):
        self.acc = (self.acc << k) | v
        self.n += k
        while self.n >= 8:
            self.n -= 8
            self.out.append((self.acc >> self.n) & 0xFF)
        self.acc &= (1 << self.n) - 1

    def flush(self) -> bytes:
        if self.n:
            self.out.append((self.acc << (8 - self.n)) & 0xFF)
            self.acc = self.n = 0
        return bytes(self.out)


def _tree_bytes(tree, freq, w: int, size_bytes: int):
    tab = _layout(tree, w)
    if tab is None:
        tree = _chain_tree(freq)
        tab = _layout(tree, w)
    bw = _BitWriter()
    for v in tab[1:]:
        bw.write(v, w)
    body = bw.flush()
    total = -(-(size_bytes + len(body)) // 4) * 4
    n = total // 4 - 1
    if n >= (1 << (8 * size_bytes)):
        raise LHError("tree table too large")
    head = struct.pack("<H", n) if size_bytes == 2 else bytes([n])
    return head + body + bytes(total - size_bytes - len(body)), tree


def compress(data: bytes) -> bytes:
    if not 0 < len(data) < (1 << 24):
        raise LHError("plain size must be 1 .. 16 MiB - 1")
    toks = _lz(data, (1 << MAX_DBITS) - 1)
    fa: dict = {}
    fb: dict = {}
    for t in toks:
        if isinstance(t, int):
            fa[t] = fa.get(t, 0) + 1
        else:
            s = t[0] - MIN_LEN + 0x100
            fa[s] = fa.get(s, 0) + 1
            nb = t[1].bit_length()
            fb[nb] = fb.get(nb, 0) + 1
    if not fb:
        fb[0] = 1
    ta, tree_a = _tree_bytes(_huff_tree(fa), fa, A_BITS, 2)
    tb, tree_b = _tree_bytes(_huff_tree(fb), fb, B_BITS, 1)
    ca, cb = _codes(tree_a), _codes(tree_b)
    lit = [None] * 0x100
    for sym, (ln, code) in ca.items():
        if sym < 0x100:
            lit[sym] = (code, ln)
    # one (bits, count) per match length and distance-bit count, written as a single field
    mlen = {sym - 0x100 + MIN_LEN: (code, ln) for sym, (ln, code) in ca.items() if sym >= 0x100}
    bw = _BitWriter()
    out_b = bw.out
    acc = nacc = 0
    for t in toks:
        if t.__class__ is int:
            v, k = lit[t]
        else:
            v, k = mlen[t[0]]
            d = t[1]
            nb = d.bit_length()
            bl, bc = cb[nb]
            v = (v << bl) | bc
            k += bl
            if nb >= 2:
                v = (v << (nb - 1)) | (d & ((1 << (nb - 1)) - 1))
                k += nb - 1
        acc = (acc << k) | v
        nacc += k
        while nacc >= 8:
            nacc -= 8
            out_b.append((acc >> nacc) & 0xFF)
        acc &= (1 << nacc) - 1
    bw.acc, bw.n = acc, nacc
    body = bw.flush()
    out = struct.pack("<I", MAGIC | len(data) << 8) + ta + tb + body
    return out + bytes(-len(out) % 4)


def main(argv=None) -> int:
    a = argv if argv is not None else sys.argv[1:]
    if len(a) == 3 and a[0] in ("d", "c"):
        src = Path(a[1]).read_bytes()
        Path(a[2]).write_bytes(decompress(src) if a[0] == "d" else compress(src))
        return 0
    if len(a) >= 2 and a[0] == "selftest":
        bad = 0
        for p in a[1:]:
            raw = Path(p).read_bytes()
            plain = decompress(raw)
            again = compress(plain)
            ok = decompress(again) == plain
            print(f"{Path(p).name}: {len(raw)} -> plain {len(plain)} ({plain[:4]!r}) -> recompressed "
                  f"{len(again)}, round trip {'ok' if ok else 'FAILED'}, bytes "
                  f"{'identical' if again == raw else 'differ (other encoder)'}")
            bad += not ok
        return 1 if bad else 0
    print(__doc__)
    return 2


if __name__ == "__main__":
    raise SystemExit(main())
