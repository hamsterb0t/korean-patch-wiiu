"""Wii U GX2 texture decode/encode (BFLIM / GTX / FTEX surfaces, uncompressed TGA) — independent
implementation (written for this project from the public GX2/AddrLib address formulas; no code or
data from other Korean patches). Deswizzle follows the R6xx/R7xx AddrLib formulas (2 pipes, 4 banks,
256-byte pipe interleave) for tile modes 1 (linear aligned), 2 (1D thin1) and 4 (2D thin1).

decode_flim(bytes) -> (PIL.Image, info dict)
encode_flim_like(orig_bflim, PIL.Image) -> bytes   same size/format/tile mode/swizzle/length as orig;
    4x4 blocks whose pixels did not change keep the original compressed bytes
decode_tga(bytes) / encode_tga_like(orig_tga, PIL.Image)   uncompressed 24/32-bit TGA, header kept
decode_ftex(blob) / encode_ftex_like(orig_blob, PIL.Image)   a BFRES texture as handed out by
    container.py (FTEX header + level-0 data): same header, format, size, tile mode, swizzle, pitch
decode_gtx(bytes) / encode_gtx_like(orig_gfd, PIL.Image)   GFD 'Gfx2' files (.gtx, TVii week_*.gfx):
    first surface, same header/length, only the level-0 image data changes
decode_surface(fmt, w, h, tilemode, swizzle, data) -> PIL.Image

  python -I tools/texture.py decode <file.bflim|.tga> <out.png>
  python -I tools/texture.py selftest <file.bflim> ...   (decode -> encode -> decode round trip)
"""
from __future__ import annotations

import hashlib
import struct

from PIL import Image

# ---------------------------------------------------------------- formats
# GX2 surface format (low 6 bits) -> (bits per element, block dim, kind)
GX2 = {
    0x01: (8, 1, "R8"), 0x02: (8, 1, "R4G4"), 0x07: (16, 1, "R8G8"), 0x08: (16, 1, "R5G6B5"),
    0x0A: (16, 1, "R5G5B5A1"), 0x0B: (16, 1, "R4G4B4A4"), 0x19: (32, 1, "R10G10B10A2"),
    0x1A: (32, 1, "R8G8B8A8"), 0x31: (64, 4, "BC1"), 0x32: (128, 4, "BC2"), 0x33: (128, 4, "BC3"),
    0x34: (64, 4, "BC4"), 0x35: (128, 4, "BC5"),
}
# FLIM (Wii U) format -> (gx2 format, how to map channels)
FLIM = {
    0x00: (0x01, "L"), 0x01: (0x01, "A"), 0x02: (0x02, "LA4"), 0x03: (0x07, "LA"), 0x04: (0x07, "HILO"),
    0x05: (0x08, "RGB"), 0x06: (0x1A, "RGBX"), 0x07: (0x0A, "RGBA"), 0x08: (0x0B, "RGBA"),
    0x09: (0x1A, "RGBA"), 0x0C: (0x31, "RGBA"), 0x0D: (0x32, "RGBA"), 0x0E: (0x33, "RGBA"),
    0x0F: (0x34, "L"), 0x10: (0x34, "A"), 0x11: (0x35, "LA"), 0x12: (0x01, "L"), 0x13: (0x01, "A"),
    0x14: (0x1A, "RGBA"), 0x15: (0x31, "RGBA"), 0x16: (0x32, "RGBA"), 0x17: (0x33, "RGBA"),
    0x18: (0x19, "RGBA"),
}
FLIM_NAMES = {0: "L8", 1: "A8", 2: "LA4", 3: "LA8", 4: "HILO8", 5: "RGB565", 6: "RGBX8", 7: "RGB5A1",
              8: "RGBA4", 9: "RGBA8", 0xA: "ETC1", 0xB: "ETC1A4", 0xC: "BC1", 0xD: "BC2", 0xE: "BC3",
              0xF: "BC4L", 0x10: "BC4A", 0x11: "BC5", 0x12: "L4", 0x13: "A4", 0x14: "RGBA8_SRGB",
              0x15: "BC1_SRGB", 0x16: "BC2_SRGB", 0x17: "BC3_SRGB", 0x18: "RGB10A2", 0x19: "RGB565_IND"}


# ---------------------------------------------------------------- addrlib
def _pixel_index(x, y, bpp):
    if bpp == 8:
        b = (x & 1, (x >> 1) & 1, (x >> 2) & 1, (y >> 1) & 1, y & 1, (y >> 2) & 1)
    elif bpp == 16:
        b = (x & 1, (x >> 1) & 1, (x >> 2) & 1, y & 1, (y >> 1) & 1, (y >> 2) & 1)
    elif bpp in (32, 96):
        b = (x & 1, (x >> 1) & 1, y & 1, (x >> 2) & 1, (y >> 1) & 1, (y >> 2) & 1)
    elif bpp == 64:
        b = (x & 1, y & 1, (x >> 1) & 1, (x >> 2) & 1, (y >> 1) & 1, (y >> 2) & 1)
    elif bpp == 128:
        b = (y & 1, x & 1, (x >> 1) & 1, (x >> 2) & 1, (y >> 1) & 1, (y >> 2) & 1)
    else:
        b = (x & 1, (x >> 1) & 1, y & 1, (x >> 2) & 1, (y >> 1) & 1, (y >> 2) & 1)
    return b[0] | b[1] << 1 | b[2] << 2 | b[3] << 3 | b[4] << 4 | b[5] << 5


