# 개발 안내

## 구성

그림을 처음 그릴 때 쓴 레시피(`translations/images-src/`)와 한국어 GamePad 그림을 만든 도구는 이 저장소에 없다. 빌드에는 필요 없다(`translations/images/`의 차분과 배포 파일의 `ko_NN.kpd`로 충분).

| 경로 | 내용 |
|---|---|
| `translations/<타이틀>.ko.json` | 시스템 앱 메시지(일본어판 라벨 → 한국어, 제어 태그 `{그룹:종류:값}` 표기) |
| `translations/regional/` | 북미·유럽판에만 있거나 태그 배치가 다른 문장(영어 원문 기준 번역) |
| `translations/pack/` | HOME 버튼 메뉴(`hbm`), 에러 화면(`erreula`), 앱 이름(`meta`) |
| `translations/apps/<앱>.ko.json` | AllMessage 밖 기본 설치 앱 문자열(C2-4): Mii 스튜디오·소프트웨어와 데이터 이사·본체 업데이트·건강과 안전/설명서 뷰어·다운로드 관리·게시 앱·추가 콘텐츠 구입·디스크·권리 확인(DRMApp)·NWF 4종(계정 설정·인터넷 브라우저·닌텐도 e숍·Miiverse). 파일 경로의 언어 폴더는 `{L}`(13개 언어 모두 한국어), 북미·유럽판 내용이 다른 문장은 `ko_US`/`ko_EU` |
| `translations/apps/chat.ko.json` | Wii U Chat(C2-7, 서비스 종료 앱): 자체 엔진 문자열 표 `content/art/FE/<언어>.data`(NLOC) 143문장 × 13개 언어. 키는 문자열 ID 해시, 일본어판 기준 `ko`, 북미 4개 언어 `ko_US`·유럽 8개 언어 `ko_EU`(일본어판에서 비워 둔 로비·Chat·Menu 라벨 등), 모든 언어가 개발용 자리표시인 2문장은 `"keep": true`. 앱 그림에는 일본어 글자가 없음(로고·GamePad 각인·개발용 자리표시 그림은 원본 그대로) |
| `translations/glossary.json` | 용어집 (일본어 → 한국어, 3DS 한국판 근거) |
| `translations/images/<타이틀>.json` | 그림 빌드 레시피(`tools/masters.py diff`가 만든다): 그림마다 마스터 이름·마스터 픽셀 sha1·넣을 텍스처 위치들·차분의 바탕 원본. 목록 `translations/images/MASTERS.md`, 그림↔마스터 대응 `masters.json` |
| `translations/images/diff/<앱>/*.xor.z` | 마스터(완성 한국어 그림 PNG, 비공개 — 순정에서 파생되므로 리포에 없음)와 사용자 원본 텍스처의 RGBA XOR 차분(zlib). 원본 없이는 쓸모없고, 같은 원본에 적용하면 **마스터와 픽셀이 똑같은** 그림이 된다 |
| `translations/layouts/<타이틀>.json` | 새 그림에 맞춰 옮기는 레이아웃 부품 좌표(그림 위에 앱이 얹는 빨간 상자 등). `tools/build_images.py`가 그림과 함께 넣는다 |
| `docs/style-guide-ko.md` | 문체 지침 |
| `tools/build_release.py` | 한 지역판 전체 빌드 (아래) |
| `tools/build.py` / `port_region.py` | 일본판 / 북미·유럽판 메시지 빌드 |
| `tools/font_merge.py` | CafeKr 한글 → CafeStd 합성. `--cn CafeCn.ttf`를 주면 중국어 한자도(`tools/hanzi.txt`, 10MB가 됨). 이 글꼴은 SD `wiiu/kopatch/CafeStd-cn.ttf`에 두고 kopatch-font 설정 "Chinese characters"(기본: 다국어 키보드에서 중국어 입력을 켰을 때만, 켜기·끄기도 고를 수 있음)일 때만 시스템 소프트웨어에 준다 — 게임에 주면 Wii Sports Club(미국판)의 영어 띄어쓰기가 사라졌다(실기) |
| `tools/build_pack.py` | Hbm.pack·erreula.pack·meta.xml (원본 바이트 배치 유지 재포장) |
| `tools/fitcheck.py`, `measure_ko.py` | 레이아웃(BFLYT)·글꼴 기준 글자 넘침 자동 검사 |
| `tools/trcheck.py` | 번역표 자동 검사(원문 없이): 태그 짝(`{g:t:…}`/`{/g:t}`, `{ts:}`/`{clr:}`, `[c:]`/`[/c]`·`[link]`·`[b:]`), ｢｣ 짝, 전각 기호, 남은 가나, 해요체(브라우저 말풍선만 허용), 변수 뒤 조사·조사 병기·라틴 낱말 뒤 조사·｢｣ 뒤 조사, 띄어쓰기, 용어집 금지 표기, 한국닌텐도 이름·URL, NWF 사본 일치. `python -I -m unittest discover -s tests`에 포함 |
| `tools/msbt.py` | MSBT 읽기·쓰기(TXT2만 다시 만들고 다른 절은 바이트 그대로)·SZS/SARC 안 찾기·태그 표기 `{그룹:종류:값}` 변환 |
| `tools/manual.py` | 전자 설명서(.bfma) `extract`·`build`·`selftest`·`render`·`release`: 글자 줄 레코드 재배치·줄바꿈·최대 0.85배 축소, `[link]`·`[img]` 이동, 후리가나 제거, `release --images`로 설명서 안 JPEG 교체 |
| `tools/manual_overlap.py` | 만든 설명서(`.bfma`)를 원본과 견줘 한국어 줄이 그림이나 옆 글상자와 새로 겹치는 곳을 찾는다(겹치면 종료 코드 1). |
| `tools/lh.py` | 닌텐도 LH 압축(0x40, LZ77+허프만, TVii `.arc.lh`) 풀기·묶기, `selftest`(독자 구현, 묶은 바이트는 원본과 다름) |
| `tools/bflyt.py`, `ttf.py` | `fitcheck.py`용: BFLYT 글상자·부품 읽기, TrueType 글자 폭 읽기(fontTools 없이) |
| `tools/fitcheck_changed.py`, `scripts/check_changed_fit.ps1` | git ref 대비 바뀐 번역 줄만 골라 `fitcheck.py --only`로 넘침 검사(표 출력, 넘치면 종료 코드 1). `--list`는 원본 없이 바뀐 줄 목록만 |
| `tools/lint.py`, `coverage.py` | 빌드 결과를 원본과 비교: 태그 손상·태그 순서 차이 / 지역판에 원문 그대로 남은 문장 수 |
| `tools/extract_src.py`, `extract_pack_src.py`, `collect_regional.py`, `v2_batches.py` | 번역 작업용(원문 추출·배치·검사·병합) — 결과의 원문은 비공개 폴더에만 |
| `tools/apps.py` | `translations/apps`를 각 앱 원본 msbt(.msbt, .msbt.zlb, SARC·SA01·NWF .oma 안)에 넣어 다시 포장(크기가 바뀌면 SA01·OMA도 원래 정렬대로 재배치). `extract`로 JPN/USA/EUR 원문 대조표, `build --report`로 앱별 미번역 잔존표 |
| `tools/nloc.py` | Wii U Chat 문자열 표(NLOC: 0x200 머리 + 해시·오프셋 표 + UTF-16BE 문자열, 짝 `.dict`의 크기 두 곳) 읽기·쓰기 — 무변경 재조립은 원본과 바이트 동일. `apps.py`가 `chat` 앱에 사용 |
| `tools/build_images.py` | 마스터(차분+원본으로 복원하거나 `--masters` 폴더에서 직접)를 원본과 같은 크기·형식·타일·스위즐로 다시 인코드해 같은 아카이브의 모든 지역·언어 칸에 넣음(크기가 다른 칸은 마스터를 축소·확대) |
| `tools/masters.py` | 한국어 그림 마스터 도구: `export`(그리기 레시피로 마스터 처음 만들기), `diff`(마스터를 고친 뒤 차분·빌드 레시피·MASTERS.md 다시 만들기) |
| `tools/texture.py` | GX2 텍스처 디코드(BFLIM·GTX·BFRES FTEX·TGA)와 인코드(BFLIM·BFRES FTEX·TGA; 독자 구현, 원본과 같은 형식·크기·타일·스위즐·피치, 바뀌지 않은 4×4 블록은 원본 바이트 유지) |
| `tools/container.py` | 중첩 아카이브 읽기/쓰기: SARC·Yaz0·zlib·크기+zlib·NWF `.oma`·SA01(`.sgarc`)·BFRES 안 FTEX(이미지 데이터만 제자리), 안 바꾼 부분은 바이트 그대로, 여러 텍스처는 한 번에(`put_many`) |
| `tools/image_diff.py` | 그림 한 장의 원본 대비 XOR 차분 만들기·적용하기(낱장 확인용) |
| `tools/kpkg.py` | 본체 설치 패키지(KOPATCH 1, [docs/package-format.md](docs/package-format.md)) 빌더: `build`(build_release 결과와 자기 원본의 차분만 담음, 원본 바이트가 ADD에 들어가면 경고), `verify`(원본에 다시 적용해 해시 확인), `info`. 차분·감싸기·manifest는 `kpkg_diff.py`·`kpkg_wrap.py`·`kpkg_manifest.py`(외부 차분 코드 없이 자체 구현) |

