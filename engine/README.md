# kopatch 엔진 (C)

`docs/package-format.md`의 **KOPATCH 1·2** 패키지를 Wii U mlc 트리에 적용·복원하는 C99 라이브러리와 PC용 CLI.
Wii U 홈브류(`homebrew/`)와 PC CLI가 **같은 소스**(`src/*.c`)를 쓴다. 공개 API는 `include/kopatch.h` 하나.

- `src/sha1.c` SHA-1 (FIPS 180-4를 보고 직접 구현) · `src/yaz0.c` Yaz0 해제·압축(해시 체인, 창 0x1000, 길이 3~0x111)
- `src/wrap.c` zlib·szlib(시스템 zlib 사용)·bfttf · `src/diff.c` `.kdf` 차분 적용(KDF1, KDF2) · `src/manifest.c` manifest 파서
- `src/lh.c` LH(0x40, `*.arc.lh`) 해제·압축 — 압축기는 `tools/lh.py`와 **같은 바이트**를 낸다(KDF2 GROUP lh가 본체에서 다시 만든 것을 sha1로 확인하므로)
- `src/install.c` 설치기(`kp_recover`/`kp_status`/`kp_apply`/`kp_restore`) · `src/io.c` 파일 입출력 · `src/buf.c` 버퍼·오류 문자열

## 빌드 (PC)

```
cd engine
make          # build/libkopatch.a, build/kopatch
make test     # 단위 시험(합성 데이터만) + CLI 시험
make asan     # AddressSanitizer + UBSan으로 같은 시험
make fuzz     # 변이 퍼저(ASan+UBSan, 2분 안쪽). 길게: build-fuzz/fuzz_engine <반복 수> <시드> [대상]
make test-nested  # KDF2와, 빌더와 바이트까지 같아야 하는 압축기(Yaz0·LH·zlib) 골든 sha1. fork 없음 — Windows에서도 돈다
```

Windows(w64devkit 같은 MinGW gcc)에서는 zlib 헤더와 DLL을 주고 `make BUILD=<폴더> CPPFLAGS="-Iinclude -I<zlib.h·zconf.h 폴더>"
LDLIBS=<zlib1.dll> all test-safety test-nested`처럼 돌린다(헤더는 devkitPro `portlibs/ppc/include`의 것을 써도 된다.
zlib1.dll 1.3.2로 `test-nested`의 zlib 골든 값 = 파이썬 zlib 1.3.1 출력 확인). 만든 CLI는 `KOPATCH_CLI=<kopatch.exe>`로
`tests/test_kpkg_interop.py`에 넘길 수 있다.

`make test`는 설치기의 모든 파일 시스템 단계(fopen·fwrite·fflush·fclose·mkdir·rename·remove)마다 차례로
실패와 "그 자리에서 꺼짐"(자식 프로세스 `_exit`)을 넣고, 복구 뒤 파일이 정확히 원본이나 결과인지, 백업이 없거나
정확한지, 남은 `.kptmp`/`.kpold`가 없는지, 다시 실행하면 끝 상태가 되는지 확인한다(적용·복원·업데이트·복구, 복구 중 꺼짐 포함).
시험 바이너리는 GNU ld `--wrap`으로 stdio 호출을 가로챈다.
퍼저(`tests/fuzz_engine.c`)는 차분·Yaz0(참조 구현과 비교)·zlib·bfttf·manifest와, 망가진 manifest/.kdf를 임시 mlc에
적용하는 전체 경로를 돌린다. clang과 libFuzzer 런타임이 있으면 `make fuzz-libfuzzer`도 쓸 수 있다.

gcc(또는 clang)와 zlib 개발 파일(`zlib1g-dev`)이 필요하다. 플래그: `-std=c99 -Wall -Wextra -Werror`.
Windows에서는 WSL이나 MSYS2에서 빌드한다. w64devkit 같은 MinGW gcc로도 CLI는 빌드되고(`build/kopatch.exe`) 한글이 든
폴더에서도 돈다(한국어 Windows에서 확인). 이때 zlib 위치는 `make CPPFLAGS="-Iinclude -I<zlib 헤더>" LDLIBS=<zlib1.dll>`로
준다. `make test`는 fork·`--wrap`을 쓰므로 Linux에서만 돈다.
`make test-safety`(전원 차단으로 깨진 파일, 메모리 부족, 권한, fsync 오류, 남의 백업, 설치 전 전체 점검, 글꼴 먼저, 잘린 manifest)는 Windows에서도 돈다.

## CLI

```
kopatch status  --mlc <mlc01> --pkg <패키지 폴더> [--backup <백업 폴더>] [--key <bfttf_key.txt>]
kopatch apply   --mlc <mlc01> --pkg <패키지 폴더> --backup <백업 폴더> [--key <파일>] [--log <파일>] [--dry-run] [--partial]
kopatch restore --mlc <mlc01> --pkg <패키지 폴더> --backup <백업 폴더> [--key <파일>] [--log <파일>] [--dry-run]
kopatch recover --mlc <mlc01> --pkg <패키지 폴더> --backup <백업 폴더> [--log <파일>] [--dry-run]

kopatch diff-apply <kdf> <결과> <원천0(풀린 원본)> [ref ...]
kopatch yaz0 c|d <입력> <출력> [align]
```

