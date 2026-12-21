"""tools/lint.py rules (broken / tagdiff / missing / untranslated, original found case-insensitively) on
synthetic MSBTs. The SZS reader is replaced by a stand-in that treats each AllMessage.szs as one bare
MSBT, so this runs without oead (the real Yaz0/SARC walk is msbt.iter_msbt_in_szs and needs oead).
Run: python -I -m unittest discover -s tests"""
import contextlib
import io
import json
import struct
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
sys.path.insert(0, str(Path(__file__).resolve().parent))
import lint  # noqa: E402
from test_msbt import make_msbt, tag, u16  # noqa: E402


def fake_szs(data: bytes):
    yield "Message/Common.msbt", data


class LintTest(unittest.TestCase):
    def run_lint(self, ko: dict, ja: dict, ja_rel: str | None = None) -> dict:
        rel = "sys/title/00050010/10047000/content/Common/AllMessage.szs"
        with tempfile.TemporaryDirectory() as d:
            d = Path(d)
            for root, texts, r in (("ko", ko, rel), ("ja", ja, ja_rel or rel)):
                p = d / root / r
                p.parent.mkdir(parents=True)
                p.write_bytes(make_msbt(list(texts), list(texts.values())))
            keep, argv = lint.iter_msbt_in_szs, sys.argv
            lint.iter_msbt_in_szs = fake_szs
            sys.argv = ["lint", "--ko", str(d / "ko"), "--ja", str(d / "ja"), "--json", str(d / "r.json")]
            try:
                with contextlib.redirect_stdout(io.StringIO()):
                    self.assertEqual(lint.main(), 0)
            finally:
                lint.iter_msbt_in_szs, sys.argv = keep, argv
            return json.loads((d / "r.json").read_text(encoding="utf-8"))["00050010/10047000"]

    def test_rules(self):
        ja = {"A": u16("はい") + b"\0\0",
              "B": u16("x") + tag(0, 3, b"\0\1") + b"\0\0",
              "C": u16("消える") + b"\0\0",
              "D": u16("未翻訳") + b"\0\0",
              "E": u16("OK") + b"\0\0"}
        ko = {"A": u16("예") + b"\0\0",
              "B": u16("x") + tag(0, 3, b"\0\1\0\0") + b"\0\0",         # params length differs
              "D": u16("未翻訳") + b"\0\0",                               # same bytes, still Japanese
              "E": u16("OK") + b"\0\0",                                   # same bytes, nothing to translate
              "F": u16("끝") + struct.pack(">HHHH", 0x0E, 1, 1, 8)}       # cut tag, no terminator
        r = self.run_lint(ko, ja)
        self.assertEqual((r["ko"], r["ja"]), (5, 5))
        self.assertEqual([i["key"][1] for i in r["tagdiff"]], ["B"])
        self.assertEqual([i["key"][1] for i in r["missing"]], ["C"])
        self.assertEqual([i["key"][1] for i in r["untranslated"]], ["D"])
        self.assertEqual([i["key"][1] for i in r["broken"]], ["F"])
        self.assertIn("missing terminator", r["broken"][0]["problems"])

    def test_original_found_ignoring_case(self):
        ja = {"A": u16("はい") + b"\0\0"}
        r = self.run_lint({"A": u16("はい") + b"\0\0"}, ja,
                          ja_rel="SYS/TITLE/00050010/10047000/CONTENT/Common/AllMessage.szs")
        self.assertEqual(r["ja"], 1)
        self.assertEqual(len(r["untranslated"]), 1)


if __name__ == "__main__":
    unittest.main()
