"""Minimal MSBT (Nintendo LMS message) reader/writer + SZS/SARC walking.

Only TXT2 is rebuilt; every other section (LBL1, ATR1, TSY1, ...) is kept
byte-for-byte, so a Korean file built from the *original* Japanese MSBT keeps
the exact label set of that title.
"""
from __future__ import annotations

import hashlib
import json
import re
import struct
from dataclasses import dataclass, field
from pathlib import Path
from typing import Iterator

CTRL = 0x0E      # tag start: u16 group, u16 type, u16 param_size, params
CTRL_END = 0x0F  # tag end (no params): u16 group, u16 type


@dataclass
class Msbt:
    big_endian: bool
    header: bytes                      # first 0x20 bytes
    sections: list[tuple[bytes, bytes]]  # (magic, payload) in file order
    labels: dict[int, str] = field(default_factory=dict)
    texts: list[bytes] = field(default_factory=list)  # raw TXT2 entries incl. terminator

    @property
    def e(self) -> str:
        return ">" if self.big_endian else "<"

    @property
    def encoding(self) -> str:
        return "utf-16-be" if self.big_endian else "utf-16-le"

    # ── parse ────────────────────────────────────────────────────────────
    @classmethod
    def parse(cls, data: bytes) -> "Msbt":
        if data[:8] != b"MsgStdBn":
            raise ValueError("not MSBT")
        be = data[8:10] == b"\xfe\xff"
        e = ">" if be else "<"
        if data[0xC] != 1:
            raise ValueError("only UTF-16 MSBT supported")
        nsec = struct.unpack(e + "H", data[0xE:0x10])[0]
        off, sections = 0x20, []
        for _ in range(nsec):
            magic = data[off:off + 4]
            size = struct.unpack(e + "I", data[off + 4:off + 8])[0]
            sections.append((magic, data[off + 0x10:off + 0x10 + size]))
            off = (off + 0x10 + size + 15) & ~15
        m = cls(be, data[:0x20], sections)
        m._read_labels()
        m._read_texts()
        return m

    def _section(self, magic: bytes) -> bytes | None:
        return next((p for mg, p in self.sections if mg == magic), None)

    def _read_labels(self) -> None:
        lbl = self._section(b"LBL1")
        if not lbl:
            return
        e = self.e
        n = struct.unpack(e + "I", lbl[:4])[0]
        for i in range(n):
            cnt, o = struct.unpack(e + "II", lbl[4 + i * 8:12 + i * 8])
            for _ in range(cnt):
                ln = lbl[o]
                name = lbl[o + 1:o + 1 + ln].decode("ascii")
                idx = struct.unpack(e + "I", lbl[o + 1 + ln:o + 5 + ln])[0]
                self.labels[idx] = name
                o += 5 + ln

    def _read_texts(self) -> None:
        txt = self._section(b"TXT2")
        if txt is None:
            raise ValueError("MSBT has no TXT2 section")
        e = self.e
        n = struct.unpack(e + "I", txt[:4])[0]
        offs = [struct.unpack(e + "I", txt[4 + i * 4:8 + i * 4])[0] for i in range(n)] + [len(txt)]
        self.texts = [txt[offs[i]:offs[i + 1]] for i in range(n)]

    # ── access ───────────────────────────────────────────────────────────
    def by_label(self) -> dict[str, bytes]:
        return {self.labels.get(i, f"#{i}"): t for i, t in enumerate(self.texts)}

    def set_text(self, label: str, raw: bytes) -> None:
        idx = next((i for i, n in self.labels.items() if n == label), None)
        if idx is None or idx >= len(self.texts):
            raise KeyError(f"no label {label!r} in this MSBT")
        self.texts[idx] = raw

    # ── write ────────────────────────────────────────────────────────────
    def build(self) -> bytes:
        e = self.e
        n = len(self.texts)
        table = struct.pack(e + "I", n)
        pos = 4 + 4 * n
        body = b""
        for t in self.texts:
            table += struct.pack(e + "I", pos)
            body += t
            pos += len(t)
        new_txt = table + body
        out = bytearray(self.header)
        for magic, payload in self.sections:
            if magic == b"TXT2":
                payload = new_txt
            out += magic + struct.pack(e + "I", len(payload)) + b"\0" * 8 + payload
            while len(out) % 16:
                out += b"\xab"
        struct.pack_into(e + "I", out, 0x12, len(out))
        return bytes(out)


