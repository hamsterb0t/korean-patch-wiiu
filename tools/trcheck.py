"""번역표 자동 검사기: translations/ 아래 모든 *.ko.json 의 한국어 문자열을 문체 지침(docs/style-guide-ko.md)과
용어집(translations/glossary.json) 기준으로 검사한다. 원문(일본어)이 없어도 되는 검사만 한다.

표 종류별 마크업
  msbt    translations/*.ko.json, regional/, pack/, apps/(Wii U Chat 제외)  {g:t:hex} {/g:t}, 중괄호는 {{ }}
          regional/<언어>.ko.json 은 {원문 마크업 SHA-1 앞 16자리: 한국어} 한 겹(원문을 담지 않음)
  nloc    apps/chat.ko.json 의 content/art/FE/{L}.data                       {p} {0} {ts:1.1}..{/ts} {clr:RRGGBB}..{clr:pop}
  manual  manual/*.ko.json                                                   [c:rrggbb]..[/c] [link] [img] [b:e040] \\n \\t

규칙 (id: 내용)
  format         표 모양을 모름(strings 묶음도 언어별 해시표도 아님) — 모르는 표를 조용히 건너뛰지 않는다
  markup         마크업이 도구로 읽히지 않음(닫는 태그 짝, 모르는 태그, 잘린 태그, [b:] 가 사설 영역이 아님 등)
  kakko          ｢ ｣ 짝이 안 맞거나 겹침
  punct          전각 문장부호·괄호(。｡、？！：（）～ 등), 「」『』, …, 전각 숫자·영문
  kana           한국어 문자열에 가나·한자가 남음 (｢ ｣·( ) 안 인용과 키보드 키 문자열은 제외)
  haeyo          해요체 종결(~요/~세요) — 브라우저 말풍선(Balloon_*, ToolBar_Balloon_*)만 허용
  var-particle   변수 태그·서식 문자 바로 뒤의 받침 의존 조사(을/를, 이/가, 은/는, 으로/로, 과/와)
  paren-particle (을)를 · (으)로 같은 조사 병기
  latin-particle 라틴 문자 낱말 뒤 조사가 읽는 소리 받침과 안 맞음(Mii을, HOME를 …)
  kakko-particle ｢…｣ 닫는 꺾쇠 뒤 조사가 안쪽 마지막 한글의 받침과 안 맞음(｢수신 안 함｣로 …, 지침 3장)
  spacing        지침 4.2 띄어쓰기(SD 카드, HOME 메뉴, 사용설명서, 닌텐도 e숍 …)
  glossary       용어집·지침이 '쓰지 않는다'고 한 표기(아니오, 세이브 데이터, 소프트 단독, 기동, 오류 …)
  company        한국닌텐도 회사명·URL (Wii U 미지원 — 넣지 않음)
  double-space   전자설명서 문장 안의 겹친 공백(설명서는 다시 줄을 나누므로 정렬용 공백이 없다)
  copy-sync      NWF 앱(브라우저·e숍·Miiverse·어카운트)이 같이 쓰는 surf.msbt 사본끼리 번역이 다름

허용 목록 ALLOW 에 (규칙, 파일, 키 정규식, 이유)를 적으면 그 항목은 건너뛴다.

  python -I tools/trcheck.py                 # 저장소 루트 기준, 걸린 것이 있으면 종료 코드 1
  python -I tools/trcheck.py --json out.json --rule haeyo
"""
from __future__ import annotations

import argparse
import collections
import json
import re
import sys
from dataclasses import dataclass
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from msbt import from_markup, tokenize  # noqa: E402

ROOT = Path(__file__).resolve().parents[1]


@dataclass(frozen=True)
class Item:
    file: str      # translations/ 기준 상대 경로 (posix)
    group: str     # msbt 경로 / 앱 파일 틀 / 설명서 페이지·상자
    label: str     # 라벨 / 문자열 id / 언어 그룹
    variant: str   # ko, ko_US, ko_EU
    text: str
    kind: str      # msbt | nloc | manual

    @property
    def key(self) -> str:
        return f"{self.group} :: {self.label} [{self.variant}]"


@dataclass(frozen=True)
class Finding:
    rule: str
    item: Item
    msg: str


# ── 허용 목록 ─────────────────────────────────────────────────────────────
# (rule, file glob(fnmatch), key 정규식(search), 이유)
ALLOW: list[tuple[str, str, str, str]] = [
    ("punct", "*.ko.json", r"/SWKBD/", "소프트웨어 키보드 키 문자열(｡ 、 키 자체)"),
    ("kana", "*.ko.json", r"/SWKBD/", "소프트웨어 키보드의 일본어 입력 키(あ ア かな 小字 漢 등)"),
]

