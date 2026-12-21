"""build_pack.py: per-language tables and one erreula.pack for every region. Synthetic data only."""
import contextlib
import hashlib
import io
import json
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
sys.path.insert(0, str(Path(__file__).resolve().parent))
import build_pack  # noqa: E402
from msbt import Msbt, from_markup, load_regional, regional_ko, to_markup  # noqa: E402
from test_msbt import make_msbt  # noqa: E402

oead = build_pack.oead
PLAIN = "Insert the disc."
OWN = "Insert {1:1:0000000000000000} and{0:4:} wait."  # this language's sentence has a tag the Japanese one lacks


def key(markup: str) -> str:
    return hashlib.sha1(markup.encode("utf-8")).hexdigest()[:16]


class RegionalLookup(unittest.TestCase):
    def test_only_when_the_tags_fit(self):
        raw = from_markup(OWN)
        good = OWN.replace("Insert", "넣기").replace("wait", "대기")
        self.assertEqual(regional_ko(raw, True, {key(OWN): good}), from_markup(good))
        self.assertIsNone(regional_ko(raw, True, {key(OWN): "태그 없음"}))
        self.assertIsNone(regional_ko(raw, True, {key(PLAIN): good}))
        self.assertIsNone(regional_ko(raw, True, {}))

    def test_missing_table(self):
        self.assertEqual(load_regional(Path(__file__).parent, "XxNone"), {})


@unittest.skipIf(oead is None, "oead 필요")
class Packs(unittest.TestCase):
    LANGS = ("JpJapanese", "UsFrench", "EuGerman")

    def pack(self, kind: str) -> bytes:
        def sarc(files):
            w = oead.SarcWriter(oead.Endianness.Big)
            for n, d in files.items():
                w.files[n] = d
            return bytes(w.write()[1])
        msbt = make_msbt(["A", "B"], [from_markup(PLAIN), from_markup(OWN)])
        szs = bytes(oead.yaz0.compress(sarc({"Dlg/T.msbt": msbt}), data_alignment=0x100))
        return sarc({f"{lang}/{build_pack.INNER[kind]}": szs for lang in self.LANGS})

    def texts(self, pack: bytes, kind: str, lang: str) -> list[str]:
        szs = bytes(oead.Sarc(pack).get_file(f"{lang}/{build_pack.INNER[kind]}").data)
        d = bytes(oead.Sarc(oead.yaz0.decompress(szs)).get_file("Dlg/T.msbt").data)
        return [to_markup(x) for x in Msbt.parse(d).by_label().values()]

    def build(self, t: Path, name: str, *langs: str) -> dict[str, bytes]:
        args = ["build_pack.py", "--hbm", str(t / "hbm.pack"), "--erreula", str(t / "err.pack"),
                "--translations", str(t / "tr/pack"), "--out", str(t / name)]
        for lang in langs:
            args += ["--lang", lang]
        for lang in self.LANGS:
            args += ["--erreula-lang", lang]
        stdout = io.TextIOWrapper(io.BytesIO(), encoding="utf-8")
        with mock.patch.object(sys, "argv", args), contextlib.redirect_stdout(stdout):
            self.assertEqual(build_pack.main(), 0)
        return {f.name: f.read_bytes() for f in (t / name).rglob("*.pack")}

    def test_own_wording_and_one_result_for_every_region(self):
        own = OWN.replace("Insert", "넣기").replace("wait", "대기")
        with tempfile.TemporaryDirectory() as tmp:
            t = Path(tmp)
            (t / "tr/pack").mkdir(parents=True)
            (t / "tr/regional").mkdir()
            table = {"strings": {"Dlg/T.msbt": {"A": {"ko": "디스크"}, "B": {"ko": "태그 다름"}}}}
            for k in ("hbm", "erreula"):
                (t / f"tr/pack/{k}.ko.json").write_text(json.dumps(table), encoding="utf-8")
            (t / "tr/pack/meta.ko.json").write_text('{"strings": {}}', encoding="utf-8")
            (t / "tr/regional/UsFrench.ko.json").write_text(json.dumps({key(OWN): own}), encoding="utf-8")
            (t / "hbm.pack").write_bytes(self.pack("hbm"))
            (t / "err.pack").write_bytes(self.pack("erreula"))
            us, eu = self.build(t, "us", "UsFrench"), self.build(t, "eu", "EuGerman")
            # HOME Menu: only the region's languages; French has its own sentence, German keeps the original
            self.assertEqual(self.texts(us["Hbm.pack"], "hbm", "UsFrench"), ["디스크", own])
            self.assertEqual(self.texts(us["Hbm.pack"], "hbm", "EuGerman"), [PLAIN, OWN])
            self.assertEqual(self.texts(eu["Hbm.pack"], "hbm", "EuGerman"), ["디스크", OWN])
            # error viewer: the same file on every console, so the three builds must give the same result
            self.assertEqual(us["erreula.pack"], eu["erreula.pack"])
            self.assertEqual(self.texts(us["erreula.pack"], "erreula", "JpJapanese"), ["디스크", OWN])


if __name__ == "__main__":
    unittest.main()
