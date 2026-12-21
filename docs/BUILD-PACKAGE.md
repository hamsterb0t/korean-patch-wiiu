# 패치 패키지 만들기 (관리자용)

본체 설치기(홈브류)가 쓰는 패치 패키지(`manifest.txt` + `diffs/`)를 만드는 절차. 사용자용 설치 안내는 [INSTALL.md](INSTALL.md), 패키지 형식은 [package-format.md](package-format.md).

> 홈브류 설치 방식은 새로 만든 것이고 **실기에서 아직 시험하지 않았다.** 아래 Cemu 시험은 PC용 CLI로 파일 단위 결과를 확인하는 것이며, 본체 설치기 자체의 동작(Mocha 쓰기, 화면, 전원 차단 처리)을 대신하지 않는다.

## 원칙

- 리포에는 닌텐도 파일이 없다. 원본(지역별 `storage_mlc`·CDN 캐시)과 빌드 결과(`dist/`), 패키지는 모두 리포 **밖**에 둔다. 커밋하지 않는다.
- 패키지에는 원본과 결과의 차분만 들어간다. 차분은 사용자 본체의 원본에 적용해야만 결과가 된다. 원본 바이트가 차분의 ADD로 크게 들어가면 빌더가 경고하고, 원본의 멤버가 통째로 들어가면 빌드가 실패한다(아래 3).
- **bfttf 키는 리포에도 패키지에도 넣지 않는다.** bfttf 파일이 있는 패키지라면 사용자가 자기 `bfttf_key.txt`를 SD 카드에 직접 넣는다. 현재 v2 결과물에는 bfttf 파일이 없다(시스템 글꼴 `CafeStd.ttf`는 일반 TTF).
- 공통키·본체 키·NAND 덤프도 리포·패키지에 넣지 않는다.

## 1. 지역별 완성 파일 빌드