## 빌드

필요: Python 3.11 + `pip install -r requirements.txt` (oead, fonttools, pillow, pycryptodomex).

### 원본 파일

리포에는 닌텐도 파일이 없으므로, 자기 본체의 원본 파일이 필요하다. `tools/build_release.py`에 주는 폴더의 배치는 다음과 같다.

- `--cdn`: `<폴더>/<타이틀 ID 16자리, 대문자>/files/<타이틀 안 경로>` (예: `0005001B10042400/files/content/CafeStd.ttf`). 본체에서 복사한 파일을 이 배치로 두면 된다
- `--mlc`, `--orig`: `<폴더>/sys/title/<위 8자리>/<아래 8자리>/<타이틀 안 경로>` (본체 `storage_mlc` 백업이나 Cemu `mlc01`과 같은 배치)

필요한 타이틀: 시스템 앱 `0005001010040x00 / 1004 7·8·9·A·C·D·E x00`, 친구 목록 `000500301001 5x0A`, HOME 버튼 메뉴 `0005003010010x0A`, 글꼴 `0005001B10042400`, 에러 화면 `0005001B10051000` (x = 0 일본, 1 북미, 2 유럽).
그림 글자(Miiverse·닌텐도 e숍·인터넷 브라우저 로딩 로고, 소프트웨어와 데이터 이사 시작 화면)까지 넣으려면 그 타이틀(`000500301001 6x0A / 4x0A / 2x0A`, `0005001010062x00`)도 `--mlc <폴더>`로 준다(없으면 그 그림만 건너뛰고 MISSING으로 알림, `--no-images`로 끌 수 있음).
본체 설정 그림(TV 안내 GamePad 화면 캡처 `ConfigTvCap_<R>.szs`, `Set2.pack`의 Wii 메뉴·TV 리모컨 그림)은 자기 지역 `0005001010047x00`에 더해 **일본판 `0005001010047000`**(한국어 그림 차분의 바탕, 모든 지역 공통)과 **북미판 `0005001010047100`**(작은 TV 리모컨 그림 2장의 바탕)이 있어야 한다.