def _addr_micro(x, y, bpp, pitch):
    micro_bytes = 64 * bpp // 8
    off = micro_bytes * ((x >> 3) + (y >> 3) * (pitch >> 3))
    return off + (bpp * _pixel_index(x, y, bpp) >> 3)


def _addr_macro(x, y, bpp, pitch, swizzle):
    pixel_off = (bpp * _pixel_index(x, y, bpp)) >> 3
    pipe = ((y >> 3) ^ (x >> 3)) & 1
    bank = (((y >> 5) ^ (x >> 3)) & 1) | (((y >> 4) ^ (x >> 4)) & 1) << 1
    bp = pipe + 2 * bank
    pipe_sw = (swizzle >> 8) & 1
    bank_sw = (swizzle >> 9) & 3
    bp ^= pipe_sw + 2 * bank_sw
    bp %= 8
    pipe = bp % 2
    bank = bp // 2
    mt_bytes = bpp * 16 * 32 // 8
    mt_off = ((x // 32) + (pitch // 32) * (y // 16)) * mt_bytes
    total = pixel_off + (mt_off >> 3)
    return (bank << 9) | (pipe << 8) | (total & 0xFF) | ((total & ~0xFF) << 3)


def surface_layout(fmt, w, h, tilemode, size=None):
    """(effective tile mode, elem w, elem h, pitch, aligned height, bpp, block). Level 0 keeps the
    2D mode (checked: 16x16 BC5 BFLIMs hold a full 8 KiB macro tile); if the stored size does not
    fit the 2D layout, fall back to 1D."""
    bpp, blk, _ = GX2[fmt & 0x3F]
    ew, eh = (w + blk - 1) // blk, (h + blk - 1) // blk
    tm = tilemode
    if tm == 4 and size is not None:
        palign = max(32, 32 * (256 // bpp // 8))
        need = (-(-ew // palign) * palign) * (-(-eh // 16) * 16) * bpp // 8
        if need > size:
            tm = 2
    if tm == 4:
        palign = max(32, 32 * (256 // bpp // 8))
        pitch = -(-ew // palign) * palign
        ah = -(-eh // 16) * 16
    elif tm in (2, 3):
        palign = max(8, 256 // bpp)
        pitch = -(-ew // palign) * palign
        ah = -(-eh // 8) * 8
    elif tm == 1:
        palign = max(64, 256 * 8 // bpp)
        pitch = -(-ew // palign) * palign
        ah = eh
    else:  # linear general
        pitch = -(-ew // 8) * 8
        ah = eh
    return tm, ew, eh, pitch, ah, bpp, blk


_ADDR_CACHE: dict = {}


def _addrs(tm, bpp, p, swz, ew, eh):
    key = (tm, bpp, p, swz & 0x700, ew, eh)
    a = _ADDR_CACHE.get(key)
    if a is None:
        eb = bpp // 8
        if tm == 4:
            a = [_addr_macro(x, y, bpp, p, swz) for y in range(eh) for x in range(ew)]
        elif tm in (2, 3):
            a = [_addr_micro(x, y, bpp, p) for y in range(eh) for x in range(ew)]
        else:
            a = [(y * p + x) * eb for y in range(eh) for x in range(ew)]
        if len(_ADDR_CACHE) > 400:
            _ADDR_CACHE.clear()
        _ADDR_CACHE[key] = a
    return a


def deswizzle(fmt, w, h, tilemode, swizzle, data, pitch=None):
    tm, ew, eh, p, ah, bpp, blk = surface_layout(fmt, w, h, tilemode, len(data))
    if pitch:
        p = pitch
    eb = bpp // 8
    addrs = _addrs(tm, bpp, p, swizzle, ew, eh)
    need = (max(addrs) + eb) if addrs else 0
    if len(data) < need:
        data = bytes(data) + bytes(need - len(data))
    mv = memoryview(data)
    out = b"".join([mv[a:a + eb] for a in addrs])
    return out, ew, eh, tm, p, ah


# ---------------------------------------------------------------- block decoders
def _c565(c):
    r, g, b = (c >> 11) & 31, (c >> 5) & 63, c & 31
    return (r << 3 | r >> 2, g << 2 | g >> 4, b << 3 | b >> 2)


def _bc1_colors(c0, c1, alpha_mode=True):
    a, b = _c565(c0), _c565(c1)
    if c0 > c1 or not alpha_mode:
        return [a + (255,), b + (255,),
                tuple((2 * a[i] + b[i]) // 3 for i in range(3)) + (255,),
                tuple((a[i] + 2 * b[i]) // 3 for i in range(3)) + (255,)]
    return [a + (255,), b + (255,), tuple((a[i] + b[i]) // 2 for i in range(3)) + (255,), (0, 0, 0, 0)]


def _bc4_vals(blk):
    a0, a1 = blk[0], blk[1]
    bits = int.from_bytes(blk[2:8], "little")
    if a0 > a1:
        pal = [a0, a1] + [((6 - i) * a0 + (1 + i) * a1) // 7 for i in range(6)]
    else:
        pal = [a0, a1] + [((4 - i) * a0 + (1 + i) * a1) // 5 for i in range(4)] + [0, 255]
    return [pal[(bits >> (3 * i)) & 7] for i in range(16)]


def decode_blocks(kind, data, bw, bh, chan):
    W, H = bw * 4, bh * 4
    img = bytearray(W * H * 4)
    bs = 8 if kind in ("BC1", "BC4") else 16
    for by in range(bh):
        for bx in range(bw):
            o = (by * bw + bx) * bs
            blk = data[o:o + bs]
            if len(blk) < bs:
                continue
            px = [None] * 16
            if kind == "BC1":
                c0, c1, idx = struct.unpack("<HHI", blk)
                cols = _bc1_colors(c0, c1)
                px = [cols[(idx >> (2 * i)) & 3] for i in range(16)]
            elif kind in ("BC2", "BC3"):
                c0, c1, idx = struct.unpack("<HHI", blk[8:])
                cols = _bc1_colors(c0, c1, alpha_mode=False)
                if kind == "BC2":
                    ab = int.from_bytes(blk[:8], "little")
                    al = [((ab >> (4 * i)) & 15) * 17 for i in range(16)]
                else:
                    al = _bc4_vals(blk[:8])
                px = [cols[(idx >> (2 * i)) & 3][:3] + (al[i],) for i in range(16)]
            elif kind == "BC4":
                v = _bc4_vals(blk)
                px = [(x, x, x, 255) if chan != "A" else (255, 255, 255, x) for x in v]
            elif kind == "BC5":
                r, g = _bc4_vals(blk[:8]), _bc4_vals(blk[8:])
                if chan == "LA":
                    px = [(r[i], r[i], r[i], g[i]) for i in range(16)]
                else:
                    px = [(r[i], g[i], 0, 255) for i in range(16)]
            for i in range(16):
                X, Y = bx * 4 + (i & 3), by * 4 + (i >> 2)
                q = (Y * W + X) * 4
                img[q:q + 4] = bytes(px[i])
    return Image.frombytes("RGBA", (W, H), bytes(img))


def decode_linear(kind, data, w, h, chan):
    if kind == "R8G8B8A8":
        im = Image.frombytes("RGBA", (w, h), data[:w * h * 4])
        if chan == "RGBX":
            im.putalpha(255)
        return im
    if kind == "R8":
        g = Image.frombytes("L", (w, h), data[:w * h])
        if chan == "A":
            im = Image.new("RGBA", (w, h), (255, 255, 255, 255))
            im.putalpha(g)
            return im
        return g.convert("RGBA")
    out = bytearray(w * h * 4)
    for i in range(w * h):
        if kind == "R8G8":
            r, g = data[2 * i], data[2 * i + 1]
            p = (r, r, r, g) if chan == "LA" else (r, g, 0, 255)
        elif kind == "R4G4":
            v = data[i]
            l, a = (v >> 4) * 17, (v & 15) * 17
            p = (l, l, l, a)
        elif kind == "R5G6B5":
            p = _c565(struct.unpack_from("<H", data, 2 * i)[0]) + (255,)
        elif kind == "R5G5B5A1":
            v = struct.unpack_from("<H", data, 2 * i)[0]
            p = (((v >> 11) & 31) * 255 // 31, ((v >> 6) & 31) * 255 // 31, ((v >> 1) & 31) * 255 // 31, 255 * (v & 1))
        elif kind == "R4G4B4A4":
            v = struct.unpack_from("<H", data, 2 * i)[0]
            p = (((v >> 12) & 15) * 17, ((v >> 8) & 15) * 17, ((v >> 4) & 15) * 17, (v & 15) * 17)
        elif kind == "R10G10B10A2":
            v = struct.unpack_from("<I", data, 4 * i)[0]
            p = ((v & 1023) >> 2, ((v >> 10) & 1023) >> 2, ((v >> 20) & 1023) >> 2, ((v >> 30) & 3) * 85)
        else:
            p = (255, 0, 255, 255)
        out[4 * i:4 * i + 4] = bytes(p)
    return Image.frombytes("RGBA", (w, h), bytes(out))


def decode_surface(fmt, w, h, tilemode, swizzle, data, chan="RGBA", pitch=None):
    bpp, blk, kind = GX2[fmt & 0x3F]
    lin, ew, eh, tm, p, ah = deswizzle(fmt, w, h, tilemode, swizzle, data, pitch)
    if blk == 4:
        im = decode_blocks(kind, lin, ew, eh, chan)
    else:
        im = decode_linear(kind, lin, ew, eh, chan)
    return im.crop((0, 0, w, h))


def parse_flim(raw: bytes) -> dict:
    if raw[-0x28:-0x24] != b"FLIM":
        raise ValueError("not FLIM")
    be = raw[-0x24:-0x22] == b"\xfe\xff"
    e = ">" if be else "<"
    im = raw[-0x14:]
    if im[:4] != b"imag":
        raise ValueError("no imag")
    w, h, align = struct.unpack(e + "HHH", im[8:14])
    fmt, flags = im[14], im[15]
    size = struct.unpack(e + "I", im[16:20])[0]
    return {"w": w, "h": h, "align": align, "fmt": fmt, "fmt_name": FLIM_NAMES.get(fmt, hex(fmt)),
            "tilemode": flags & 0x1F, "swizzle": ((flags >> 5) & 7) << 8, "size": size}


def decode_flim(raw: bytes):
    info = parse_flim(raw)
    gfmt, chan = FLIM[info["fmt"]]
    im = decode_surface(gfmt, info["w"], info["h"], info["tilemode"], info["swizzle"], raw[:info["size"]], chan)
    return im, info


def parse_gx2surface(s: bytes, e=">"):
    (dim, w, h, depth, mips, fmt, aa, use, isize, iptr, msize, mptr, tm, sw, al, pitch) = struct.unpack(e + "16I", s[:64])
    return {"dim": dim, "w": w, "h": h, "depth": depth, "mips": mips, "fmt": fmt, "size": isize,
            "tilemode": tm, "swizzle": sw, "pitch": pitch}


def is_gtx(raw: bytes) -> bool:
    """GFD texture file (.gtx, and the Nintendo TVii week_*.gfx): magic 'Gfx2', big-endian blocks"""
    return raw[:4] == b"Gfx2" and len(raw) >= 0x20


def gtx_surfaces(raw: bytes) -> list:
    """[surface info + 'data_pos', 'data_size', 'chan'] for each surface (block 0x0B followed by its
    image block 0x0C) of a GFD file"""
    hs = struct.unpack(">I", raw[4:8])[0]
    pos = hs
    surf = None
    out = []
    while pos + 0x20 <= len(raw):
        if raw[pos:pos + 4] != b"BLK{":
            break
        bh, _, _, typ, dsize = struct.unpack(">IIIII", raw[pos + 4:pos + 24])
        if typ == 0x0B:
            surf = parse_gx2surface(raw[pos + bh:pos + bh + dsize])
        elif typ == 0x0C and surf:
            surf.update(data_pos=pos + bh, data_size=dsize,
                        chan="RGBA" if surf["fmt"] & 0x3F != 0x35 else "LA")
            out.append(surf)
            surf = None
        pos += bh + dsize
    return out


def decode_gtx(raw: bytes):
    """yield (PIL.Image, info) for each surface in a GFD (.gtx)"""
    for s in gtx_surfaces(raw):
        body = raw[s["data_pos"]:s["data_pos"] + s["data_size"]]
        yield decode_surface(s["fmt"], s["w"], s["h"], s["tilemode"], s["swizzle"], body, s["chan"],
                             pitch=s["pitch"]), s


def encode_gtx_like(orig: bytes, im: Image.Image, keep_unchanged: bool = True) -> bytes:
    """GFD with the first surface's level-0 image replaced by `im` (same size/format/tile mode/swizzle/
    pitch/length; every other byte kept). Surfaces with mip levels are refused."""
    s = gtx_surfaces(orig)[0]
    if s["mips"] > 1:
        raise ValueError(f"GTX with {s['mips']} mip levels: only level 0 would change")
    a, n = s["data_pos"], s["data_size"]
    data = encode_surface_like(s["fmt"], s["w"], s["h"], s["tilemode"], s["swizzle"], s["chan"],
                               orig[a:a + n], im, keep_unchanged, pitch=s["pitch"])
    return orig[:a] + data + orig[a + n:]


def _cstr(raw, pos):
    return raw[pos:raw.index(b"\0", pos)].decode("utf-8", "replace")


FTEX_HDR = 0xC0  # FTEX header in a v3 BFRES: magic, GX2Surface, channel map (+0x88), name (+0xA8), data (+0xB0)


def _ftex_chan(fmt, comp: bytes) -> str:
    fmt &= 0x3F
    if fmt in (0x34, 0x01):
        return "A" if comp[:3] in (b"\x05\x05\x05",) and comp[3] == 0 else "L"
    if fmt == 0x35:
        return "LA" if comp[3:4] == b"\x01" and comp[0] == 0 else "RG"
    return "RGBA"


def fres_textures(raw: bytes) -> dict:
    """name -> (FTEX header offset, image data offset, image data size) for every FTEX in a BFRES v3"""
    out = {}
    pos = 0
    while True:
        pos = raw.find(b"FTEX", pos)
        if pos < 0:
            return out
        try:
            surf = parse_gx2surface(raw[pos + 4:pos + 4 + 64])
            if 0 < surf["w"] <= 8192 and 0 < surf["h"] <= 8192 and (surf["fmt"] & 0x3F) in GX2:
                nrel = struct.unpack(">i", raw[pos + 0xA8:pos + 0xAC])[0]
                drel = struct.unpack(">i", raw[pos + 0xB0:pos + 0xB4])[0]
                name = _cstr(raw, pos + 0xA8 + nrel) if nrel else f"tex@{pos:x}"
                dpos = pos + 0xB0 + drel
                if 0 < dpos and dpos + surf["size"] <= len(raw):
                    out.setdefault(name, (pos, dpos, surf["size"]))
        except Exception:  # noqa: BLE001
            pass
        pos += 4


def ftex_blob(raw: bytes, name: str) -> bytes:
    """the FTEX header (0xC0 bytes) followed by its level-0 image data — the unit container.py hands out
    for a texture inside a BFRES, and what decode_ftex / encode_ftex_like work on"""
    hpos, dpos, size = fres_textures(raw)[name]
    return raw[hpos:hpos + FTEX_HDR] + raw[dpos:dpos + size]


def parse_ftex(blob: bytes) -> dict:
    if blob[:4] != b"FTEX":
        raise ValueError("not FTEX")
    surf = parse_gx2surface(blob[4:4 + 64])
    surf["chan"] = _ftex_chan(surf["fmt"], blob[0x88:0x8C])
    surf["comp"] = blob[0x88:0x8C].hex()
    if len(blob) != FTEX_HDR + surf["size"]:
        raise ValueError(f"FTEX blob length {len(blob)} != header + {surf['size']}")
    return surf


def decode_ftex(blob: bytes):
    s = parse_ftex(blob)
    im = decode_surface(s["fmt"], s["w"], s["h"], s["tilemode"], s["swizzle"], blob[FTEX_HDR:], s["chan"],
                        pitch=s["pitch"])
    return im, s


def decode_fres(raw: bytes):
    """yield (name, PIL.Image, info) for every FTEX in a Wii U BFRES (v3)"""
    for name, (hpos, dpos, size) in fres_textures(raw).items():
        try:
            im, surf = decode_ftex(raw[hpos:hpos + FTEX_HDR] + raw[dpos:dpos + size])
        except Exception:  # noqa: BLE001
            continue
        yield name, im, surf


# ---------------------------------------------------------------- encoding (for replacement textures)
def _enc_bc4(vals):
    hi, lo = max(vals), min(vals)
    if hi == lo:
        return bytes([hi, lo]) + bytes(6)
    pal = [hi, lo] + [((6 - i) * hi + (1 + i) * lo) // 7 for i in range(6)]
    bits = 0
    for i, v in enumerate(vals):
        k = min(range(8), key=lambda j: abs(pal[j] - v))
        bits |= k << (3 * i)
    return bytes([hi, lo]) + bits.to_bytes(6, "little")


def _to565(c):
    return (c[0] >> 3) << 11 | (c[1] >> 2) << 5 | (c[2] >> 3)


def _bc1_try(px, c0, c1, w):
    if c0 < c1:
        c0, c1 = c1, c0
    if c0 == c1:
        col = _bc1_colors(c0, c1, alpha_mode=False)[0]
        err = sum(w[i] * sum((col[t] - p[t]) ** 2 for t in range(3)) for i, p in enumerate(px))
        return err, struct.pack("<HHI", c0, c1, 0)
    cols = _bc1_colors(c0, c1, alpha_mode=False)
    idx = err = 0
    for i, p in enumerate(px):
        es = [sum((cols[j][t] - p[t]) ** 2 for t in range(3)) for j in range(4)]
        k = es.index(min(es))
        err += w[i] * es[k]
        idx |= k << (2 * i)
    return err, struct.pack("<HHI", c0, c1, idx)


def _bc1_candidates(use):
    """endpoint pairs to try: luminance extremes, per-channel bounding box (both diagonals), and the
    extremes inset by 1/16 of the range"""
    lum = [p[0] * 3 + p[1] * 6 + p[2] for p in use]
    hi, lo = use[lum.index(max(lum))], use[lum.index(min(lum))]
    mx = tuple(max(p[t] for p in use) for t in range(3))
    mn = tuple(min(p[t] for p in use) for t in range(3))
    inset = lambda a, b: tuple(int(a[t] - (a[t] - b[t]) / 16) for t in range(3))  # noqa: E731
    return [(hi, lo), (mx, mn), ((mx[0], mx[1], mn[2]), (mn[0], mn[1], mx[2])),
            ((mx[0], mn[1], mx[2]), (mn[0], mx[1], mn[2])), (inset(hi, lo), inset(lo, hi))]


def _enc_bc1(px, force4=True, weights=None):
    """4-colour BC1 block; the endpoint pair (see _bc1_candidates) with the least (alpha-weighted)
    error wins. Pixels with weight 0 (fully transparent in BC3) do not count."""
    w = weights or [1] * 16
    use = [p for p, k in zip(px, w) if k] or px
    best = None
    for a, b in _bc1_candidates(use):
        r = _bc1_try(px, _to565(a), _to565(b), w)
        if best is None or r[0] < best[0]:
            best = r
    return best[1]


def _enc_bc1_alpha(px):
    """3-colour BC1 block (colour 0 <= colour 1) whose index 3 is transparent: for a BC1 texture block
    with pixels of alpha < 128, which the 4-colour encoder would make opaque"""
    opaque = [p for p in px if p[3] >= 128]
    if not opaque:
        return struct.pack("<HHI", 0, 0, 0xFFFFFFFF)
    best = None
    for a, b in _bc1_candidates(opaque):
        c0, c1 = sorted((_to565(a), _to565(b)))
        cols = _bc1_colors(c0, c1)
        idx = err = 0
        for i, p in enumerate(px):
            if p[3] < 128:
                k = 3
            else:
                es = [sum((cols[j][t] - p[t]) ** 2 for t in range(3)) for j in range(3)]
                k = es.index(min(es))
                err += es[k]
            idx |= k << (2 * i)
        if best is None or err < best[0]:
            best = (err, struct.pack("<HHI", c0, c1, idx))
    return best[1]


def _enc_bc2_alpha(vals):
    """explicit 4-bit alpha of a BC2 block (decoded as value * 17)"""
    bits = 0
    for i, v in enumerate(vals):
        bits |= ((v * 15 + 127) // 255) << (4 * i)
    return bits.to_bytes(8, "little")


def encode_blocks(kind, im: Image.Image, chan="RGBA", keep: tuple | None = None) -> bytes:
    """linear block stream of `im`. keep = (original linear blocks, original decoded image): a block
    whose pixels equal the original decode reuses the original bytes (no re-compression loss)."""
    im = im.convert("RGBA")
    W, H = -(-im.width // 4) * 4, -(-im.height // 4) * 4
    if (W, H) != im.size:
        big = Image.new("RGBA", (W, H))
        big.paste(im, (0, 0))
        im = big
    px = im.load()
    bs = 8 if kind in ("BC1", "BC4") else 16
    opx = None
    if keep:
        orig_lin, orig_im = keep
        oi = orig_im.convert("RGBA")
        if oi.size != (W, H):
            big = Image.new("RGBA", (W, H))
            big.paste(oi, (0, 0))
            oi = big
        opx = oi.load()
    out = bytearray()
    for by in range(H // 4):
        for bx in range(W // 4):
            blk = [px[bx * 4 + (i & 3), by * 4 + (i >> 2)] for i in range(16)]
            if opx is not None and blk == [opx[bx * 4 + (i & 3), by * 4 + (i >> 2)] for i in range(16)]:
                o = (by * (W // 4) + bx) * bs
                out += orig_lin[o:o + bs]
                continue
            if kind == "BC4":
                out += _enc_bc4([p[3] if chan == "A" else p[0] for p in blk])
            elif kind == "BC5":
                if chan == "LA":
                    out += _enc_bc4([p[0] for p in blk]) + _enc_bc4([p[3] for p in blk])
                else:
                    out += _enc_bc4([p[0] for p in blk]) + _enc_bc4([p[1] for p in blk])
            elif kind == "BC3":
                out += _enc_bc4([p[3] for p in blk]) + _enc_bc1(blk, True, [p[3] for p in blk])
            elif kind == "BC2":
                out += _enc_bc2_alpha([p[3] for p in blk]) + _enc_bc1(blk, True, [p[3] for p in blk])
            elif kind == "BC1":
                if chan == "RGBA" and any(p[3] < 128 for p in blk):
                    out += _enc_bc1_alpha(blk)
                else:
                    out += _enc_bc1(blk, True)
            else:
                raise ValueError(kind)
    return bytes(out)


def _n5(x):
    """0..255 -> 5-bit value whose expansion v * 255 // 31 is nearest (exact for decoded values)"""
    return min(range(max(0, x * 31 // 255 - 1), min(31, x * 31 // 255 + 2) + 1),
               key=lambda v: abs(v * 255 // 31 - x))


def _luma(r, g, b):
    """the grey value PIL's convert("L") gives (ITU-R 601-2)"""
    return (r * 19595 + g * 38470 + b * 7471 + 0x8000) >> 16


def _linear_elem(kind, p, chan) -> bytes:
    """one pixel (RGBA) of a linear (non-block) format, the inverse of decode_linear; formats that
    decode_linear reads as grey (R8 unless chan A, R4G4, R8G8 as LA) take the luma of a coloured pixel,
    as convert("L") does — whatever the chan name (GTX R8 surfaces come with chan RGBA, FLIM R4G4 as LA4)"""
    r, g, b, a = p
    grey = kind in ("R8", "R4G4") or (kind == "R8G8" and chan == "LA")
    if grey and not r == g == b:
        r = _luma(r, g, b)
    if kind == "R8G8B8A8":
        return bytes((r, g, b, a))
    if kind == "R8":
        return bytes((a if chan == "A" else r,))
    if kind == "R8G8":
        return bytes((r, a)) if chan == "LA" else bytes((r, g))
    if kind == "R4G4":   # FLIM LA4
        return bytes((((r * 15 + 127) // 255) << 4 | (a * 15 + 127) // 255,))
    if kind == "R5G6B5":
        return struct.pack("<H", (r * 31 + 127) // 255 << 11 | (g * 63 + 127) // 255 << 5 | (b * 31 + 127) // 255)
    if kind == "R5G5B5A1":
        return struct.pack("<H", _n5(r) << 11 | _n5(g) << 6 | _n5(b) << 1 | (a >= 128))
    if kind == "R4G4B4A4":
        q = lambda x: (x * 15 + 127) // 255  # noqa: E731
        return struct.pack("<H", q(r) << 12 | q(g) << 8 | q(b) << 4 | q(a))
    if kind == "R10G10B10A2":
        t = lambda x: x << 2 | x >> 6  # noqa: E731
        return struct.pack("<I", t(r) | t(g) << 10 | t(b) << 20 | ((a * 3 + 127) // 255) << 30)
    raise ValueError(kind)


def encode_linear(kind, im: Image.Image, chan="RGBA", keep: tuple | None = None) -> bytes:
    """linear element stream of `im` for a non-block format. keep = (original linear bytes, original
    decoded image): a pixel equal to the original decode keeps the original bytes (bits that decoding
    drops, such as the low bits of R10G10B10A2 or the X byte of RGBX, stay as they were)."""
    im = im.convert("RGBA")
    w, h = im.size
    eb = GX2_BYTES[kind]
    raw = im.tobytes()
    px = [tuple(raw[i:i + 4]) for i in range(0, len(raw), 4)]
    if keep:
        oraw = keep[1].convert("RGBA").tobytes()
        opx = [tuple(oraw[i:i + 4]) for i in range(0, len(oraw), 4)]
    else:
        opx = None
    out = bytearray()
    cache: dict = {}
    for i, p in enumerate(px):
        if opx is not None and opx[i] == p:
            out += keep[0][i * eb:(i + 1) * eb]
            continue
        e = cache.get(p)
        if e is None:
            e = cache[p] = _linear_elem(kind, p, chan)
        out += e
    return bytes(out)


GX2_BYTES = {kind: bpp // 8 for bpp, blk, kind in GX2.values() if blk == 1}


def swizzle(fmt, w, h, tilemode, swz, linear: bytes, size: int, base: bytes | None = None, pitch=None) -> bytes:
    tm, ew, eh, p, ah, bpp, blk = surface_layout(fmt, w, h, tilemode, size)
    if pitch:
        p = pitch
    eb = bpp // 8
    out = bytearray(base) if base is not None and len(base) == size else bytearray(size)
    for o, a in enumerate(_addrs(tm, bpp, p, swz, ew, eh)):
        o *= eb
        out[a:a + eb] = linear[o:o + eb]
    return bytes(out)


_LIN_CACHE: dict = {}


def encode_surface_like(gfmt, w, h, tilemode, swz, chan, orig_data: bytes, im: Image.Image,
                        keep_unchanged: bool = True, pitch=None) -> bytes:
    """surface bytes (same length as orig_data) holding `im`, laid out like the original surface.
    Bytes not covered by the image (pitch/height padding) keep the original's; with keep_unchanged,
    compressed blocks whose pixels did not change keep their original bytes."""
    bpp, blk, kind = GX2[gfmt & 0x3F]
    if im.size != (w, h):
        raise ValueError(f"size {im.size} != {(w, h)}")
    if blk == 4:
        # the same picture is often written into many language copies of one texture: the block stream
        # is computed once (unchanged blocks reuse the first copy's bytes — same pixels) and re-swizzled
        key = (hashlib.sha1(im.convert("RGBA").tobytes()).hexdigest(), gfmt & 0x3F, w, h, chan, keep_unchanged)
        lin = _LIN_CACHE.get(key)
        if lin is None:
            keep = None
            if keep_unchanged:
                lin0 = deswizzle(gfmt, w, h, tilemode, swz, orig_data, pitch)[0]
                keep = (lin0, decode_surface(gfmt, w, h, tilemode, swz, orig_data, chan, pitch))
            lin = encode_blocks(kind, im, chan, keep)
            if len(_LIN_CACHE) > 64:
                _LIN_CACHE.clear()
            _LIN_CACHE[key] = lin
    else:
        keep = None
        if keep_unchanged:
            lin0 = deswizzle(gfmt, w, h, tilemode, swz, orig_data, pitch)[0]
            keep = (lin0, decode_surface(gfmt, w, h, tilemode, swz, orig_data, chan, pitch))
        lin = encode_linear(kind, im, chan, keep)
    return swizzle(gfmt, w, h, tilemode, swz, lin, len(orig_data), base=orig_data, pitch=pitch)


def encode_flim_like(orig: bytes, im: Image.Image, keep_unchanged: bool = True) -> bytes:
    """new BFLIM with the same size/format/tile mode/swizzle/length as `orig`, pixels from `im`."""
    info = parse_flim(orig)
    gfmt, chan = FLIM[info["fmt"]]
    data = encode_surface_like(gfmt, info["w"], info["h"], info["tilemode"], info["swizzle"], chan,
                               orig[:info["size"]], im, keep_unchanged)
    return data + orig[info["size"]:]


def encode_ftex_like(orig: bytes, im: Image.Image, keep_unchanged: bool = True) -> bytes:
    """FTEX blob (header + level-0 data, see ftex_blob) with the same header and length as `orig`,
    pixels from `im`. Only single-level textures (no mipmaps) are written; others are refused."""
    s = parse_ftex(orig)
    if s["mips"] > 1:
        raise ValueError(f"FTEX with {s['mips']} mip levels: only level 0 would change")
    data = encode_surface_like(s["fmt"], s["w"], s["h"], s["tilemode"], s["swizzle"], s["chan"],
                               orig[FTEX_HDR:], im, keep_unchanged, pitch=s["pitch"])
    return orig[:FTEX_HDR] + data


# ---------------------------------------------------------------- TGA (boot images in meta/)
def _tga_header(raw: bytes):
    idlen, cmtype, itype = raw[0], raw[1], raw[2]
    w, h, bpp, desc = struct.unpack("<HHBB", raw[12:18])
    if cmtype != 0 or itype != 2 or bpp not in (24, 32):
        raise ValueError(f"unsupported TGA (type {itype}, colour map {cmtype}, {bpp} bpp)")
    return 18 + idlen, w, h, bpp, desc


def decode_tga(raw: bytes) -> Image.Image:
    off, w, h, bpp, desc = _tga_header(raw)
    n = w * h * bpp // 8
    im = Image.frombytes("RGBA" if bpp == 32 else "RGB", (w, h), raw[off:off + n], "raw",
                         "BGRA" if bpp == 32 else "BGR")
    if not desc & 0x20:  # origin bottom-left
        im = im.transpose(Image.FLIP_TOP_BOTTOM)
    return im.convert("RGBA")


def encode_tga_like(orig: bytes, im: Image.Image) -> bytes:
    """same header, depth, orientation and trailing bytes as `orig`"""
    off, w, h, bpp, desc = _tga_header(orig)
    if im.size != (w, h):
        raise ValueError(f"size {im.size} != {(w, h)}")
    im = im.convert("RGBA" if bpp == 32 else "RGB")
    if not desc & 0x20:
        im = im.transpose(Image.FLIP_TOP_BOTTOM)
    body = im.tobytes("raw", "BGRA" if bpp == 32 else "BGR")
    return orig[:off] + body + orig[off + len(body):]


def decode_any(raw: bytes) -> Image.Image:
    """FTEX blob, BFLIM, GFD (.gtx/.gfx: first surface) or TGA"""
    if raw[:4] == b"FTEX":
        return decode_ftex(raw)[0]
    if is_gtx(raw):
        return next(decode_gtx(raw))[0]
    if raw[-0x28:-0x24] == b"FLIM":
        return decode_flim(raw)[0]
    return decode_tga(raw)


def size_of(raw: bytes) -> tuple[int, int]:
    """(width, height) of a FTEX blob, BFLIM, GFD or TGA without decoding it"""
    if raw[:4] == b"FTEX":
        s = parse_ftex(raw)
        return s["w"], s["h"]
    if is_gtx(raw):
        s = gtx_surfaces(raw)[0]
        return s["w"], s["h"]
    if raw[-0x28:-0x24] == b"FLIM":
        s = parse_flim(raw)
        return s["w"], s["h"]
    _, w, h, _, _ = _tga_header(raw)
    return w, h


def encode_like(orig: bytes, im: Image.Image) -> bytes:
    if orig[:4] == b"FTEX":
        return encode_ftex_like(orig, im)
    if is_gtx(orig):
        return encode_gtx_like(orig, im)
    if orig[-0x28:-0x24] == b"FLIM":
        return encode_flim_like(orig, im)
    return encode_tga_like(orig, im)


def main(argv=None) -> int:
    import argparse
    import sys
    from pathlib import Path
    ap = argparse.ArgumentParser()
    sub = ap.add_subparsers(dest="cmd", required=True)
    d = sub.add_parser("decode")
    d.add_argument("src", type=Path)
    d.add_argument("png", type=Path)
    s = sub.add_parser("selftest")
    s.add_argument("src", type=Path, nargs="+")
    a = ap.parse_args(argv)
    if a.cmd == "decode":
        decode_any(a.src.read_bytes()).save(a.png)
        return 0
    bad = 0
    for p in a.src:
        raw = p.read_bytes()
        im = decode_any(raw)
        new = encode_like(raw, im)
        same = new == raw
        im2 = decode_any(new)
        print(f"{p.name}: {im.size} length {'same' if len(new) == len(raw) else 'DIFFERENT'}, "
              f"bytes {'identical' if same else 'differ'}, pixels {'identical' if im2.tobytes() == im.tobytes() else 'DIFFER'}")
        bad += len(new) != len(raw) or im2.tobytes() != im.tobytes()
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    raise SystemExit(main())
