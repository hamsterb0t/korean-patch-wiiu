"""Synthetic tests for tools/apps.py (no Nintendo data).  Run: python -I -m unittest discover -s tests"""
import collections
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
sys.path.insert(0, str(Path(__file__).resolve().parent))
import apps  # noqa: E402
from msbt import Msbt, from_markup, to_markup  # noqa: E402
from test_msbt import make_msbt  # noqa: E402


class TemplateTest(unittest.TestCase):
    def test_language_folders(self):
        self.assertEqual(apps.template(["content/message/US_French/scope.msbt.zlb"]),
                         ("content/message/{L}/scope.msbt.zlb", "US_French"))
        self.assertEqual(apps.template(["content/00/drmapp.arc", "message/JP_Japanese/DRMApp.msbt.zlb"]),
                         ("content/00/drmapp.arc | message/{L}/DRMApp.msbt.zlb", "JP_Japanese"))
        self.assertEqual(apps.template(["content/Cafe/EU/German/wagonU.msbt"]),
                         ("content/Cafe/{L}/wagonU.msbt", "EU_German"))
        self.assertIsNone(apps.template(["content/common/layout.arc", "a.msbt"]))


class PatchTest(unittest.TestCase):
    def patch(self, orig: str, entry: dict, lang: str = "EU_German"):
        m = Msbt.parse(make_msbt(["L"], [from_markup(orig)]))
        st, left = collections.Counter(), []
        apps.patch_msbt(m, {"L": entry}, lang, st, left, "t")
        return to_markup(m.by_label()["L"]), st

    def test_variant_and_value_tags(self):
        out, st = self.patch("Noch {1:0:} Tage", {"ko": "남은 {1:0:}일", "ko_EU": "앞으로 {1:0:}일"})
        self.assertEqual(out, "앞으로 {1:0:}일")
        self.assertEqual(st["korean"], 1)

    def test_language_font_size_tags_ignored(self):
        # German adds its own size tags; the Korean (without them) is still used
        out, st = self.patch("{0:2:0062}Verbleibende Zeit:{0:2:0064}", {"ko": "남은 시간:"})
        self.assertEqual(out, "남은 시간:")

    def test_value_tag_mismatch_keeps_original(self):
        out, st = self.patch("Noch {1:0:} Tage", {"ko": "남은 날"})
        self.assertEqual(out, "Noch {1:0:} Tage")
        self.assertEqual(st["tag_mismatch"], 1)


class Sa01Test(unittest.TestCase):
    def make(self, files: list[tuple[str, bytes]], align: int = 0x40, base: int = 0x100) -> bytes:
        import struct
        offs, body = [], b""
        for _, d in files:
            body += b"0" * (-len(body) % align)
            offs.append(len(body))
            body += d
        body += b"0" * (-len(body) % align)
        names = b"".join(n.encode() + b"\0" for n, _ in files)
        head = b"SA01" + struct.pack(">II", len(files), base) + struct.pack(f">{len(files)}I", *offs) \
            + struct.pack(f">{len(files)}I", *(len(d) for _, d in files)) + names
        return head + b"0" * (base - len(head)) + body

    def test_identity_and_resize(self):
        import container
        files = [("a/x.msbt", b"A" * 0x50), ("b/y.arc", b"B" * 0x10), ("c/z.bin", b"C" * 0x41)]
        d = self.make(files)
        self.assertEqual(container.sa01_repack(d, {}), d)
        out = container.sa01_repack(d, {"b/y.arc": b"Y" * 0x90})
        self.assertEqual(out, self.make([files[0], ("b/y.arc", b"Y" * 0x90), files[2]]))
        self.assertEqual(container.get(out, ["c/z.bin"]), b"C" * 0x41)


if __name__ == "__main__":
    unittest.main()