그림은 '마스터' 방식이다: 한국어 그림 완성본(PNG) 한 장을 모든 지역(JPN·USA·EUR)·모든 언어 사본 칸에 똑같이 넣는다. 빌드는 리포의 차분과 자기 원본으로 마스터를 복원하고 sha1로 확인한다. 마스터마다 바탕 원본이 정해져 있다(`translations/images/MASTERS.md`).

### 지역별 빌드와 패키지

```
python -I tools/build_release.py --region JPN --orig <일본판 원본 storage_mlc> --cdn <원본 폴더> --mlc <원본 폴더> --out dist/JPN
python -I tools/build_release.py --region USA --cdn <원본 폴더> --mlc <원본 폴더> --out dist/USA
python -I tools/build_release.py --region EUR --cdn <원본 폴더> --mlc <원본 폴더> --out dist/EUR
```

본체 설치기가 쓰는 패키지(`manifest.txt` + `diffs/`)는 [BUILD-PACKAGE.md](BUILD-PACKAGE.md)대로 `tools/kpkg.py build`로 만들고 `tools/kpkg.py verify`로 확인한다. 형식은 [package-format.md](package-format.md).

### 검사

```
python -I -m unittest discover -s tests     # PC 시험 (원본 없이 돈다)
python -I tools/check_markup.py             # 번역표의 태그 표기
python -I tools/trcheck.py                  # 번역표 자동 검사 (걸린 것이 있으면 종료 코드 1)
python -I tools/fitcheck.py --region JPN --ko dist/JPN/storage_mlc --orig ... --mlc ... --font-ko <합성 CafeStd> --font-orig <원본 CafeStd> --json report.json
```

C 시험: `make -C engine test`(gcc와 zlib 필요), `make -C homebrew/host_stub test`, `make -C homebrew/gamepad-write/tests check`.

### 홈브류

devkitPro(`wiiu-dev`, `ppc-zlib`, `wups`)와 [libmocha](https://github.com/wiiu-env/libmocha)가 필요하다. 자세한 것은 [homebrew/README.md](../homebrew/README.md).

```
DEVKITPRO=/opt/devkitpro bash homebrew/build.sh out   # 설치기 kopatch.wuhb (GamePad 한국어 포함)
make -C homebrew/backup                                # kopatch-backup.wuhb
make -C homebrew/gamepad                               # kopatch-gamepad.wuhb
make -C sdfont                                         # kopatch-font.wps
```