# ── 공통 정규식 ───────────────────────────────────────────────────────────
MSBT_TAG = re.compile(r"\{\{|\}\}|\{(/?)(\d+):(\d+)(?::([0-9a-fA-F]*))?\}")
NLOC_TAG = re.compile(r"\{[^{}]*\}")
NLOC_KNOWN = re.compile(r"\{(?:p|\d+|ts:[0-9.]+|/ts|clr:[0-9A-Fa-f]{6}|clr:pop)\}$")
MAN_TAG = re.compile(r"\[c:([0-9a-fA-F]{6}(?:[0-9a-fA-F]{10})?)\]|\[/c\]|\[link\]|\[img\]|\[b:([0-9a-fA-F]{4})\]")
MAN_TAGLIKE = re.compile(r"\[/?(?:c|b|link|img)(?=[:\] ])[^\]\n]{0,20}\]")

FULL_PUNCT = re.compile(r"[。｡、､，．？！：；（）～「」『』…０-９Ａ-Ｚａ-ｚ]")
DUMMY = re.compile(r"[？?％%\s]+")                        # 폭 측정용 더미(？？？, ％％％)
KANA = re.compile(r"[぀-ヺー-ヿ一-鿿]")  # ・(30FB)는 지침상 허용
QUOTED = re.compile(r"｢[^｢｣]*｣|\([^()]*\)")
HANGUL = "가-힣"

# 해요체: '요'로 끝나는 어절(문장 끝·쉼표·줄 끝 앞). 명사 '아니요·필요·중요…'는 제외.
HAEYO = re.compile(rf"([{HANGUL}]+)요(?=[.!?~,\s]|$)")
YO_NOUNS = ("아니", "필", "중", "주", "개", "수", "강", "소", "동", "요", "노동", "월", "화")
HAEYO_OK = re.compile(r"(?:^|/)surf\.msbt$")
HAEYO_LABEL = re.compile(r"^(?:ToolBar_)?Balloon_")

PARTICLE = r"(?:을|를|이|가|은|는|으로|로|과|와)(?![가-힣])"
VAR = {
    "msbt": r"\{[124]:\d+:[0-9a-fA-F]*\}",
    "nloc": r"\{\d+\}",
    "manual": r"(?!)",
}
FMT = r"%(?:\d+\$)?(?:l?[sdu]|ls)"

PAREN_PARTICLE = re.compile(r"(?<=[^\s(])\((?:을|를|이|가|은|는|으|과|와|이나|아|야)\)")

# 읽는 소리가 받침 없이 끝나는 말 / 받침(ㄹ 아님)으로 끝나는 말 / ㄹ로 끝나는 말
LATIN_V = ("Wii U", "Wii", "Mii", "GamePad", "amiibo", "Miiverse", "ID", "TV", "NFC", "DNS", "OK", "OFF", "USB", "SD")
LATIN_C = ("HOME", "PIN", "ON", "LAN")
LATIN_L = ("URL",)


def _latin(words: tuple[str, ...], parts: str) -> str:
    alt = "|".join(re.escape(w) for w in sorted(words, key=len, reverse=True))
    return rf"(?<![A-Za-z])(?:{alt})(?:{parts})(?![가-힣A-Za-z])"


LATIN_RULES = [
    (re.compile(_latin(LATIN_V, "을|이|은|과|으로")), "받침 없는 소리로 읽는 말 → 를/가/는/와/로"),
    (re.compile(_latin(LATIN_C, "를|가|는|와|로")), "받침 있는 소리로 읽는 말 → 을/이/은/과/으로"),
    (re.compile(_latin(LATIN_L, "를|가|는|와|으로")), "ㄹ 받침으로 읽는 말 → 을/이/은/과/로"),
]

# ｢…｣ 뒤 조사: 안쪽 마지막 글자가 한글일 때만 본다(라틴·숫자·태그는 읽는 소리를 알 수 없어 건너뜀)
KAKKO_PARTICLE = re.compile(r"([가-힣])｣(으로|로|을|를|이|가|은|는|과|와)(?![가-힣])")


