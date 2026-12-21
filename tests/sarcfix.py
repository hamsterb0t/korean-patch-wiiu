"""Test helpers: a tiny pure-Python SARC writer (synthetic archives only) and an `oead` flag.

The tools read SARC with plain struct code (container.sarc_members, build_pack.repack); only Yaz0 and
some listing/writing paths call oead. With this writer those container tests run without oead.
When oead is installed, test_sarcfix checks that oead reads this writer's archives the same way."""
import struct

try:
    import oead  # noqa: F401
except ImportError:
    oead = None
HAVE_OEAD = hasattr(oead, "Sarc")   # a stand-in module without the real API does not count

NEED_OEAD = "oead 필요 (pip install -r requirements.txt)"


def sarc_hash(name: str, key: int = 0x65) -> int:
    h = 0
    for b in name.encode("utf-8"):
        h = (h * key + (b - 256 if b >= 0x80 else b)) & 0xFFFFFFFF   # signed char, like Nintendo's
    return h


def make_sarc(files: dict[str, bytes], align: int = 0x80, big_endian: bool = True) -> bytes:
    """SARC v1.00: nodes sorted by name hash, names 4-byte aligned, each file at a multiple of `align`"""
    e = ">" if big_endian else "<"
    items = sorted(files.items(), key=lambda kv: sarc_hash(kv[0]))
    names, name_off = bytearray(), []
    for n, _ in items:
        name_off.append(len(names) // 4)
        names += n.encode("utf-8") + b"\0"
        names += bytes(-len(names) % 4)
    n = len(items)
    head_len = 0x14 + 0x0C + 0x10 * n + 8 + len(names)
    data_start = -(-head_len // align) * align
    body, nodes = bytearray(), bytearray()
    for (name, d), no in zip(items, name_off):
        body += bytes(-len(body) % align)
        nodes += struct.pack(e + "IIII", sarc_hash(name), 0x01000000 | no, len(body), len(body) + len(d))
        body += d
    out = bytearray()
    out += b"SARC" + struct.pack(e + "H", 0x14) + (b"\xfe\xff" if big_endian else b"\xff\xfe")
    out += struct.pack(e + "IIHH", data_start + len(body), data_start, 0x0100, 0)
    out += b"SFAT" + struct.pack(e + "HHI", 0x0C, n, 0x65) + nodes
    out += b"SFNT" + struct.pack(e + "HH", 8, 0) + names
    out += bytes(data_start - len(out))
    return bytes(out + body)
