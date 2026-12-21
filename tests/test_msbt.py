"""Synthetic tests (no Nintendo data needed).  Run: python -I -m unittest discover -s tests"""
import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from msbt import Msbt, encode, from_markup, repair, tag_signature, to_markup, tokenize, Token  # noqa: E402


def u16(s: str) -> bytes:
    return s.encode("utf-16-be")


def tag(g: int, t: int, params: bytes) -> bytes:
    return struct.pack(">HHHH", 0x0E, g, t, len(params)) + params


def make_msbt(labels: list[str], texts: list[bytes]) -> bytes:
    # LBL1 with a single bucket
    entries = b"".join(bytes([len(l)]) + l.encode() + struct.pack(">I", i) for i, l in enumerate(labels))
    lbl = struct.pack(">I", 1) + struct.pack(">II", len(labels), 4 + 8) + entries
    n = len(texts)
    table, pos, body = struct.pack(">I", n), 4 + 4 * n, b""
    for t in texts:
        table += struct.pack(">I", pos)
        body += t
        pos += len(t)
    txt = table + body
    header = bytearray(b"MsgStdBn" + b"\xfe\xff" + b"\0\0" + bytes([1, 3]) + struct.pack(">H", 2) + b"\0\0"
                       + b"\0" * 4 + b"\0" * 10)
    out = bytearray(header)
    for magic, payload in ((b"LBL1", lbl), (b"TXT2", txt)):
        out += magic + struct.pack(">I", len(payload)) + b"\0" * 8 + payload
        while len(out) % 16:
            out += b"\xab"
    struct.pack_into(">I", out, 0x12, len(out))
    return bytes(out)


class MsbtTests(unittest.TestCase):
    def test_roundtrip_and_set_text(self):
        raw = make_msbt(["A", "B"], [u16("あ") + b"\0\0", u16("x") + tag(1, 1, b"\0" * 8) + b"\0\0"])
        m = Msbt.parse(raw)
        self.assertEqual(m.build(), raw)
        m.set_text("A", u16("가") + b"\0\0")
        m2 = Msbt.parse(m.build())
        self.assertEqual(m2.by_label()["A"], u16("가") + b"\0\0")
        self.assertEqual(m2.by_label()["B"], m.by_label()["B"])

    def test_markup_roundtrip(self):
        raw = u16("a{b}") + tag(2, 9, b"\0\0\0\1") + u16("c") + struct.pack(">HHH", 0x0F, 0, 3) + b"\0\0"
        s = to_markup(raw)
        self.assertEqual(s, "a{{b}}{2:9:00000001}c{/0:3}")
        self.assertEqual(from_markup(s), raw)

    def test_repair_truncated_final_tag(self):
        # the 2022 patch bug: last tag lost 2 param bytes and the terminator
        original = u16("フォルダー") + tag(1, 1, b"\0" * 8) + b"\0\0"
        broken = u16("새폴더") + struct.pack(">HHHH", 0x0E, 1, 1, 8) + b"\0\0"
        self.assertTrue(tokenize(broken)[1])
        fixed, notes = repair(broken, original, {(1, 1): 8})
        self.assertEqual(fixed, u16("새폴더") + tag(1, 1, b"\0" * 8) + b"\0\0")
        self.assertEqual(tokenize(fixed)[1], [])
        self.assertEqual(tag_signature(fixed), tag_signature(original))
        self.assertTrue(notes)

    def test_repair_without_reference_pads(self):
        broken = u16("x") + struct.pack(">HHHH", 0x0E, 2, 4, 4) + b"\0\0"
        fixed, _ = repair(broken, None, {(2, 4): 4})
        self.assertEqual(fixed, u16("x") + tag(2, 4, b"\0" * 4) + b"\0\0")

    def test_encode_terminates(self):
        self.assertEqual(encode([Token("text", "a")]), u16("a") + b"\0\0")

    def test_tokenize_truncated_end_tag_and_odd_byte(self):
        # a cut end tag used to raise struct.error instead of being reported
        toks, probs = tokenize(u16("a") + struct.pack(">HH", 0x0F, 0))
        self.assertIn("end tag truncated", probs)
        self.assertEqual(toks[0].text, "a")
        _, probs = tokenize(u16("a") + b"\0")
        self.assertIn("odd byte at the end", probs)
        _, probs = tokenize(u16("a") + tag(0, 2, b"\0\x50") + b"\0\0")
        self.assertEqual(probs, [])

    def test_from_markup_errors_name_the_tag(self):
        for bad in ("{0:2:005}", "가{0:2", "{a:b:00}", "{/0}", "{0:2:zz}", "{70000:1:}", "가}"):
            with self.assertRaises(ValueError, msg=bad):
                from_markup(bad)
        with self.assertRaisesRegex(ValueError, r"bad tag \{0:2:005\}"):
            from_markup("가나{0:2:005}")
        self.assertEqual(from_markup("{0:3:}"), tag(0, 3, b"") + b"\0\0")   # tag without params

    def test_markup_roundtrip_little_endian(self):
        raw = from_markup("가{2:9:0001}{/0:3}", big_endian=False)
        self.assertEqual(raw[:2], "가".encode("utf-16-le"))
        self.assertEqual(to_markup(raw, big_endian=False), "가{2:9:0001}{/0:3}")

    def test_set_text_unknown_label(self):
        m = Msbt.parse(make_msbt(["A"], [u16("a") + b"\0\0"]))
        with self.assertRaises(KeyError):
            m.set_text("Z", b"\0\0")

    def test_parse_rejects(self):
        raw = make_msbt(["A"], [u16("a") + b"\0\0"])
        with self.assertRaises(ValueError):
            Msbt.parse(b"NotMsbt!" + raw[8:])
        utf8 = bytearray(raw)
        utf8[0xC] = 0
        with self.assertRaises(ValueError):
            Msbt.parse(bytes(utf8))

    def test_build_keeps_alignment_and_size(self):
        m = Msbt.parse(make_msbt(["A", "B"], [u16("a") + b"\0\0", u16("b") + b"\0\0"]))
        m.set_text("A", u16("가나다라마바사") + b"\0\0")
        out = m.build()
        self.assertEqual(len(out) % 16, 0)
        self.assertEqual(struct.unpack(">I", out[0x12:0x16])[0], len(out))
        self.assertEqual(Msbt.parse(out).by_label()["A"], u16("가나다라마바사") + b"\0\0")


if __name__ == "__main__":
    unittest.main()