def particle_mismatch(syllable: str, particle: str) -> str | None:
    """한글 한 글자 뒤 조사가 받침과 안 맞으면 바른 조사를 돌려준다"""
    jong = (ord(syllable) - 0xAC00) % 28
    if particle in ("으로", "로"):
        good = "로" if jong in (0, 8) else "으로"           # ㄹ 받침은 '로'
    else:
        pair = {"을": "를", "를": "를", "이": "가", "가": "가", "은": "는", "는": "는", "과": "와", "와": "와"}[particle]
        good = pair if jong == 0 else {"를": "을", "가": "이", "는": "은", "와": "과"}[pair]
    return None if good == particle else good


# (정규식, 바른 표기) — 지침 4.2 띄어쓰기
SPACING = [
    (r"SD카드", "SD 카드"), (r"HOME(?=메뉴|버튼)", "HOME 메뉴·HOME 버튼"), (r"Wii U(?=본체|메뉴|GamePad)", "Wii U 본체"),
    (r"IP주소", "IP 주소"), (r"MAC주소", "MAC 주소"), (r"AC어댑터", "AC 어댑터"), (r"e 숍", "e숍"),
    (r"(?<![가-힣])사용 설명서", "사용설명서"), (r"전자 설명서", "전자설명서"), (r"제조 번호", "제조번호"),
    (r"신용 카드", "신용카드"), (r"터치 스크린", "터치스크린"), (r"터치 펜", "터치펜"), (r"마스터 키", "마스터키"),
    (r"MTU 값", "MTU값"), (r"닌텐도e숍", "닌텐도 e숍"), (r"닌텐도 네트워크ID", "닌텐도 네트워크 ID"),
]

# (정규식, 바른 표기, 근거) — 용어집 note 의 '아님/금지/안 씀'과 지침 5장
GLOSSARY_BAN = [
    (r"아니오", "아니요", "용어집 いいえ"),
    (r"세이브", "저장 데이터", "용어집 セーブデータ"),
    (r"소프트(?!웨어)", "소프트웨어", "용어집 ソフト"),
    (r"(?<!최종 )사용자(?! ID)", "유저", "용어집 ユーザー ('사용자 ID'·EULA '최종 사용자'만 예외)"),
    (r"기동", "시작", "용어집 起動"),
    (r"투고", "게시", "용어집 投稿"),
    (r"본체의 업데이트", "본체 업데이트", "용어집 本体の更新"),
    (r"단3형", "AA형", "용어집 単3形"),
    (r"부재중 전화", "부재중 통화", "용어집 不在着信"),
    (r"오류", "에러", "지침 5장"),
    (r"보호자분", "보호자", "지침 1장"),
    (r"괜찮습니까", "~하시겠습니까?", "지침 1장 よろしいですか"),
    (r"텔레비전|텔레비", "TV", "용어집 テレビ"),
    (r"리모콘", "리모컨", "지침 5장"),
    (r"눈챠크|눈차쿠|눈척", "눈차크", "지침 5장"),
    (r"센서바", "센서 바", "지침 5장"),
    (r"게임패드|게임 패드", "GamePad", "지침 5장"),
    (r"e샵|이숍", "e숍", "지침 5장"),
    (r"스크린샷", "스크린숏", "지침 5장"),
    (r"라이센스", "라이선스", "지침 5장"),
    (r"컨텐츠", "콘텐츠", "지침 5장"),
    (r"메일 ?어드레스", "메일 주소", "지침 5장"),
    (r"보호자에 의한 사용 ?제한", "청소년 보호 기능", "지침 5장"),
]
COMPANY = re.compile(r"한국\s*닌텐도|Nintendo\s+of\s+Korea|nintendo\.co\.kr", re.I)


# ── 읽기 ─────────────────────────────────────────────────────────────────
def kind_of(rel: str, group: str) -> str:
    if rel.startswith("manual/"):
        return "manual"
    if rel.startswith("apps/") and group.endswith(".data"):
        return "nloc"
    return "msbt"


HASH_GROUP = "원문 해시"
HASH_KEY = re.compile(r"[0-9a-f]{16}")


def load_items(tr_dir: Path) -> list[Item]:
    out = []
    for f in sorted(tr_dir.rglob("*.ko.json")):
        rel = f.relative_to(tr_dir).as_posix()
        d = json.loads(f.read_text(encoding="utf-8"))
        if "strings" not in d:                              # regional/<언어>.ko.json: {해시: 한국어}
            for k, text in d.items():
                ok = HASH_KEY.fullmatch(k) and isinstance(text, str)
                out.append(Item(rel, HASH_GROUP, k, "ko", text if ok else "", "msbt" if ok else "?"))
            continue
        for group, labels in d["strings"].items():
            for label, e in labels.items():
                if not isinstance(e, dict):
                    continue
                for var, text in e.items():
                    if var.startswith("ko") and isinstance(text, str):
                        out.append(Item(rel, group, label, var, text, kind_of(rel, group)))
    return out