# ── tokenizer: raw TXT2 entry -> list of (kind, value) ───────────────────
@dataclass
class Token:
    kind: str           # "text" | "tag" | "end"
    text: str = ""
    group: int = 0
    type: int = 0
    params: bytes = b""


def tokenize(raw: bytes, big_endian: bool = True) -> tuple[list[Token], list[str]]:
    """Return tokens and a list of structural problems (truncation, missing terminator)."""
    e = ">" if big_endian else "<"
    enc = "utf-16-be" if big_endian else "utf-16-le"
    toks: list[Token] = []
    problems: list[str] = []
    i, buf = 0, bytearray()

    def flush() -> None:
        if buf:
            toks.append(Token("text", buf.decode(enc, "replace")))
            buf.clear()

    terminated = False
    while i + 1 < len(raw):
        c = struct.unpack(e + "H", raw[i:i + 2])[0]
        if c == CTRL:
            flush()
            if i + 8 > len(raw):
                problems.append("tag header truncated")
                break
            g, t, n = struct.unpack(e + "HHH", raw[i + 2:i + 8])
            if i + 8 + n > len(raw):
                problems.append(f"tag {g}:{t} declares {n} param bytes, only {len(raw) - i - 8} left")
            elif i + 8 + n > len(raw) - 2 and raw[-2:] == b"\0\0":
                problems.append(f"tag {g}:{t} params swallow the terminator")
            toks.append(Token("tag", group=g, type=t, params=raw[i + 8:i + 8 + n]))
            i += 8 + n
            continue
        if c == CTRL_END:
            flush()
            if i + 6 > len(raw):
                problems.append("end tag truncated")
                break
            g, t = struct.unpack(e + "HH", raw[i + 2:i + 6])
            toks.append(Token("end", group=g, type=t))
            i += 6
            continue
        if c == 0:
            terminated = True
            i += 2
            if i < len(raw):
                problems.append(f"{len(raw) - i} bytes after terminator")
            break
        buf += raw[i:i + 2]
        i += 2
    flush()
    if not terminated and i == len(raw) - 1:
        problems.append("odd byte at the end")
    if not terminated:
        problems.append("missing terminator")
    return toks, problems


def visible_text(raw: bytes, big_endian: bool = True) -> str:
    toks, _ = tokenize(raw, big_endian)
    out = []
    for t in toks:
        out.append(t.text if t.kind == "text" else f"{{{t.group}:{t.type}}}" if t.kind == "tag" else "{/}")
    return "".join(out)


def tag_signature(raw: bytes, big_endian: bool = True) -> list[tuple[int, int, int]]:
    toks, _ = tokenize(raw, big_endian)
    return [(t.group, t.type, len(t.params)) for t in toks if t.kind == "tag"]


def encode(tokens: list[Token], big_endian: bool = True) -> bytes:
    """Tokens -> raw TXT2 entry (always NUL-terminated)."""
    e = ">" if big_endian else "<"
    enc = "utf-16-be" if big_endian else "utf-16-le"
    out = bytearray()
    for t in tokens:
        if t.kind == "text":
            out += t.text.encode(enc)
        elif t.kind == "tag":
            out += struct.pack(e + "HHHH", CTRL, t.group, t.type, len(t.params)) + t.params
        else:
            out += struct.pack(e + "HHH", CTRL_END, t.group, t.type)
    return bytes(out) + b"\0\0"


def repair(raw: bytes, reference: bytes | None, sizes: dict[tuple[int, int], int],
           big_endian: bool = True) -> tuple[bytes, list[str]]:
    """Fix tags whose params were truncated (and the lost terminator).

    The 2022 patch tool treated the trailing ``00 00`` of a final tag's params as
    the string terminator and cut it, so the tag declares N bytes but has N-2
    and the real terminator is gone. Params are restored from the n-th tag of
    the same (group, type) in ``reference`` (the original string), otherwise
    zero-padded to the size that tag always has in the originals (``sizes``).
    """
    toks, problems = tokenize(raw, big_endian)
    if not problems:
        return raw, []
    ref_tags: dict[tuple[int, int], list[bytes]] = {}
    if reference:
        for t in tokenize(reference, big_endian)[0]:
            if t.kind == "tag":
                ref_tags.setdefault((t.group, t.type), []).append(t.params)
    seen: dict[tuple[int, int], int] = {}
    fixes = []
    for t in toks:
        if t.kind != "tag":
            continue
        key = (t.group, t.type)
        n = seen.get(key, 0)
        seen[key] = n + 1
        want = sizes.get(key)
        cands = ref_tags.get(key, [])
        if n < len(cands) and len(cands[n]) >= len(t.params) and cands[n][:len(t.params)] == t.params \
                and len(t.params) < len(cands[n]):
            fixes.append(f"tag {key} params {t.params.hex()} -> {cands[n].hex()} (from original)")
            t.params = cands[n]
        elif want is not None and len(t.params) < want:
            fixes.append(f"tag {key} params {t.params.hex()} zero-padded to {want}")
            t.params = t.params + b"\0" * (want - len(t.params))
    return encode(toks, big_endian), fixes


