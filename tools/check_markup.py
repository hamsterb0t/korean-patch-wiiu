"""translations/*.ko.json의 모든 한국어 문자열이 올바른 MSBT 마크업인지 확인한다.

리포 맨 위 폴더에서 `python tools/check_markup.py`로 실행한다.
문제가 있으면 (파일, MSBT, 라벨)을 출력하고 1로 끝난다.
"""
import glob
import json
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))

from msbt import from_markup, tokenize  # noqa: E402


def main() -> int:
    n = 0
    bad = []
    for f in sorted(glob.glob(os.path.join(ROOT, "translations", "*.ko.json"))):
        with open(f, encoding="utf-8") as fh:
            strings = json.load(fh)["strings"]
        for msbt, labels in strings.items():
            for label, e in labels.items():
                try:
                    raw = from_markup(e["ko"])
                    problems = tokenize(raw)[1]
                except ValueError as ex:  # 닫히지 않은 {, 모르는 태그 등
                    problems = [str(ex)]
                if problems:
                    bad.append((os.path.basename(f), msbt, label, "; ".join(problems)))
                n += 1
    for b in bad:
        print("invalid markup:", *b)
    print("valid strings:", n - len(bad), "/", n)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