# ── 마크업 ───────────────────────────────────────────────────────────────
def markup_problems(it: Item) -> list[str]:
    t = it.text
    if it.kind == "msbt":
        try:
            raw = from_markup(t)
        except (ValueError, IndexError) as e:
            return [f"마크업을 읽을 수 없음: {e}"]
        probs = list(tokenize(raw)[1])
        stack: list[tuple[str, str]] = []
        for m in MSBT_TAG.finditer(t):
            if m.group(0) in ("{{", "}}"):
                continue
            key = (m.group(2), m.group(3))
            if not m.group(1):
                stack.append(key)
            elif key in stack:
                del stack[len(stack) - 1 - stack[::-1].index(key):]
            else:
                probs.append(f"닫는 태그 {{/{key[0]}:{key[1]}}} 앞에 여는 태그가 없음")
        return probs
    if it.kind == "nloc":
        probs = [f"모르는 태그 {g}" for g in NLOC_TAG.findall(t) if not NLOC_KNOWN.match(g)]
        if any(c in NLOC_TAG.sub("", t) for c in "{}"):
            probs.append("짝 없는 중괄호")
        depth = {"ts": 0, "clr": 0}
        for g in NLOC_TAG.findall(t):
            k = "ts" if g.startswith(("{ts:", "{/ts")) else "clr" if g.startswith("{clr:") else None
            if not k:
                continue
            depth[k] += -1 if g in ("{/ts}", "{clr:pop}") else 1
            if depth[k] < 0:
                probs.append(f"{g} 앞에 여는 태그가 없음")
                depth[k] = 0
        probs += [f"{{{k}…}} 가 닫히지 않음" for k, v in depth.items() if v > 0]
        return probs
    # manual
    probs = []
    for para in t.split("\n"):
        open_ = False
        for m in MAN_TAG.finditer(para):
            s = m.group(0)
            if s.startswith("[c:"):
                if open_:
                    probs.append("[c:] 안에 다시 [c:]")
                open_ = True
            elif s == "[/c]":
                if not open_:
                    probs.append("[/c] 앞에 [c:] 가 없음")
                open_ = False
            elif s.startswith("[b:") and not 0xE000 <= int(m.group(2), 16) <= 0xF8FF:
                probs.append(f"{s} 는 사설 영역(E000–F8FF) 글리프가 아님")
        if open_:
            probs.append("[c:] 가 문단 안에서 닫히지 않음")
    for m in MAN_TAGLIKE.finditer(t):
        if not MAN_TAG.fullmatch(m.group(0)):
            probs.append(f"잘못된 태그 {m.group(0)}")
    if any(para.count("\t") > 1 for para in t.split("\n")):   # 문단마다 (전체 개수로 세면 "가\t나\t다\n라"를 놓침)
        probs.append("한 문단에 \\t(글머리 끝)가 둘 이상")
    return probs


def visible(it: Item) -> str:
    """태그를 \\x00 한 글자로 바꾼 보이는 글자"""
    t = it.text
    if it.kind == "msbt":
        return MSBT_TAG.sub(lambda m: m.group(0)[0] if m.group(0) in ("{{", "}}") else "\x00", t)
    if it.kind == "nloc":
        return NLOC_TAG.sub("\x00", t)
    return MAN_TAG.sub("\x00", t)