README의 [빌드](../README.md#빌드) 절차대로 지역마다 `tools/build_release.py`를 돌린다.

```
python -I tools/build_release.py --region JPN --orig <일본판 원본 storage_mlc> --cdn <cdn> --out dist/v2.0-JPN
python -I tools/build_release.py --region USA --cdn <cdn> --out dist/v2.0-USA
python -I tools/build_release.py --region EUR --cdn <cdn> --out dist/v2.0-EUR
```

결과는 `dist/<판>/storage_mlc/sys/title/...`. 그림까지 넣으려면 README대로 `--mlc <폴더>`를 더한다. 빌드 로그의 `MISSING`은 원본이 없어 건너뛴 그림이다 — 패키지에도 그만큼 빠진다.

## 2. 패키지 빌드

모든 지역의 결과와, 그 결과를 만든 **같은 원본**을 함께 넘긴다.

```
python -I tools/kpkg.py build \
    --result dist/v2.0-JPN/storage_mlc --result dist/v2.0-USA/storage_mlc --result dist/v2.0-EUR/storage_mlc \
    --orig <일본판 mlc01 또는 storage_mlc> --orig <cdn> \
    --out pkg/kopatch-2.4.0 --version 2.4.0
```

- `--result`: `build_release.py` 결과의 `storage_mlc` 폴더(지역마다). `--orig`: 원본 — 설치된 `mlc01`(또는 본체 `storage_mlc` 백업) 트리나 `a CDN download tool (not included)`의 CDN 캐시. `--result`·`--orig`는 여러 번 줄 수 있다. 같은 경로의 결과가 `--result` 폴더마다 다르면(예: 시스템 버전별 빌드) `--result`와 `--orig`를 같은 수·순서로 줘서 i번째끼리 짝짓는다. 세 지역이 함께 쓰는 파일(`CafeStd.ttf`, `erreula.pack`, 국가 이름, 키보드)은 어느 지역에서 만들어도 같아야 하고, 다르면 `the same original gets different results`로 멈춘다. 그때는 세 지역을 같은 리포 상태로 다시 만든다. 그 밖의 옵션은 `python -I tools/kpkg.py build --help`.
- 원본 해시는 **본체에 실제로 있는 파일**과 같아야 한다. 같은 타이틀이라도 시스템 버전이 다르면 해시가 다르다. 지원하려는 버전마다 그 버전의 원본을 넣으면 같은 경로에 변형(variant)이 따로 생긴다.
- 업데이트 패키지: 이전 버전 패키지에서 만든 결과 해시를 `prev-result-sha1`로 넣어야 본체가 '이전 버전'을 알아본다. 이전 버전의 `build_release.py` 결과 폴더를 `--prev-result <옛 storage_mlc>`(여러 번 가능)로 넘기고 `--prev-version 2.3.0`처럼 적는다.
- 결과: `<out>/manifest.txt`, `<out>/diffs/*.kdf`, 그리고 빌드 보고 `build-report.txt`.

## 3. build-report.txt 읽기

패키지를 쓰거나 나누기 전에 반드시 읽는다. 특히 다음 경고:

- **ADD에 원본 바이트가 들어감:** 차분의 새 바이트(ADD) 중 원본과 같은 구간이 크게 들어갔다는 뜻. 블록 매칭이 원본을 찾지 못한 경우로, 그대로 두면 **패키지에 닌텐도 원본 바이트가 실린다.** 패키지를 나누기 전에 원인(감싸기 판정 실패, 정렬 변경 등)을 찾아 없앤다.
- **안쪽 압축 부분(KDF2):** 설명서 `.bfma`의 zlib `.arc`, `.pack` 안의 Yaz0, `.oma`의 zlib 본문, `.arc.lh`처럼 파일 안에 압축된 부분이 바뀌면, 빌더는 그 부분을 풀린 내용으로 차분하고(GROUP) 본체가 다시 압축한다. 원본의 압축 부분은 풀어서 COPY 원천으로 쓴다(파생 원천). 그래서 안 바뀐 닌텐도 멤버는 패키지에 실리지 않는다. 보고서의 `variant` 줄 끝 `KDF2 groups N derived M`이 그 파일이다. 이렇게 하려면 결과의 압축 부분을 엔진 압축기가 바이트까지 똑같이 만들 수 있어야 한다 — 빌드 도구는 안쪽 Yaz0를 엔진과 같은 압축기(`kpkg_wrap.yaz0_compress_kp`)로, zlib는 `zlib.compress`로, LH는 `tools/lh.py`로 만든다.
- **다시 만들 수 없는 압축 부분:** `nested … part … changed but our encoder does not give the same bytes` 경고. 그 부분은 압축된 채 실린다. 그 안에 닌텐도 멤버가 통째로 있으면 아래 FATAL로 빌드가 멈춘다. 빌드 도구가 그 부분을 엔진 압축기로 만들게 고친다.
- **FATAL … whole Nintendo member:** ADD(GROUP 안, ADD 안의 압축 스트림을 푼 내용 포함)에 원본의 멤버(64바이트 이상)가 통째로 있다. **패키지를 쓰지 않는다.** 대개 결과가 다른 파일·다른 타이틀의 닌텐도 데이터를 가져다 쓴 경우다 — `--ref-rule`로 그 파일을 원천으로 주거나 결과를 고친다.
- **모르는 감싸기(wrap):** LH, NWF `.oma` 등 manifest wrap이 아닌 형식은 `none`으로 두고, 그 안의 압축 부분을 KDF2가 다룬다. 다시 만들 수 없을 때만 경고가 남는다.
- 결과에는 있는데 원본을 찾지 못한 파일, 지역·버전별 변형 수, 파일별 차분 크기(ADD/COPY 비율)도 함께 본다.

## 4. 검증

```
python -I tools/kpkg.py verify --pkg pkg/kopatch-2.4.0 --orig <일본판 mlc01 또는 storage_mlc> --orig <cdn>
python -I tools/kpkg.py info --pkg pkg/kopatch-2.4.0
```

`verify`로 원본에 차분을 다시 적용해 `result-sha1`과 맞는지 확인하고, `info`로 버전·파일 수·지역별 변형을 훑는다.

## 5. Cemu `mlc01` 사본으로 시험

엔진의 PC용 CLI를 `make -C engine`으로 빌드한다(gcc와 zlib 필요, 결과 `engine/build/kopatch`). 본체 설치기와 같은 엔진·같은 절차(복구 → 상태 → 백업 → 적용 → 임시 파일 교체)를 쓴다.

1. Cemu의 `mlc01` 폴더를 통째로 복사한다(예: `mlc01-test`). **원래 `mlc01`에는 하지 않는다.** 복사는 실제 파일 복사로 한다
   — 폴더를 심볼릭 링크·정션으로 잇거나 `cp -s`로 만든 사본은 쓰기가 원래 `mlc01`로 들어간다(하드 링크 사본은 괜찮다: 엔진은
   파일을 제자리에서 고치지 않고 새 파일로 바꿔 끼운다). 백업 폴더는 사본 **밖에** 따로 만든다(예: `kp-backup`). `--backup`이
   `--mlc`와 같거나 그 안이면 CLI가 거부한다.
2. 상태 확인 — 지역에 맞는 파일은 '원본', 다른 지역 파일은 '없음'이어야 한다. '알 수 없음'이 있으면 원본 해시가 맞지 않는 것이다.
   ```
   kopatch status --mlc mlc01-test --pkg pkg/kopatch-2.4.0 --backup kp-backup
   ```
3. 먼저 `--dry-run`으로 무엇을 바꿀지만 보고(아무것도 쓰지 않음), 적용 → 다시 상태 확인(모두 '이미 적용'이어야 함).
   ```
   kopatch apply  --mlc mlc01-test --pkg pkg/kopatch-2.4.0 --backup kp-backup --dry-run
   kopatch apply  --mlc mlc01-test --pkg pkg/kopatch-2.4.0 --backup kp-backup --log kp-log.txt
   kopatch status --mlc mlc01-test --pkg pkg/kopatch-2.4.0 --backup kp-backup
   ```
4. Cemu의 MLC 경로를 `mlc01-test`로 바꿔 본체 설정·유저 설정 등을 열고 한국어 표시를 확인한다. 가능하면 `build_release.py` 결과를 직접 넣은 화면과 비교한다. (Cemu에서는 Wii U 메뉴 자체가 157-9999로 부팅되지 않는다.)
5. 복원 → 상태 확인(모두 '원본') → 원래 `mlc01`과 파일 비교.
   ```
   kopatch restore --mlc mlc01-test --pkg pkg/kopatch-2.4.0 --backup kp-backup
   kopatch status  --mlc mlc01-test --pkg pkg/kopatch-2.4.0 --backup kp-backup
   ```
   바뀐 경로의 파일이 원래 `mlc01`과 바이트까지 같은지 본다(Linux·macOS `cmp a b`, Windows `fc /b a b` 또는 `certutil -hashfile <파일> SHA1`). `.kptmp`·`.kpold` 파일이 남아 있지 않은지도 확인한다.
6. (선택) 업데이트 시험: 이전 버전 패키지로 적용한 사본에 새 패키지를 `apply`해 '업데이트됨'이 나오는지, 결과가 새 패키지를 바로 적용한 것과 같은지 본다.
7. (선택) 중단 시험: 적용 도중 CLI를 강제로 끝낸 뒤 `kopatch recover`(또는 다시 `apply`)로 남은 임시 파일이 정리되고 파일이 원본 또는 결과 중 하나인지 확인한다.

## 6. SD 카드에 넣기

```
SD:/wiiu/apps/kopatch.wuhb          homebrew/에서 빌드한 설치기
SD:/wiiu/kopatch/manifest.txt
SD:/wiiu/kopatch/diffs/*.kdf
```

`build-report.txt`는 SD에 넣지 않아도 된다. 설치기가 `backup/`과 `log.txt`를 만든다. 이후 사용 절차는 [INSTALL.md](INSTALL.md).

## 배포 전 확인

- `build-report.txt`에 원본 바이트 경고가 남아 있지 않다.
- 패키지 폴더에 `bfttf_key.txt`나 원본 파일·`dist/` 결과물이 섞여 있지 않다.
- 리포에 패키지·`dist/`를 커밋하지 않았다(커밋 전 `check_secrets` 검사 통과).
- 실기에서 시험하지 않았다면 배포 안내에 그렇게 적는다.
