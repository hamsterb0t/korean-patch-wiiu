"""Wii U Chat (codename "doors") string tables: content/art/FE/<language>.data + .dict.

The app has its own engine; its text is not MSBT. One table per language (13 files, the same
in the JPN/USA/EUR titles):

  <language>.data   0x200-byte resource header (u32 BE at +4 = payload size), then the payload:
                    "NLOC", u32 version (1), u32 language hash, u32 count, u32 (1),
                    count x (u32 string-id hash, u32 offset in UTF-16 units), UTF-16BE pool of
                    0-terminated strings; the file is zero-padded to a multiple of 0x200.
  <language>.dict   192-byte resource dictionary of that .data; it repeats the sizes:
                    u32 BE at 0x68 = payload size rounded up to 0x40, at 0x74 = .data file size.

Markup inside strings: {p} line break, {0} {1} {2} values, {ts:1.1}..{/ts} text scale,
{clr:RRGGBB}..{clr:pop} colour. Rebuilding an unchanged table gives identical bytes (checked on
all 13 original files). Nothing of Nintendo's data is in this file.
"""
from __future__ import annotations

import re
import struct

MAGIC = b"NLOC"
HEAD = 0x200
# language file -> which Korean variant of a table entry it takes ("ko" fallback)
LANG_VARIANT = {
    "japanese": "ko",
    "english": "ko_US", "nafrench": "ko_US", "naspanish": "ko_US", "naportuguese": "ko_US",
    "ukenglish": "ko_EU", "french": "ko_EU", "german": "ko_EU", "italian": "ko_EU", "spanish": "ko_EU",
    "dutch": "ko_EU", "portuguese": "ko_EU", "russian": "ko_EU",
}
TAG_RE = re.compile(r"\{[^{}]*\}")
KNOWN_TAG = re.compile(r"\{(?:p|\d+|ts:[0-9.]+|/ts|clr:[0-9A-Fa-f]{6}|clr:pop)\}$")
VALUE_RE = re.compile(r"\{\d+\}")
# untranslated development text in some language files ("jap HELP_SEND_MESSAGE", "naf CHAT_NUMBER_KANJI");
# the real text of the other languages (with its {0}) is used there
PLACEHOLDER_RE = re.compile(r"[a-z]{3} [A-Z0-9_]+")


class Nloc:
    def __init__(self, head: bytes, version: int, lang: int, extra: int, items: list[tuple[int, int, str]]):
        self.head, self.version, self.lang, self.extra = head, version, lang, extra
        self.items = items  # (id hash, original pool offset, text) in table order

    @classmethod
    def parse(cls, data: bytes) -> "Nloc":
        b = data[HEAD:]
        if b[:4] != MAGIC:
            raise ValueError("not an NLOC table")
        size = struct.unpack(">I", data[4:8])[0]
        version, lang, n, extra = struct.unpack(">IIII", b[4:20])
        pool = b[20 + 8 * n:size]
        items = []
        for i in range(n):
            h, off = struct.unpack(">II", b[20 + 8 * i:28 + 8 * i])
            s = pool[off * 2:]
            e = 0
            while s[e:e + 2] not in (b"\0\0", b""):
                e += 2
            items.append((h, off, s[:e].decode("utf-16-be")))
        return cls(data[:HEAD], version, lang, extra, items)

    def texts(self) -> dict[str, str]:
        return {f"{h:08x}": t for h, _, t in self.items}

    def set_text(self, key: str, text: str) -> None:
        h = int(key, 16)
        self.items = [(hh, off, text if hh == h else t) for hh, off, t in self.items]

    def build(self, dict_raw: bytes) -> tuple[bytes, bytes]:
        """(new .data, new .dict); strings keep the original pool order"""
        order = sorted(range(len(self.items)), key=lambda i: self.items[i][1])
        pool, offs = bytearray(), {}
        for i in order:
            offs[i] = len(pool) // 2
            pool += self.items[i][2].encode("utf-16-be") + b"\0\0"
        body = MAGIC + struct.pack(">IIII", self.version, self.lang, len(self.items), self.extra) \
            + b"".join(struct.pack(">II", h, offs[i]) for i, (h, _, _) in enumerate(self.items)) + bytes(pool)
        size = len(body)
        head = bytearray(self.head)
        head[4:8] = struct.pack(">I", size)
        total = -(-(HEAD + size) // 0x200) * 0x200
        data = bytes(head) + body + bytes(total - HEAD - size)
        d = bytearray(dict_raw)
        d[0x68:0x6C] = struct.pack(">I", -(-size // 0x40) * 0x40)
        d[0x74:0x78] = struct.pack(">I", total)
        return data, bytes(d)


def has_letters(s: str) -> bool:
    return any(c.isalpha() for c in TAG_RE.sub("", s))


def tags_ok(orig: str, ko: str) -> bool:
    """same value placeholders ({0} ..) as the original (unless it is development text), and only
    markup the engine knows"""
    if not PLACEHOLDER_RE.fullmatch(orig) and sorted(VALUE_RE.findall(orig)) != sorted(VALUE_RE.findall(ko)):
        return False
    if not all(KNOWN_TAG.match(t) for t in TAG_RE.findall(ko)):
        return False
    if any(c in TAG_RE.sub("", ko) for c in "{}"):
        return False  # a lone brace would be shown as text or confuse the engine's parser
    return markup_balanced(ko)


def markup_balanced(s: str) -> bool:
    """{ts:..}..{/ts} and {clr:..}..{clr:pop} open before they close and all close (counting alone
    accepted "{/ts}x{ts:1}")"""
    depth = {"ts": 0, "clr": 0}
    for t in TAG_RE.findall(s):
        if t.startswith(("{ts:", "{/ts}")):
            k = "ts"
        elif t.startswith("{clr:"):
            k = "clr"
        else:
            continue
        depth[k] += -1 if t in ("{/ts}", "{clr:pop}") else 1
        if depth[k] < 0:
            return False
    return not any(depth.values())


def patch(t: Nloc, table: dict, language: str, st, left: list, where: str) -> bool:
    variant = LANG_VARIANT.get(language)
    changed = False
    for key, orig in t.texts().items():
        if not has_letters(orig):
            st["no_text"] += 1
            continue
        st["labels"] += 1
        e = table.get(key)
        if e is not None and e.get("keep"):
            st["korean"] += 1  # development placeholder in every language: left as it is on purpose
            continue
        cands = [e[k] for k in ([variant] if variant else []) + ["ko"] if e and e.get(k) is not None]
        if not cands:
            st["missing"] += 1
            left.append((where, language, key, "missing"))
            continue
        ko = cands[0]
        if not tags_ok(orig, ko):
            st["tag_mismatch"] += 1
            left.append((where, language, key, "tags"))
            continue
        st["korean"] += 1
        if ko != orig:
            t.set_text(key, ko)
            changed = True
    return changed
