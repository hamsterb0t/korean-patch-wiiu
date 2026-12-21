"""MSBT tokenizer/markup edge cases (tools/msbt.py) on synthetic strings — no oead, no Nintendo data.

Pins the behaviour: from_markup raises ValueError on a bad tag, and tokenize reports
(never raises on) a cut tag header, cut params, a cut end tag, an odd trailing byte, bytes after the
terminator and a missing terminator. Plus a fixed-seed property test: tokens -> bytes -> markup -> bytes.
Run: python -I -m unittest discover -s tests"""
import random
import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from msbt import Token, encode, from_markup, repair, tag_signature, to_markup, tokenize, visible_text  # noqa: E402


def u16(s: str, be: bool = True) -> bytes:
    return s.encode("utf-16-be" if be else "utf-16-le")


def tag(g: int, t: int, params: bytes, be: bool = True) -> bytes:
    return struct.pack((">" if be else "<") + "HHHH", 0x0E, g, t, len(params)) + params


def end(g: int, t: int, be: bool = True) -> bytes:
    return struct.pack((">" if be else "<") + "HHH", 0x0F, g, t)


class TokenizeProblems(unittest.TestCase):
    """every structural problem is reported as text; tokenize never raises"""

    def probs(self, raw: bytes, be: bool = True) -> list:
        return tokenize(raw, be)[1]

    def test_clean_strings(self):
        for be in (True, False):
            self.assertEqual(self.probs(b"\0\0", be), [])
            self.assertEqual(self.probs(u16("가", be) + tag(0, 3, b"\0\x01", be) + end(0, 3, be) + b"\0\0", be), [])
            self.assertEqual(self.probs(tag(1, 1, b"", be) + b"\0\0", be), [])         # tag without params

    def test_empty_is_missing_terminator(self):
        self.assertEqual(self.probs(b""), ["missing terminator"])
        self.assertEqual(self.probs(u16("가")), ["missing terminator"])

    def test_odd_trailing_byte(self):
        for be in (True, False):
            self.assertEqual(self.probs(u16("가", be) + b"\x01", be), ["odd byte at the end", "missing terminator"])
        self.assertEqual(self.probs(b"\x00"), ["odd byte at the end", "missing terminator"])

    def test_bytes_after_terminator(self):
        self.assertEqual(self.probs(u16("a") + b"\0\0" + u16("b")), ["2 bytes after terminator"])
        self.assertEqual(self.probs(u16("a") + b"\0\0\0"), ["1 bytes after terminator"])   # odd one counted here

    def test_cut_tag_header(self):
        for cut in range(2, 8):                       # 0x0E alone .. one byte short of the 8-byte header
            raw = u16("a") + tag(2, 9, b"\0\0")[:cut]
            toks, probs = tokenize(raw)
            self.assertIn("missing terminator", probs, cut)
            self.assertTrue("tag header truncated" in probs or "odd byte at the end" in probs, (cut, probs))
            self.assertEqual(toks[0].text, "a")

    def test_params_longer_than_string(self):
        raw = u16("a") + struct.pack(">HHHH", 0x0E, 2, 9, 8) + b"\0\1"
        toks, probs = tokenize(raw)
        self.assertEqual(probs, ["tag 2:9 declares 8 param bytes, only 2 left", "missing terminator"])
        self.assertEqual(toks[-1].params, b"\0\1")    # what is there is kept

    def test_params_swallow_terminator(self):
        """the 2022 tool's bug: the last tag's declared size runs over the string's 00 00"""
        raw = u16("a") + struct.pack(">HHHH", 0x0E, 1, 1, 4) + b"\0\0" + b"\0\0"
        self.assertEqual(self.probs(raw), ["tag 1:1 params swallow the terminator", "missing terminator"])

    def test_cut_end_tag(self):
        for cut in (2, 4):
            for be in (True, False):
                raw = u16("a", be) + end(0, 3, be)[:cut]
                toks, probs = tokenize(raw, be)
                self.assertEqual(probs, ["end tag truncated", "missing terminator"], (cut, be))
                self.assertEqual([t.kind for t in toks], ["text"])
        _, probs = tokenize(u16("a") + end(0, 3)[:5])   # 5 bytes: end tag cut and an odd length
        self.assertIn("end tag truncated", probs)

    def test_helpers_survive_broken_strings(self):
        broken = [b"", b"\x00", u16("a") + end(0, 3)[:4], u16("a") + tag(1, 1, b"\0\0")[:5],
                  u16("a") + struct.pack(">HHHH", 0x0E, 1, 1, 30), u16("a") + b"\0\0" + u16("b")]
        for raw in broken:
            visible_text(raw)
            tag_signature(raw)
            to_markup(raw)

    def test_little_endian_matches_big(self):
        cases = [lambda be: u16("a", be) + end(0, 3, be)[:4],
                 lambda be: u16("a", be) + b"\x01",
                 lambda be: u16("a", be) + struct.pack((">" if be else "<") + "HHHH", 0x0E, 2, 9, 8) + b"\0\1"]
        for mk in cases:
            self.assertEqual(self.probs(mk(True), True), self.probs(mk(False), False))


