"""Read and rewrite files nested inside Wii U archives, keeping everything else byte for byte.

A path into a file is a list: ["timg/Logo_JP^l.bflim"] inside a SARC, or for a file in a file
["layouts/bodies/Boot.arc", "timg/Logo_JP^l.bflim"] (each element names a member of the archive the
previous element produced). Wrappers are detected from the bytes and peeled automatically:

  Yaz0 (.szs)             rewritten with oead.yaz0, the header's data alignment kept; a Yaz0 nested inside
                          another file with the console engine's encoder (kpkg_wrap.yaz0_compress_kp), so
                          that the package can rebuild it on the console (docs/package-format.md, KDF2)
  LH (Nintendo TVii *.arc.lh, type byte 0x40)   tools/lh.py (recompressed by our encoder: valid
                          stream, same limits as the originals, bytes differ from Nintendo's)
  zlib (.zlb .z, bfma *.arc), 4-byte BE size + zlib (.cmp .zlb)   recompressed, header form kept
  OMA (NWF web app initial.oma / preload.oma)   zlib stream, zero padding, u32 LE compressed size,
                          u32 LE plain size (these 8 bytes end on a 0x40 boundary), then a 0x40-byte
                          footer (u32 LE footer offset at +0x34, 0x2000 at +0x38, u32 LE directory
                          offset at +0x3C, rest zero). Inside: files + a directory (u32 BE count, then
                          [name length, name offset, data offset, size] u32 BE each, then names)
                          at the footer's +0x3C offset. A member of another size moves the later members and the directory (oma_repack).
  SARC (.pack .arc .sarc .bfma)   a member of the same size is overwritten in place; otherwise
                          build_pack.repack (original table order and alignment)
  SA01 (Mii Studio .sgarc)   a member of another size: sa01_repack (order and 0x2000 alignment kept)
  FRES (BFRES v3 model, e.g. ConfigTvCap_<R>.szs/gsys.bfres)   a member is a texture name; get returns
                          the FTEX header + level-0 image data (texture.ftex_blob), put writes the image
                          data back in place (header must be unchanged, same length)

  python -I tools/container.py ls <file> [member ...]        list members at that depth
  python -I tools/container.py get <file> <member> ... --out <file>
  python -I tools/container.py selftest <file> [member ...]   rewrite unchanged -> must be identical
"""
from __future__ import annotations

import argparse
import struct
import sys
import zlib
from pathlib import Path

try:
    import oead  # Yaz0 only; SARC/SA01/OMA/FRES/LH/zlib are read and written without it
except ImportError:  # pragma: no cover
    oead = None

sys.path.insert(0, str(Path(__file__).resolve().parent))
from build_pack import repack  # noqa: E402
import kpkg_wrap  # noqa: E402
import lh  # noqa: E402
import texture  # noqa: E402

ZLIB2 = (b"\x9c", b"\xda", b"\x01", b"\x5e")


def require_oead() -> None:
    """command-line entry points call this first: without oead a Yaz0 archive cannot be opened, and
    apps' archive walk would skip it without a word (tests import this module without oead)"""
    if oead is None:
        raise SystemExit("oead 필요 (pip install -r requirements.txt)")


# ---------------------------------------------------------------- wrappers
def _is_zlib(b: bytes) -> bool:
    return b[:1] == b"\x78" and b[1:2] in ZLIB2


def _oma_footer(raw: bytes):
    if not _is_zlib(raw) or len(raw) < 0x80 or len(raw) % 0x40:
        return None
    foff = struct.unpack_from("<I", raw, len(raw) - 0x40 + 0x34)[0]
    if foff != len(raw) - 0x40:
        return None
    comp, plain = struct.unpack_from("<II", raw, foff - 8)
    if 0 < comp <= foff - 8 and foff - 8 - comp < 0x40:
        return comp, plain
    return None


def unwrap(raw: bytes):
    """-> (kind, inner bytes, info) or None"""
    if lh.looks_like(raw):
        try:
            return "lh", lh.decompress(raw), None
        except (lh.LHError, IndexError, KeyError):
            pass
    if raw[:4] == b"Yaz0":
        return "yaz0", bytes(oead.yaz0.decompress(raw)), struct.unpack(">I", raw[8:12])[0]
    f = _oma_footer(raw)
    if f:
        inner = zlib.decompress(raw[:f[0]])
        if len(inner) != f[1]:
            raise ValueError("OMA plain size mismatch")
        return "oma", inner, None
    if _is_zlib(raw):
        d = zlib.decompressobj()
        inner = d.decompress(raw)
        return "zlib", inner, d.unused_data
    if len(raw) > 8 and _is_zlib(raw[4:]):
        d = zlib.decompressobj()
        inner = d.decompress(raw[4:])
        if struct.unpack(">I", raw[:4])[0] == len(inner):
            return "szlib", inner, d.unused_data
    return None


