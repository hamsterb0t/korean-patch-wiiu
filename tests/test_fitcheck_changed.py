"""tools/fitcheck_changed.py: changed-label selection from git (temporary repo, synthetic tables),
result rows from a synthetic fitcheck report, and fitcheck.py --only. No Nintendo files, no oead.
Run: python -I -m unittest discover -s tests"""
import contextlib
import io
import json
import subprocess
import sys
import tempfile
import types
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import fitcheck_changed as fc  # noqa: E402

MSBT = "LayoutMessage.sarc/Body/Common/Dlg/Dlg.msbt"


def table(strings: dict, title="00050010/10040000") -> str:
    return json.dumps({"source": "test", "title": title,
                       "strings": {m: {k: {"ko": v} for k, v in labs.items()} for m, labs in strings.items()}},
                      ensure_ascii=False)


def git(repo, *args):
    subprocess.run(["git", "-C", str(repo), "-c", "user.name=t", "-c", "user.email=t@example.invalid",
                    "-c", "commit.gpgsign=false", *args], check=True, capture_output=True)


class GitRepoTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.repo = Path(self.tmp.name)
        tr = self.repo / "translations"
        (tr / "apps").mkdir(parents=True)
        (tr / "regional").mkdir()
        self.sys = tr / "00050010-10040000.ko.json"
        self.sys.write_text(table({MSBT: {"T_00": "그대로", "T_01": "예전 문장", "T_02": "지울 줄"}}), encoding="utf-8")
        (tr / "apps" / "browser.ko.json").write_text(table({"message/{L}/x.msbt": {"A": "앱"}}), encoding="utf-8")
        (tr / "glossary.json").write_text("{}", encoding="utf-8")
        git(self.repo, "init", "-q")
        git(self.repo, "add", "-A")
        git(self.repo, "commit", "-q", "-m", "base")
        git(self.repo, "tag", "base")
        # working tree: one changed, one added, one removed, an app change, a new regional table
        self.sys.write_text(table({MSBT: {"T_00": "그대로", "T_01": "새 문장\n둘째 줄", "T_03": "추가"}}),
                            encoding="utf-8")
        (tr / "apps" / "browser.ko.json").write_text(table({"message/{L}/x.msbt": {"A": "앱 바뀜"}}),
                                                       encoding="utf-8")
        (tr / "regional" / "00050010-10049000.ko.json").write_text(table({MSBT: {"R": "지역"}}), encoding="utf-8")

    def tearDown(self):
        self.tmp.cleanup()

    def test_working_tree(self):
        rows = fc.changed_labels(self.repo, "base")
        got = {(r["file"], r["label"]): (r["old"], r["ko"], r["system"]) for r in rows}
        self.assertEqual(got, {
            ("translations/00050010-10040000.ko.json", "T_01"): ("예전 문장", "새 문장\n둘째 줄", True),
            ("translations/00050010-10040000.ko.json", "T_03"): (None, "추가", True),
            ("translations/apps/browser.ko.json", "A"): ("앱", "앱 바뀜", False),
            ("translations/regional/00050010-10049000.ko.json", "R"): (None, "지역", True),
        })

    def test_two_refs(self):
        git(self.repo, "add", "-A")
        git(self.repo, "commit", "-q", "-m", "head")
        git(self.repo, "tag", "head")
        self.sys.write_text(table({MSBT: {"T_00": "작업 트리만"}}), encoding="utf-8")  # must be ignored
        rows = fc.changed_labels(self.repo, "base", "head")
        self.assertEqual(sorted(r["label"] for r in rows), ["A", "R", "T_01", "T_03"])
        self.assertEqual(fc.changed_labels(self.repo, "head", "head"), [])

    def test_list_cli(self):
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            code = fc.main(["--repo", str(self.repo), "--base", "base", "--list"])
        self.assertEqual(code, 0)
        text = out.getvalue()
        self.assertIn("바뀐 번역 4줄 (fitcheck 대상 3줄)", text)
        self.assertIn("Dlg:T_01", text)
        self.assertIn("새 문장/둘째 줄", text)
        self.assertIn("대상 아님", text)

    def test_bad_ref(self):
        with self.assertRaises(SystemExit):
            fc.changed_labels(self.repo, "no-such-ref")


class PureTest(unittest.TestCase):
    def test_is_system(self):
        self.assertTrue(fc.is_system("translations/00050010-10040000.ko.json"))
        self.assertTrue(fc.is_system("translations/overlay/00050030-1001500a.ko.json"))
        self.assertTrue(fc.is_system("translations/regional/00050010-10049000.ko.json"))
        self.assertFalse(fc.is_system("translations/apps/browser.ko.json"))
        self.assertFalse(fc.is_system("translations/manual/chat.ko.json"))
        self.assertFalse(fc.is_system("translations/apps/00050010-10040000.ko.json"))

    def test_flatten_shapes(self):
        t = {"strings": {"a.msbt": {"x": {"ko": "가", "status": "v2"}, "y": "나", "z": {"status": "todo"}},
                         "bad": []}}
        self.assertEqual(fc.flatten(t), {("a.msbt", "x"): "가", ("a.msbt", "y"): "나"})

    def test_results(self):
        ch = lambda label, system=True: {"file": "translations/00050010-10040000.ko.json", "msbt": MSBT,  # noqa: E731
                                         "label": label, "ko": "글", "old": None, "system": system}
        changes = [ch("W"), ch("H"), ch("OK"), ch("U"), ch("MISS"), ch("APP", False)]
        report = {"issues": [
            {"msbt": MSBT, "label": "W", "kind": "width", "ratio": 1.125, "orig_ratio": 0.9},
            {"msbt": MSBT, "label": "H", "kind": "height", "ratio": 1.5, "orig_ratio": 1.0},
            {"msbt": MSBT, "label": "H", "kind": "glyph", "chars": "똠"},
        ], "checked": [{"msbt": MSBT, "label": k, "linked": k != "U"} for k in ("W", "H", "OK", "U")]}
        rows = {r["label"]: r for r in fc.results(changes, report)}
        self.assertEqual(rows["W"]["result"], "넘침: width +12.5% (원문 90%)")
        self.assertIn("height +50.0%", rows["H"]["result"])
        self.assertIn("glyph 똠", rows["H"]["result"])
        self.assertTrue(rows["W"]["bad"] and rows["H"]["bad"])
        self.assertEqual(rows["OK"]["result"], "OK(글상자)")
        self.assertEqual(rows["U"]["result"], "OK(상자 없음, 원문 비교)")
        self.assertTrue(rows["MISS"]["result"].startswith("확인 못 함"))
        self.assertEqual(rows["APP"]["result"], "대상 아님(앱·설명서)")
        self.assertFalse(any(rows[k]["bad"] for k in ("OK", "U", "MISS", "APP")))


class OnlyFilterTest(unittest.TestCase):
    def test_load_only(self):
        try:
            import oead  # noqa: F401
        except ImportError:  # bflyt imports oead only for SARC/Yaz0, never used here
            sys.modules.setdefault("oead", types.ModuleType("oead"))
        import fitcheck
        with tempfile.TemporaryDirectory() as td:
            p = Path(td) / "only.json"
            p.write_text(json.dumps([{"msbt": MSBT, "label": "T_01", "title": "x"},
                                     {"msbt": MSBT, "label": "T_03"}]), encoding="utf-8")
            self.assertEqual(fitcheck.load_only(p), {(MSBT, "T_01"), (MSBT, "T_03")})


if __name__ == "__main__":
    unittest.main()
