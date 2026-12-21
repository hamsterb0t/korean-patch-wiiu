"""번역표 검사기(tools/trcheck.py) 시험 + 저장소 번역표 전체 검사. Nintendo 데이터·oead 없이 돈다."""
import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import trcheck as T  # noqa: E402


def rules(text, kind="msbt", group="Body/A.msbt", label="T00", file="00050010-10040000.ko.json", variant="ko"):
    it = T.Item(file, group, label, variant, text, kind)
    return sorted({f.rule for f in T.check_item(it) if not T.allowed(f)})


class Markup(unittest.TestCase):
    def test_msbt(self):
        self.assertEqual(rules("{0:2:0050}가나다.{0:2:0064}"), [])
        self.assertIn("markup", rules("{0:2:005}"))            # 홀수 hex
        self.assertIn("markup", rules("가나 {0:2:0050"))        # 안 닫힌 중괄호
        self.assertIn("markup", rules("가나 }"))
        self.assertIn("markup", rules("가나{/0:3}"))            # 여는 태그 없는 닫는 태그
        self.assertEqual(rules("{0:3:0000}가나{/0:3}"), [])
        self.assertEqual(rules("{{중괄호}} 그대로입니다."), [])

    def test_nloc(self):
        g = "content/art/FE/{L}.data"
        self.assertEqual(rules("{ts:1.1}가나다.{/ts}{p}{0} 님", "nloc", g), [])
        self.assertIn("markup", rules("{/ts}가나{ts:1.1}", "nloc", g))   # 순서가 거꾸로
        self.assertIn("markup", rules("{clr:FFFFFF}가나", "nloc", g))     # 안 닫힘
        self.assertIn("markup", rules("{bold}가나", "nloc", g))           # 모르는 태그

    def test_manual(self):
        g = "Page_001/TextBox_00"
        self.assertEqual(rules("[c:ff0000]주의[/c] [link]를 읽어 주십시오. [b:e040] [WUP-012]", "manual", g), [])
        self.assertIn("markup", rules("[c:ff0000]주의\n입니다.[/c]", "manual", g))   # 문단을 넘음
        self.assertIn("markup", rules("[/c]주의", "manual", g))
        self.assertIn("markup", rules("[b:0041]", "manual", g))                      # 사설 영역 아님
        self.assertIn("markup", rules("[link ]", "manual", g))

    def test_manual_one_marker_tab_per_paragraph(self):
        """\t 는 문단마다 한 번(글머리 끝). 전체 개수로 세면 둘째 글머리가 앞 문단에 붙은 것을 놓쳤다"""
        g = "Page_005/TextBox_11"
        self.assertEqual(rules("◆\t가나다.\n◆\t라마바.", "manual", g), [])
        self.assertEqual(rules("◆\t가나다\n라마바.", "manual", g), [])          # 글머리 없는 이어지는 문단
        self.assertIn("markup", rules("◆\t가나다. ◆\t라마바\n사아.", "manual", g))   # \n 이 밀림
        self.assertIn("markup", rules("◆\t가\t나", "manual", g))

    def test_manual_nested_colour_and_bad_tags(self):
        g = "Page_001/TextBox_00"
        self.assertIn("markup", rules("[c:ff0000]가[c:00ff00]나[/c]", "manual", g))
        self.assertEqual(rules("[c:ff000000000000ab]가[/c]", "manual", g), [])    # 16자리 색
        for bad in ("[img ]", "[c:ff00]가[/c]", "[b:e04]", "[/link]"):
            self.assertIn("markup", rules(bad + "가", "manual", g), bad)

    def test_msbt_markup_rejects_non_ascii_digits(self):
        self.assertIn("markup", rules("{０:３:}가나"))