def rewrap(kind: str, orig: bytes, inner: bytes, info, nested: bool = False) -> bytes:
    """nested: the wrapped bytes sit inside another file (a member), not a whole file of their own"""
    if kind == "yaz0":
        if nested:
            return kpkg_wrap.yaz0_compress_kp(inner, info)
        return bytes(oead.yaz0.compress(inner, data_alignment=info))
    if kind == "lh":
        return lh.compress(inner)
    if kind == "zlib":
        return zlib.compress(inner, 6) + info
    if kind == "szlib":
        return struct.pack(">I", len(inner)) + zlib.compress(inner, 6) + info
    if kind == "oma":
        comp = zlib.compress(inner, 6)
        pad = -(len(comp) + 8) % 0x40
        ft = bytearray(orig[-0x40:])
        struct.pack_into("<I", ft, 0x34, len(comp) + pad + 8)
        if isinstance(info, int):  # directory moved (oma_repack)
            struct.pack_into("<I", ft, 0x3C, info)
        return comp + bytes(pad) + struct.pack("<II", len(comp), len(inner)) + bytes(ft)
    raise ValueError(kind)


# ---------------------------------------------------------------- archives
def oma_dir(inner: bytes, orig_wrapped: bytes):
    doff = struct.unpack_from("<I", orig_wrapped[-0x40:], 0x3C)[0]
    n = struct.unpack_from(">I", inner, doff)[0]
    names = doff + 4 + 16 * n
    out = {}
    for i in range(n):
        ln, no, off, size = struct.unpack_from(">IIII", inner, doff + 4 + 16 * i)
        out[inner[names + no:names + no + ln].rstrip(b"\0").decode("utf-8")] = (off, size)
    return out


def sarc_members(raw: bytes):
    """name -> (absolute offset, size)"""
    be = raw[6:8] == b"\xfe\xff"
    e = ">" if be else "<"
    data_start = struct.unpack_from(e + "I", raw, 0x0C)[0]
    node_count = struct.unpack_from(e + "H", raw, 0x14 + 6)[0]
    nodes = 0x14 + 0x0C
    names_off = nodes + node_count * 0x10 + 8
    out = {}
    for i in range(node_count):
        h, attr, beg, end = struct.unpack_from(e + "IIII", raw, nodes + i * 0x10)
        if attr & 0x01000000:
            p = names_off + (attr & 0xFFFF) * 4
            name = raw[p:raw.index(b"\0", p)].decode("utf-8")
        else:
            name = f"#{h:08x}"
        out[name] = (data_start + beg, end - beg)
    return out


def sa01_members(d: bytes):
    n, align = struct.unpack(">II", d[4:12])
    offs = struct.unpack(f">{n}I", d[12:12 + 4 * n])
    sizes = struct.unpack(f">{n}I", d[12 + 4 * n:12 + 8 * n])
    p = 12 + 8 * n
    out = {}
    for i in range(n):
        e = d.index(b"\0", p)
        out[d[p:e].decode("utf-8", "replace")] = (align + offs[i], sizes[i])
        p = e
        while p < len(d) and d[p] in (0, 0x30):
            p += 1
    return out


def _align(x: int, a: int) -> int:
    return (x + a - 1) // a * a


def _own_align(off: int, cap: int = 0x2000) -> int:
    """alignment a member was placed with: the largest power of two (<= cap) dividing its offset"""
    a = cap
    while a > 1 and off % a:
        a //= 2
    return a


def _pad(n: int, fill: bytes) -> bytes:
    return fill * n