파일마다 한 줄(`[번호/전체] 종류 경로 -- 메시지`)을 찍고 끝에 집계를 찍는다.
종료 코드: 0 정상, 1 준비되지 않아 설치하지 않았거나 실패·건너뛴 파일 있음(`status`는 읽기 실패만), 2 사용법·manifest 오류.
`apply`·`restore`는 먼저 `recover`(지난 실행이 중간에 꺼졌을 때 남은 `.kptmp`/`.kpold` 정리)를 한다.
`apply`는 그다음 전체를 점검해 하나라도 준비되지 않았으면 아무것도 설치하지 않는다. `--partial`이면 되는 파일만 적용한다.
`--backup`은 `--mlc` 밖의 폴더여야 한다. 같은 폴더이거나 그 안이면(심볼릭 링크를 따라간 실제 경로로도 비교) 아무것도
하지 않고 종료 코드 2로 멈춘다 — 같은 폴더면 백업 `B/P`가 곧 `P`라서 패치가 원본의 유일한 사본을 덮게 되기 때문이다.

예: Cemu mlc01 **복사본**에 시험 적용

```
./build/kopatch apply --mlc /path/to/mlc01-copy --pkg /path/to/kopatch-pkg --backup /path/to/backup --dry-run
./build/kopatch apply --mlc /path/to/mlc01-copy --pkg /path/to/kopatch-pkg --backup /path/to/backup --log log.txt
./build/kopatch restore --mlc /path/to/mlc01-copy --pkg /path/to/kopatch-pkg --backup /path/to/backup
```

## 홈브류에서 쓰기

홈브류는 `engine/src/*.c`를 devkitPPC로 그대로 컴파일하고 `-I engine/include`, `-lz`(devkitPro `ppc-zlib`)를 링크한다.
`kp_options`의 경로에 devoptab 이름을 그대로 쓴다: `mlc_root = "storage_mlc:"`(libmocha로 마운트),
`pkg_dir = "fs:/vol/external01/wiiu/kopatch"`, `backup_root = "fs:/vol/external01/wiiu/kopatch/backup"`.
이벤트는 `on_event` 콜백으로 받아 화면에 찍는다.

소스 규칙(콘솔은 32비트 빅엔디언 PowerPC):

- 여러 바이트 값은 모두 바이트 단위로 읽고 쓴다(`kp_rd32be`/`kp_wr32be`). 구조체를 파일에 그대로 쓰지 않는다.
- `size_t`가 32비트다. 크기·오프셋 계산은 뺄셈으로 범위를 확인하거나 `uint64_t`로 한다.
- 파일은 stdio(`fopen`/`fread`/`fwrite`)와 `stat`/`mkdir`/`rename`/`remove`만 쓴다. 경로는 `루트 + "/" + 상대경로` 문자열로만 만든다(`realpath` 없음).
- 이미 있는 경로로 `rename`하지 않는다(일부 devoptab은 실패). 교체 순서: `P.kptmp` 쓰기·확인 → `P`→`P.kpold` → `P.kptmp`→`P` → `P.kpold` 지우기.
- 새 파일(`P.kptmp`, 백업)은 닫기 전에 `fsync`(Windows `_commit`)한다. libmocha의 devoptab은 이를 `FSAFlushFile`로 잇는다.
  fsync가 없는 devoptab(`ENOSYS`·`EINVAL`)만 넘어가고 실제 오류면 실패로 본다. 어느 쪽이든 다시 읽어 sha1을 확인한다.
- manifest의 `file`·`ref` 경로는 `sys|usr/title/<소문자 16진 8자리>/<소문자 16진 8자리>/…`만 받고 `.kptmp`·`.kpold`로 끝나면 거부한다(빌더 `kpkg_manifest.py`와 같은 규칙).
- 파일은 통째로 메모리에 읽는다(한 파일 512 MiB 상한). 대부분 수 MB지만 유럽판 `ConfigTvCap_Eu.szs`는 풀면 약 120MB, Mii 스튜디오 `layout.sgarc.cmp`는 약 140MB다. PC용 CLI로 세 지역 패키지를 적용할 때 메모리를 최대 395MB 썼다. 본체에서는 아직 재지 않았다.

## 시험이 다루는 것

SHA-1 표준 벡터, Yaz0 왕복(무작위·같은 바이트·반복 무늬·최대 길이·창 경계·크기 0/1/7/8/9)과 손으로 만든 스트림·깨진 스트림,
zlib/szlib/bfttf 왕복과 거부, 차분의 모든 연산과 깨진 경우, manifest 정상·오류(줄 번호 포함),
KDF2(파생 원천 zlib·Yaz0·LH, GROUP 세 종류와 겹친 GROUP, 구조 오류 전부)와 압축기 골든 sha1(`tests/test_nested.c`),
설치기 시나리오(적용·이미 적용·알 수 없는 파일·없는 경로·남의 백업·복원·이전 버전에서 업데이트·dry run·ref·bfttf 키),
전원 끊김으로 남을 수 있는 모든 중간 상태에서의 복구, CLI 종료 코드. 닌텐도 파일·키는 쓰지 않는다(전부 시험 안에서 만든 합성 데이터).