class Style(unittest.TestCase):
    def test_kakko(self):
        self.assertEqual(rules("｢다음｣을 터치해 주십시오."), [])
        self.assertIn("kakko", rules("｢다음을 터치해 주십시오."))
        self.assertIn("kakko", rules("｢｢다음｣｣"))

    def test_punct(self):
        self.assertIn("punct", rules("완료했습니다。"))
        self.assertIn("punct", rules("「다음」"))
        self.assertIn("punct", rules("잠시만…"))
        self.assertIn("punct", rules("１번"))
        self.assertEqual(rules("？？？"), [])                      # 폭 측정용 더미
        self.assertEqual(rules("％％％％"), [])
        self.assertEqual(rules("・목록 ※주의 ■ 항목"), [])

    def test_kana_quoted_and_keyboard(self):
        self.assertIn("kana", rules("설정を 변경"))
        self.assertEqual(rules("탁점(゛)과 ｢っ｣ 입력"), [])
        self.assertEqual(rules("かな", group="LayoutMessage.sarc/Body/Common/SWKBD/KeyTop/KeyTop.msbt"), [])

    def test_haeyo(self):
        self.assertIn("haeyo", rules("다운로드했어요."))
        self.assertIn("haeyo", rules("확인해 주세요!"))
        self.assertEqual(rules("아니요"), [])
        self.assertEqual(rules("인터넷 접속이 필요\n합니다."), [])
        surf = "content/initial.oma | message/{L}/surf.msbt"
        self.assertEqual(rules("검색해 봐요!", "msbt", surf, "Balloon_Common02", "apps/browser.ko.json"), [])
        self.assertIn("haeyo", rules("검색해 봐요!", "msbt", surf, "Dialog_X", "apps/browser.ko.json"))

    def test_var_particle(self):
        self.assertIn("var-particle", rules("{2:9:00000000}를 삭제하시겠습니까?"))
        self.assertIn("var-particle", rules("｢%ls｣로 설정했습니다."))
        self.assertIn("var-particle", rules("{0}이 접속했습니다.", "nloc", "content/art/FE/{L}.data"))
        self.assertEqual(rules("{2:9:00000000} 님과 친구가 되었습니다."), [])
        self.assertEqual(rules("{1:2:0000}개 이상"), [])
        self.assertEqual(rules("{0:2:0050}을지로"), [])           # 글자 크기 태그는 변수가 아님

    def test_paren_particle(self):
        self.assertIn("paren-particle", rules("｢%ls｣(으)로 설정했습니다."))
        self.assertIn("paren-particle", rules("이름(을)를 입력"))

    def test_latin_particle(self):
        self.assertEqual(rules("Mii를 HOME 버튼을 ON으로 URL로 Wii U가 GamePad와 ID는"), [])
        for bad in ("Mii을", "GamePad과", "HOME를", "ON로", "URL으로", "TV은", "Wii U이 "):
            self.assertIn("latin-particle", rules(bad), bad)

    def test_kakko_particle(self):
        for ok in ("｢다음｣을 터치", "｢설정｣으로", "｢수신 안 함｣으로 설정", "｢어느새 통신｣을", "｢동의함｣을",
                   "｢그만두기｣를", "｢다음 파일｣로", "｢Wii U 메뉴｣로", "｢OK｣를", "｢설정｣과 ｢취소｣는"):
            self.assertNotIn("kakko-particle", rules(ok), ok)
        for bad in ("｢수신 안 함｣로 설정했습니다.", "｢다음｣를", "｢그만두기｣을", "｢파일｣으로", "｢설정｣와", "｢메뉴｣이"):
            self.assertIn("kakko-particle", rules(bad), bad)

    def test_spacing_glossary_company(self):
        self.assertIn("spacing", rules("SD카드를 꽂아 주십시오."))
        self.assertIn("spacing", rules("닌텐도 e 숍"))
        self.assertEqual(rules("SD 카드, 사용설명서, 닌텐도 e숍"), [])
        for bad in ("아니오", "세이브 데이터", "소프트를", "기동합니다", "오류", "텔레비전"):
            self.assertIn("glossary", rules(bad), bad)
        self.assertEqual(rules("사용자 ID, 최종 사용자 사용권 계약, 소프트웨어"), [])
        self.assertIn("company", rules("한국닌텐도 고객지원센터"))
        self.assertIn("company", rules("www.nintendo.co.kr"))

    def test_double_space_manual_only(self):
        self.assertIn("double-space", rules("새는  건전지", "manual", "Page_000/TextBox_00"))
        self.assertEqual(rules("신호 타입: {1:0:00}  (가)"), [])   # MSBT 정렬 공백은 둔다