def sa01_repack(d: bytes, repl: dict) -> bytes:
    """SA01 with members replaced by new sizes: same order, each member at the next multiple of its
    original alignment (0x2000 in Mii Studio), padding '0' like the original (an unchanged repack is identical)"""
    n, base = struct.unpack(">II", d[4:12])
    o_offs = struct.unpack(f">{n}I", d[12:12 + 4 * n])
    o_sizes = struct.unpack(f">{n}I", d[12 + 4 * n:12 + 8 * n])
    fill = d[base + o_offs[0] + o_sizes[0]:base + o_offs[0] + o_sizes[0] + 1] or b"0"
    names = list(sa01_members(d))
    offs, sizes, body = [], [], bytearray()
    for i, name in enumerate(names):
        data = repl.get(name, d[base + o_offs[i]:base + o_offs[i] + o_sizes[i]])
        body += _pad(_align(len(body), _own_align(o_offs[i])) - len(body), fill)
        offs.append(len(body))
        sizes.append(len(data))
        body += data
    old_end = max(o + z for o, z in zip(o_offs, o_sizes))
    body += _pad(_align(len(body), _own_align(len(d) - base)) - len(body) if len(d) - base > old_end else 0, fill)
    head = bytearray(d[:base])
    struct.pack_into(f">{n}I", head, 12, *offs)
    struct.pack_into(f">{n}I", head, 12 + 4 * n, *sizes)
    return bytes(head + body)


def oma_repack(inner: bytes, orig_wrapped: bytes, repl: dict) -> tuple[bytes, int]:
    """OMA payload with members replaced by new sizes -> (inner, directory offset): members in their
    original order, each at the next multiple of its original alignment, then the directory likewise"""
    doff = struct.unpack_from("<I", orig_wrapped[-0x40:], 0x3C)[0]
    n = struct.unpack_from(">I", inner, doff)[0]
    ents = [list(struct.unpack_from(">IIII", inner, doff + 4 + 16 * i)) for i in range(n)]
    names = list(oma_dir(inner, orig_wrapped))
    body = bytearray()
    for i in sorted(range(n), key=lambda i: ents[i][2]):
        off, size = ents[i][2], ents[i][3]
        data = repl.get(names[i], inner[off:off + size])
        body += bytes(_align(len(body), _own_align(off)) - len(body))
        ents[i][2], ents[i][3] = len(body), len(data)
        body += data
    body += bytes(_align(len(body), _own_align(doff)) - len(body))
    new_doff = len(body)
    dirb = bytearray(inner[doff:])
    for i, e in enumerate(ents):
        struct.pack_into(">IIII", dirb, 4 + 16 * i, *e)
    return bytes(body + dirb), new_doff


def fres_members(d: bytes):
    """texture name -> (header offset, data offset, data size)"""
    return texture.fres_textures(d)


def _archive(data: bytes, wrapped: bytes, kind: str | None):
    if kind == "oma":
        return "oma", oma_dir(data, wrapped)
    if data[:4] == b"FRES":
        return "fres", fres_members(data)
    if data[:4] == b"SARC":
        return "sarc", sarc_members(data)
    if data[:4] == b"SA01":
        return "sa01", sa01_members(data)
    raise ValueError(f"not an archive (magic {data[:4]!r})")


def members(raw: bytes) -> dict:
    w = unwrap(raw)
    data, kind = (w[1], w[0]) if w else (raw, None)
    return _archive(data, raw, kind)[1]


def get(raw: bytes, chain: list[str]) -> bytes:
    for name in chain:
        w = unwrap(raw)
        data, kind = (w[1], w[0]) if w else (raw, None)
        _, mem = _archive(data, raw, kind)
        if name not in mem:
            raise KeyError(f"{name} not in archive ({len(mem)} members)")
        if data[:4] == b"FRES":
            hpos, dpos, size = mem[name]
            raw = data[hpos:hpos + texture.FTEX_HDR] + data[dpos:dpos + size]
            continue
        off, size = mem[name]
        raw = data[off:off + size]
    return raw


def _resize(akind: str, data: bytes, wrapped: bytes, repl: dict):
    """archive payload with members of new sizes -> (payload, rewrap info override or None)"""
    if akind == "sarc":
        return repack(data, repl), None
    if akind == "sa01":
        return sa01_repack(data, repl), None
    if akind == "oma":
        return oma_repack(data, wrapped, repl)
    raise ValueError(f"{akind}: {sorted(repl)} changed size (only same-size replacement)")