class MarkupErrors(unittest.TestCase):
    def test_bad_tags_raise_valueerror(self):
        bad = ["{", "{}", "가{", "{0}", "{0:1}", "{0:1:0g}", "{0:1:0}", "{/0:1:00}", "{/0}", "{ 0:1:}",
               "{0 :1:}", "{-1:0:}", "{0:65536:}", "{65536:0:}", "{0x1:0:}", "}", "가}나", "{{}", "{0:1:}}}}"]
        for s in bad:
            with self.assertRaises(ValueError, msg=s):
                from_markup(s)

    def test_non_ascii_digits_are_not_a_tag(self):
        """fullwidth (IME) or other-script digits must not be read as a group/type number"""
        for s in ("{０:３:}", "{/０:３}", "{0:３:}", "{٣:1:}"):
            with self.assertRaises(ValueError, msg=s):
                from_markup(s)

    def test_message_names_position_and_tag(self):
        with self.assertRaisesRegex(ValueError, r"bad tag \{0:1\} at 2"):
            from_markup("가나{0:1}")
        with self.assertRaisesRegex(ValueError, r"unclosed '\{' at 1"):
            from_markup("가{0:1:")
        with self.assertRaisesRegex(ValueError, r"unbalanced '\}' at 1"):
            from_markup("가}")

    def test_limits_and_escapes(self):
        self.assertEqual(from_markup("{65535:65535:}"), tag(0xFFFF, 0xFFFF, b"") + b"\0\0")
        self.assertEqual(from_markup("{/65535:0}"), end(0xFFFF, 0) + b"\0\0")
        self.assertEqual(from_markup("{0:1:ABcd}"), tag(0, 1, b"\xab\xcd") + b"\0\0")   # hex in any case
        self.assertEqual(from_markup("{{{0:1:}}}"), u16("{") + tag(0, 1, b"") + u16("}") + b"\0\0")
        self.assertEqual(from_markup(""), b"\0\0")
        self.assertEqual(to_markup(u16("{}") + b"\0\0"), "{{}}")

    def test_surrogate_pairs_and_odd_params_roundtrip(self):
        raw = u16("😀") + tag(0, 4, b"\x01\x02\x03") + u16("가") + b"\0\0"   # odd param count shifts the rest
        self.assertEqual(tokenize(raw)[1], [])
        self.assertEqual(to_markup(raw), "😀{0:4:010203}가")
        self.assertEqual(from_markup(to_markup(raw)), raw)


def random_tokens(rnd: random.Random) -> list:
    alpha = "가나다abc {}:0/あ\U0001F600"
    toks = []
    for _ in range(rnd.randrange(0, 9)):
        k = rnd.random()
        if k < 0.4:
            toks.append(Token("text", "".join(rnd.choice(alpha) for _ in range(rnd.randrange(1, 6)))))
        elif k < 0.75:
            toks.append(Token("tag", group=rnd.choice([0, 1, 2, 3, 4, 0xFFFF]), type=rnd.randrange(0, 20),
                              params=bytes(rnd.randrange(256) for _ in range(rnd.randrange(0, 9)))))
        else:
            toks.append(Token("end", group=rnd.randrange(0, 5), type=rnd.randrange(0, 20)))
    return toks


class RoundTripProperty(unittest.TestCase):
    def test_tokens_bytes_markup_bytes(self):
        rnd = random.Random(20261212)
        for i in range(1500):
            toks = random_tokens(rnd)
            for be in (True, False):
                raw = encode(toks, be)
                back, probs = tokenize(raw, be)
                self.assertEqual(probs, [], (i, be))
                self.assertEqual(encode(back, be), raw, (i, be))
                s = to_markup(raw, be)
                self.assertEqual(from_markup(s, be), raw, (i, be, s))
                self.assertEqual(tag_signature(raw, be), [(t.group, t.type, len(t.params))
                                                          for t in toks if t.kind == "tag"])

    def test_repair_is_identity_on_clean_strings(self):
        rnd = random.Random(7)
        for _ in range(300):
            raw = encode(random_tokens(rnd))
            self.assertEqual(repair(raw, raw, {(1, 1): 8}), (raw, []))

    def test_tokenize_never_raises_on_random_bytes(self):
        rnd = random.Random(99)
        for _ in range(2000):
            n = rnd.randrange(0, 24)
            raw = bytes(rnd.choice([0, 0x0E, 0x0F, 0x41, 0xAC, 0xFF]) for _ in range(n))
            for be in (True, False):
                toks, probs = tokenize(raw, be)
                if not probs:   # a clean parse must re-encode to the same bytes
                    self.assertEqual(encode(toks, be), raw)


if __name__ == "__main__":
    unittest.main()
