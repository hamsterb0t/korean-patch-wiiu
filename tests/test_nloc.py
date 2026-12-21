"""Synthetic tests for tools/nloc.py (Wii U Chat string tables; no Nintendo data).
Run: python -I -m unittest discover -s tests"""
import collections
import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import nloc  # noqa: E402


def make(strings: dict[int, str]) -> tuple[bytes, bytes]:
    pool, ents = b"", []
    for h, s in strings.items():
        ents.append(struct.pack(">II", h, len(pool) // 2))
        pool += s.encode("utf-16-be") + b"\0\0"
    body = b"NLOC" + struct.pack(">IIII", 1, 0x1234, len(strings), 1) + b"".join(ents) + pool
    head = bytearray(0x200)
    head[0:4] = b"\x12\x02\x70\x20"
    head[4:8] = struct.pack(">I", len(body))
    total = -(-(0x200 + len(body)) // 0x200) * 0x200
    data = bytes(head) + body + bytes(total - 0x200 - len(body))
    dic = bytearray(192)
    dic[0x68:0x6C] = struct.pack(">I", -(-len(body) // 0x40) * 0x40)
    dic[0x74:0x78] = struct.pack(">I", total)
    return data, bytes(dic)


class NlocTest(unittest.TestCase):
    def test_roundtrip_identical(self):
        data, dic = make({0x10: "Back", 0x20: "{0} is calling.", 0x30: "{ts:1.1}ONLINE{/ts}"})
        t = nloc.Nloc.parse(data)
        self.assertEqual(t.texts()["00000020"], "{0} is calling.")
        self.assertEqual(t.build(dic), (data, dic))

    def test_grow_updates_sizes(self):
        data, dic = make({0x10: "Back", 0x20: "x"})
        t = nloc.Nloc.parse(data)
        t.set_text("00000020", "가" * 400)
        nd, ndc = t.build(dic)
        self.assertEqual(len(nd) % 0x200, 0)
        self.assertEqual(struct.unpack(">I", ndc[0x74:0x78])[0], len(nd))
        size = struct.unpack(">I", nd[4:8])[0]
        self.assertEqual(struct.unpack(">I", ndc[0x68:0x6C])[0], -(-size // 0x40) * 0x40)
        self.assertEqual(nloc.Nloc.parse(nd).texts(), {"00000010": "Back", "00000020": "가" * 400})

    def patch(self, orig: str, entry: dict, lang: str):
        t = nloc.Nloc.parse(make({0x10: orig})[0])
        st, left = collections.Counter(), []
        nloc.patch(t, {"00000010": entry}, lang, st, left, "t")
        return t.texts()["00000010"], st

    def test_variants(self):
        e = {"ko": "　", "ko_US": "로비", "ko_EU": "로비 "}
        self.assertEqual(self.patch("Lobby", e, "english")[0], "로비")
        self.assertEqual(self.patch("Lobby", e, "german")[0], "로비 ")
        self.assertEqual(self.patch("jap LOBBY", e, "japanese")[0], "　")

    def test_value_mismatch_keeps_original(self):
        out, st = self.patch("{0} is calling.", {"ko": "착신입니다!"}, "english")
        self.assertEqual(out, "{0} is calling.")
        self.assertEqual(st["tag_mismatch"], 1)

    def test_placeholder_takes_values_and_keep(self):
        self.assertEqual(self.patch("jap NINTENDO_NETWORK_ID_PREFIX", {"ko": "ID: {0}"}, "japanese")[0], "ID: {0}")
        out, st = self.patch("eng HELP_CONTROL_STICK", {"keep": True}, "english")
        self.assertEqual(out, "eng HELP_CONTROL_STICK")
        self.assertEqual(st["korean"], 1)

    def test_no_letters_untouched(self):
        out, st = self.patch("{clr:264347}{0}{clr:pop}-{1}", {"ko": "x"}, "japanese")
        self.assertEqual(st["no_text"], 1)

    def test_unknown_markup_rejected(self):
        self.assertFalse(nloc.tags_ok("Back", "{b}뒤로"))
        self.assertFalse(nloc.tags_ok("{ts:1}A{/ts}", "{ts:1}가"))
        self.assertTrue(nloc.tags_ok("{clr:FFFFFF}Bye{clr:pop}", "{clr:FFFFFF}또 만나요!{clr:pop}"))

    def test_markup_order_and_lone_braces(self):
        # same counts, wrong order: the count-only check used to accept these
        self.assertFalse(nloc.tags_ok("{ts:1}A{/ts}", "{/ts}가{ts:1}"))
        self.assertFalse(nloc.tags_ok("{clr:FFFFFF}A{clr:pop}", "{clr:pop}가{clr:FFFFFF}"))
        self.assertFalse(nloc.tags_ok("A", "가}"))
        self.assertFalse(nloc.tags_ok("A", "{가"))
        self.assertTrue(nloc.tags_ok("{ts:1.1}{clr:B7B7B7}A{clr:pop}{/ts}", "{ts:1.1}{clr:B7B7B7}가{clr:pop}{/ts}"))
        self.assertTrue(nloc.markup_balanced("{ts:0.9}가{/ts}{p}{ts:1}나{/ts}"))
        self.assertFalse(nloc.markup_balanced("{ts:0.9}가{ts:1}나{/ts}"))


if __name__ == "__main__":
    unittest.main()
