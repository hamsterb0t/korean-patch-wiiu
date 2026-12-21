"""build_release.py: 국가·지역 이름 표(0005001B10052000)와 앱 이름 표 시험. 합성 자료만 쓴다."""
import contextlib
import hashlib
import io
import json
import re
import struct
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import build_release  # noqa: E402
from msbt import from_markup, to_markup  # noqa: E402


def slot(s: str) -> bytes:
    return s.encode("utf-16-be").ljust(0x80, b"\0")


def record(head: bytes, names: list, order: list, tail: bytes) -> bytes:
    return head + b"".join(map(slot, names)) + bytes(order) + tail


class CountryNames(unittest.TestCase):
    def check(self, country: bool):
        head, tail = (b"\x31" + b"\x22" * 11, b"\x33" * 32) if country else (b"\x31\x02\x00\x00", b"\x44" * 4)
        names = [f"n{i}" for i in range(16)]
        names[7] = "가나다"
        empty = record(head, ["x"] + [""] * 15, [9] * 16, tail)
        data = struct.pack(">I", 2) + record(head, names, list(range(16)), tail) + empty
        out = build_release.korean_names(data, country)
        want = struct.pack(">I", 2) + record(head, ["가나다"] * 16, [7] * 16, tail) + empty
        self.assertEqual(out, want)

    def test_region_file(self):
        self.check(False)

    def test_country_file(self):
        self.check(True)

    def test_bad_size(self):
        with self.assertRaises(ValueError):
            build_release.korean_names(b"\0" * 100, False)


class Tables(unittest.TestCase):
    def test_meta_names(self):
        meta = json.loads((ROOT / "translations/pack/meta.ko.json").read_text(encoding="utf-8"))["strings"]
        self.assertEqual(len(meta), 22)  # 9 + 13 앱
        for key, fields in meta.items():
            self.assertEqual(sorted(fields), ["longname_ja", "shortname_ja"], key)
            for e in fields.values():
                self.assertTrue(e["ko"].strip(), key)
                self.assertNotRegex(e["ko"], "[ぁ-ヿ一-鿿]", key)

    def test_pack_langs(self):
        self.assertEqual(len(build_release.PACK_LANGS), 13)


class RegionalLanguageTables(unittest.TestCase):
    """translations/regional/<Lang>.ko.json: {원문 마크업 sha1 앞 16자리: 한국어}. 원문은 담지 않는다."""

    def test_tables(self):
        files = [f for f in sorted((ROOT / "translations/regional").glob("*.ko.json")) if f.name[:2] in ("Us", "Eu")]
        self.assertEqual(len(files), 12)
        for f in files:
            for key, ko in json.loads(f.read_text(encoding="utf-8")).items():
                with self.subTest(table=f.name, key=key):
                    self.assertRegex(key, r"^[0-9a-f]{16}$")
                    self.assertRegex(ko, "[가-힣]")
                    raw = from_markup(ko)
                    self.assertEqual(to_markup(raw), ko)
                    # 크기·색을 바꾼 채 끝나면 안 된다
                    for tag, default in (("2", "0064"), ("3", "ffff")):
                        last = re.findall(r"\{0:" + tag + r":([0-9a-f]{4})\}", ko)
                        self.assertIn(last[-1] if last else default, (default,))

    def test_no_ambiguous_words(self):
        """이 표는 같은 원문이 나오는 모든 곳을 덮어쓴다. 자리마다 뜻이 다른 짧은 말("Non" = 아니요·취소·OFF…)은 넣지 않는다."""
        words = ("No", "Non", "Não", "Nee", "Nein", "Нет", "Yes", "Oui", "Sí", "Sì", "Sim", "Ja", "Да", "OK", "OFF", "ON")
        bad = {hashlib.sha1(w.encode("utf-8")).hexdigest()[:16]: w for w in words}
        for f in (ROOT / "translations/regional").glob("[UE]*.ko.json"):
            self.assertFalse([bad[k] for k in json.loads(f.read_text(encoding="utf-8")) if k in bad], f.name)


class MetaFromMlc(unittest.TestCase):
    """CDN 캐시에 없는 북미·유럽판 앱 이름은 --mlc에서 가져온다."""

    def test_usa_names(self):
        xml = ('<?xml version="1.0" encoding="utf-8"?>\n<menu>\n  <longname_en type="string" length="512">%s</longname_en>\n'
               '  <shortname_en type="string" length="256">%s</shortname_en>\n</menu>\n')
        with tempfile.TemporaryDirectory() as t:
            t = Path(t)
            for d in ("mlc/sys/title/00050010/10045100", "mlc/sys/title/00050030/1001510a", "cdn/0005001010047100/files"):
                (t / d / "meta").mkdir(parents=True)
                (t / d / "content").mkdir()
                (t / d / "meta/meta.xml").write_text(xml % ("x", "x"), encoding="utf-8")
            out = t / "out/storage_mlc"
            done = out / "sys/title/00050010/10047100/meta/meta.xml"  # 10047100은 build_pack.py가 먼저 썼다고 본다
            done.parent.mkdir(parents=True)
            done.write_text("build_pack", encoding="utf-8")
            with contextlib.redirect_stdout(io.StringIO()):
                build_release.system_data([t / "mlc", t / "cdn"], ROOT / "translations", "1", out)
            got = {f.parts[-3]: f.read_text(encoding="utf-8") for f in out.rglob("meta.xml")}
            self.assertEqual(got, {"10047100": "build_pack", "10045100": xml % (("본체 업데이트",) * 2),
                                   "1001510a": xml % (("친구 목록",) * 2)})

    def test_jpn_name_missing_from_orig(self):
        """--orig에 없고 CDN 캐시에만 있는 일본판 앱도 이름이 들어간다(build_pack.py는 --orig만 본다)"""
        with tempfile.TemporaryDirectory() as t:
            t = Path(t)
            xml = '<menu><longname_ja type="string" length="512">%s</longname_ja></menu>'
            (t / "orig").mkdir()
            (t / "cdn/0005001010045000/files/meta").mkdir(parents=True)
            (t / "cdn/0005001010045000/files/content").mkdir()
            (t / "cdn/0005001010045000/files/meta/meta.xml").write_text(xml % "x", encoding="utf-8")
            with contextlib.redirect_stdout(io.StringIO()):
                build_release.system_data([t / "orig", t / "cdn"], ROOT / "translations", "0", t / "out/storage_mlc")
            got = [f.read_text(encoding="utf-8") for f in (t / "out").rglob("meta.xml")]
            self.assertEqual(got, [xml % "본체 업데이트"])


if __name__ == "__main__":
    unittest.main()