def put(raw: bytes, chain: list[str], new: bytes, _nested: bool = False) -> bytes:
    """raw with the member at `chain` replaced by `new` (recursively re-wrapped)"""
    if not chain:
        return new
    w = unwrap(raw)
    data, kind = (w[1], w[0]) if w else (raw, None)
    akind, mem = _archive(data, raw, kind)
    if akind == "fres":
        if chain[1:]:
            raise ValueError("a BFRES texture has no members")
        hpos, dpos, size = mem[chain[0]]
        hdr = data[hpos:hpos + texture.FTEX_HDR]
        if new[:texture.FTEX_HDR] != hdr or len(new) != texture.FTEX_HDR + size:
            raise ValueError(f"fres: {chain[0]}: header or length changed (only the image data may change)")
        if new[texture.FTEX_HDR:] == data[dpos:dpos + size]:
            return raw
        data = data[:dpos] + new[texture.FTEX_HDR:] + data[dpos + size:]
        return rewrap(kind, raw, data, w[2], _nested) if w else data
    off, size = mem[chain[0]]
    child = put(data[off:off + size], chain[1:], new, True)
    if child == data[off:off + size]:
        return raw
    if len(child) == size:
        data = data[:off] + child + data[off + size:]
    else:
        data, info = _resize(akind, data, raw, {chain[0]: child})
        if info is not None:
            return rewrap(kind, raw, data, info, _nested)
    return rewrap(kind, raw, data, w[2], _nested) if w else data


def put_many(raw: bytes, items: list[tuple[list[str], bytes]], _nested: bool = False) -> bytes:
    """raw with several members replaced; each archive level is unwrapped and re-wrapped once
    (a Yaz0 BFRES of ~100 MB is recompressed once, not once per texture)"""
    if not items:
        return raw
    if any(not c for c, _ in items):
        if len(items) != 1:
            raise ValueError("whole-file replacement mixed with member replacement")
        return items[0][1]
    w = unwrap(raw)
    data, kind = (w[1], w[0]) if w else (raw, None)
    akind, mem = _archive(data, raw, kind)
    groups: dict[str, list] = {}
    for chain, new in items:
        groups.setdefault(chain[0], []).append((chain[1:], new))
    changed = False
    if akind == "fres":
        buf = bytearray(data)
        for name, sub in groups.items():
            if len(sub) != 1 or sub[0][0]:
                raise ValueError(f"fres: {name}: one whole-texture replacement expected")
            new = sub[0][1]
            hpos, dpos, size = mem[name]
            if new[:texture.FTEX_HDR] != data[hpos:hpos + texture.FTEX_HDR] or len(new) != texture.FTEX_HDR + size:
                raise ValueError(f"fres: {name}: header or length changed (only the image data may change)")
            if new[texture.FTEX_HDR:] != data[dpos:dpos + size]:
                buf[dpos:dpos + size] = new[texture.FTEX_HDR:]
                changed = True
        data = bytes(buf)
    else:
        repl = {}
        for name, sub in groups.items():
            off, size = mem[name]
            old = data[off:off + size]
            child = put_many(old, sub, True)
            if child != old:
                repl[name] = child
        for name, child in list(repl.items()):
            off, size = mem[name]
            if len(child) == size:
                data = data[:off] + child + data[off + size:]
                del repl[name]
        info = None
        if repl:
            data, info = _resize(akind, data, raw, repl)
        changed = data != (w[1] if w else raw)
        if changed and info is not None:
            return rewrap(kind, raw, data, info, _nested)
    if not changed:
        return raw
    return rewrap(kind, raw, data, w[2], _nested) if w else data


def main() -> int:
    require_oead()
    sys.stdout.reconfigure(encoding="utf-8")
    ap = argparse.ArgumentParser()
    ap.add_argument("cmd", choices=["ls", "get", "selftest"])
    ap.add_argument("file", type=Path)
    ap.add_argument("chain", nargs="*")
    ap.add_argument("--out", type=Path)
    a = ap.parse_args()
    raw = a.file.read_bytes()
    if a.cmd == "ls":
        for name, v in members(get(raw, a.chain)).items():
            print(f"{v[-2]:#010x} {v[-1]:>9}  {name}")
    elif a.cmd == "get":
        a.out.write_bytes(get(raw, a.chain))
    else:
        inner = get(raw, a.chain)
        again = put(raw, a.chain, inner)
        print("unchanged rewrite identical:", again == raw)
        # force a real rewrite (one byte flipped and restored) to test the wrappers
        if a.chain:
            flipped = bytes([inner[0] ^ 0xFF]) + inner[1:]
            back = put(put(raw, a.chain, flipped), a.chain, inner)
            print("rewrite via wrappers -> member identical:", get(back, a.chain) == inner,
                  f"| length {len(raw)} -> {len(back)} | whole file identical:", back == raw)
            for name in members(raw) if not a.chain[1:] else []:
                if name != a.chain[0] and get(back, [name]) != get(raw, [name]):
                    print("  OTHER MEMBER CHANGED:", name)
    return 0


if __name__ == "__main__":
    sys.exit(main())