class Copies(unittest.TestCase):
    def test_surf_copies_must_match(self):
        surf = "content/initial.oma | message/{L}/surf.msbt"
        with tempfile.TemporaryDirectory() as d:
            p = Path(d) / "apps"
            p.mkdir()
            for app, ko in (("browser", "검색 엔진"), ("eshop", "검색 엔진"), ("miiverse", "검색엔진")):
                (p / f"{app}.ko.json").write_text(json.dumps({"strings": {surf: {"Config_Engine": {"ko": ko}}}},
                                                             ensure_ascii=False), encoding="utf-8")
            found = T.run(Path(d))
        self.assertEqual([(f.rule, f.item.file) for f in found], [("copy-sync", "apps/miiverse.ko.json")])


class RegionalHashTable(unittest.TestCase):
    """translations/regional/<언어>.ko.json: strings 묶음 없이 {해시: 한국어}"""

    def run_table(self, data):
        with tempfile.TemporaryDirectory() as d:
            (Path(d) / "regional").mkdir()
            (Path(d) / "regional/UsFrench.ko.json").write_text(json.dumps(data), encoding="utf-8")
            return [(f.rule, f.item.label) for f in T.run(Path(d))]

    def test_flat_table_is_checked(self):
        self.assertEqual(self.run_table({"0" * 16: "설정을 저장했습니다."}), [])
        self.assertEqual(self.run_table({"0" * 16: "저장했어요.", "1" * 16: "{0:2:0050"}),
                         [("haeyo", "0" * 16), ("markup", "1" * 16)])

    def test_unknown_shape_is_reported(self):
        self.assertEqual(self.run_table({"title": {"ko": "설정"}}), [("format", "title")])


class Repository(unittest.TestCase):
    def test_translation_tables_pass(self):
        found = T.run(ROOT / "translations")
        self.assertEqual([], [f"{f.rule} {f.item.file} {f.item.key}: {f.msg}" for f in found])

    def test_all_kinds_seen(self):
        kinds = {it.kind for it in T.load_items(ROOT / "translations")}
        self.assertEqual(kinds, {"msbt", "nloc", "manual"})


class Console(unittest.TestCase):
    """출력이 파이프·파일이면(Git Bash 포함) 한국어 Windows의 파이썬은 cp949로 쓴다: ｢ ｣ · 긴 줄표가 없어 죽었다"""

    def run_tool(self, tool, *args):
        env = {**os.environ, "PYTHONIOENCODING": "cp949"}
        return subprocess.run([sys.executable, str(ROOT / "tools" / tool), *args], capture_output=True, env=env)

    def test_findings_with_kakko(self):
        with tempfile.TemporaryDirectory() as d:
            (Path(d) / "00050010-10040000.ko.json").write_text(
                json.dumps({"strings": {"Body/A.msbt": {"T00": {"ko": "｢수신 안 함｣로 바꿉니다."}}}}, ensure_ascii=False), encoding="utf-8")
            r = self.run_tool("trcheck.py", "--translations", d)
            self.assertEqual((r.returncode, r.stderr), (1, b""))
            self.assertIn("함｣로", r.stdout.decode("utf-8"))

    def test_help(self):
        for tool in ("trcheck.py", "kpkg.py", "kpkg_diff.py"):
            r = self.run_tool(tool, "--help")
            self.assertEqual((r.returncode, r.stderr), (0, b""), tool)


if __name__ == "__main__":
    unittest.main()