# ── 검사 ─────────────────────────────────────────────────────────────────
def check_item(it: Item) -> list[Finding]:
    F: list[Finding] = []

    def add(rule: str, msg: str) -> None:
        F.append(Finding(rule, it, msg))

    if it.kind == "?":
        add("format", "strings 묶음도 {해시 16자리: 한국어} 표도 아님")
        return F
    for p in markup_problems(it):
        add("markup", p)
    v = visible(it)
    if not v.strip("\x00 \n\t"):
        return F

    # ｢｣
    depth = 0
    for c in v:
        if c == "｢":
            depth += 1
            if depth > 1:
                add("kakko", "｢ 안에 다시 ｢")
                break
        elif c == "｣":
            depth -= 1
            if depth < 0:
                add("kakko", "｣ 앞에 ｢ 가 없음")
                break
    else:
        if depth:
            add("kakko", "｢ 가 닫히지 않음")

    if not DUMMY.fullmatch(v.replace("\x00", "")):
        for m in FULL_PUNCT.finditer(v):
            add("punct", f"전각·일본식 기호 {m.group(0)!r} (지침 4장)")
            break
    if m := KANA.search(QUOTED.sub("", v)):
        add("kana", f"가나·한자 {m.group(0)!r} 가 남음")

    if not (HAEYO_OK.search(it.group) and HAEYO_LABEL.match(it.label)):
        for m in HAEYO.finditer(v):
            if not m.group(1).endswith(YO_NOUNS):
                add("haeyo", f"해요체 {m.group(0)!r} — 합쇼체(-습니다/-십시오)로 (지침 1장)")
                break

    var = rf"(?:{VAR[it.kind]}|{FMT})｣?"
    if m := re.search(var + PARTICLE, it.text):
        add("var-particle", f"변수 뒤 조사 {m.group(0)!r} (지침 4.2)")
    if m := PAREN_PARTICLE.search(v):
        add("paren-particle", f"조사 병기 {m.group(0)!r} — 어순을 바꾸거나 받침과 무관한 말로 (지침 4.2)")
    for rx, why in LATIN_RULES:
        if m := rx.search(v):
            add("latin-particle", f"{m.group(0)!r}: {why}")
    for m in KAKKO_PARTICLE.finditer(v):
        if good := particle_mismatch(m.group(1), m.group(2)):
            add("kakko-particle", f"{m.group(0)!r} → ｣{good} (지침 3장: 안쪽 마지막 글자 받침에 맞춤)")
            break
    for rx, good in SPACING:
        if m := re.search(rx, v):
            add("spacing", f"{m.group(0)!r} → {good}")
    for rx, good, why in GLOSSARY_BAN:
        if m := re.search(rx, v):
            add("glossary", f"{m.group(0)!r} → {good} ({why})")
    if m := COMPANY.search(it.text):
        add("company", f"{m.group(0)!r} — 한국닌텐도 이름·URL은 넣지 않음")
    if it.kind == "manual" and (m := re.search(rf"[{HANGUL}.,]  +[{HANGUL}]", v)):
        add("double-space", f"겹친 공백 {m.group(0)!r}")
    return F


def check_copies(items: list[Item]) -> list[Finding]:
    """apps/ 의 surf.msbt 사본(NWF 4개 앱)은 같은 라벨이면 같은 번역이어야 한다"""
    by: dict[tuple[str, str, str], list[Item]] = collections.defaultdict(list)
    for it in items:
        if it.file.startswith("apps/") and it.group.endswith("/surf.msbt"):
            by[(it.group, it.label, it.variant)].append(it)
    out = []
    for its in by.values():
        texts = collections.Counter(i.text for i in its)
        if len(texts) > 1:
            common = texts.most_common(1)[0][0]
            for i in its:
                if i.text != common:
                    others = ", ".join(sorted(j.file for j in its if j.text == common))
                    out.append(Finding("copy-sync", i, f"다른 사본({others})과 번역이 다름"))
    return out


def allowed(f: Finding) -> bool:
    import fnmatch
    for rule, glob, rx, _ in ALLOW:
        if rule == f.rule and fnmatch.fnmatch(f.item.file, glob) and re.search(rx, f.item.key):
            return True
    return False


def run(tr_dir: Path) -> list[Finding]:
    items = load_items(tr_dir)
    found = [f for it in items for f in check_item(it)] + check_copies(items)
    return [f for f in found if not allowed(f)]


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--translations", type=Path, default=ROOT / "translations")
    ap.add_argument("--rule", action="append", help="이 규칙만 (여러 번 가능)")
    ap.add_argument("--json", type=Path)
    a = ap.parse_args()
    found = run(a.translations)
    if a.rule:
        found = [f for f in found if f.rule in a.rule]
    for f in found:
        print(f"{f.rule:14} {f.item.file} :: {f.item.key}\n{'':14} {f.msg}")
    cnt = collections.Counter(f.rule for f in found)
    print("검사 결과:", ", ".join(f"{k} {v}" for k, v in sorted(cnt.items())) or "문제 없음")
    if a.json:
        a.json.write_text(json.dumps([{"rule": f.rule, "file": f.item.file, "key": f.item.key, "msg": f.msg}
                                      for f in found], ensure_ascii=False, indent=1), encoding="utf-8")
    return 1 if found else 0


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8")      # redirected or in Git Bash, a Korean Windows writes cp949 (no ｢ ｣ or long dash)
    sys.exit(main())