# ── human/JSON friendly markup ───────────────────────────────────────────
# text with tags as {g:t:hexparams}, end tags as {/g:t}; literal braces doubled.
def to_markup(raw: bytes, big_endian: bool = True) -> str:
    toks, _ = tokenize(raw, big_endian)
    out = []
    for t in toks:
        if t.kind == "text":
            out.append(t.text.replace("{", "{{").replace("}", "}}"))
        elif t.kind == "tag":
            out.append(f"{{{t.group}:{t.type}:{t.params.hex()}}}")
        else:
            out.append(f"{{/{t.group}:{t.type}}}")
    return "".join(out)


# ASCII digits only: \d would also take fullwidth/other-script digits ({０:３:}) as a tag
_TAG_RE = re.compile(r"([0-9]+):([0-9]+):((?:[0-9a-fA-F]{2})*)")
_END_RE = re.compile(r"/([0-9]+):([0-9]+)")


def from_markup(s: str, big_endian: bool = True) -> bytes:
    toks: list[Token] = []
    buf: list[str] = []
    i = 0
    while i < len(s):
        c = s[i]
        if c in "{}" and s[i:i + 2] in ("{{", "}}"):
            buf.append(c)
            i += 2
            continue
        if c == "{":
            j = s.find("}", i)
            if j < 0:
                raise ValueError(f"unclosed '{{' at {i}: {s!r}")
            body = s[i + 1:j]
            if buf:
                toks.append(Token("text", "".join(buf)))
                buf = []
            m = _END_RE.fullmatch(body) or _TAG_RE.fullmatch(body)
            if not m:
                raise ValueError(f"bad tag {{{body}}} at {i} (want {{g:t:hex}} or {{/g:t}}): {s!r}")
            g, t = int(m.group(1)), int(m.group(2))
            if g > 0xFFFF or t > 0xFFFF:
                raise ValueError(f"tag {{{body}}} at {i}: group/type over 16 bits")
            if m.re is _END_RE:
                toks.append(Token("end", group=g, type=t))
            else:
                toks.append(Token("tag", group=g, type=t, params=bytes.fromhex(m.group(3))))
            i = j + 1
            continue
        if c == "}":
            raise ValueError(f"unbalanced '}}' at {i}: {s!r}")
        buf.append(c)
        i += 1
    if buf:
        toks.append(Token("text", "".join(buf)))
    return encode(toks, big_endian)


# ── SZS/SARC walking (needs `oead`) ──────────────────────────────────────
def iter_msbt_in_szs(data: bytes) -> Iterator[tuple[str, bytes]]:
    import oead

    if data[:4] == b"Yaz0":
        data = bytes(oead.yaz0.decompress(data))

    def walk(sarc, prefix: str):
        for f in sarc.get_files():
            d = bytes(f.data)
            if d[:4] == b"SARC":
                yield from walk(oead.Sarc(d), prefix + f.name + "/")
            elif d[:8] == b"MsgStdBn":
                yield prefix + f.name, d

    yield from walk(oead.Sarc(data), "")


# ---------------------------------------------------------------- per-language tables (translations/regional/<Lang>.ko.json)
def load_regional(folder: Path, lang: str) -> dict:
    """{first 16 hex digits of the original markup's SHA-1: Korean} for one language folder (UsFrench, ...)"""
    f = Path(folder) / f"{lang}.ko.json"
    return json.loads(f.read_text(encoding="utf-8")) if f.is_file() else {}


def regional_ko(raw: bytes, big_endian: bool, table: dict) -> bytes | None:
    """the Korean made for this language's own wording, if there is one whose tags equal the original's"""
    if not table:
        return None
    ko = table.get(hashlib.sha1(to_markup(raw, big_endian).encode("utf-8")).hexdigest()[:16])
    ko = from_markup(ko, big_endian) if ko else None
    return ko if ko is not None and sorted(tag_signature(ko)) == sorted(tag_signature(raw)) else None
