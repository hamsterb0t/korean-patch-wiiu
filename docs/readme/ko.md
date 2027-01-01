[English](../../README.md) · **한국어** · [日本語](ja.md) · [简体中文](zh_cn.md) · [繁體中文](zh_tw.md) · [Français](fr.md) · [Deutsch](de.md) · [Italiano](it.md) · [Español](es.md) · [Português](pt.md) · [Nederlands](nl.md) · [Русский](ru.md)

# Wii U 한국어 패치

Wii U는 한국에 정식 발매되지 않아서 시스템 소프트웨어에 한국어가 없습니다. 이 패치는 일본판·미국판·유럽판 본체의 시스템 소프트웨어를 한국어로 보여 줍니다. Wii U 메뉴, 본체 설정, 유저 설정, 청소년 보호 기능, 친구 목록, Miiverse, 닌텐도 e숍, HOME 버튼 메뉴 등이 대상입니다. Wii U GamePad 화면에 한국어 그림을 넣을 수도 있습니다.

> [!CAUTION]
> **GamePad 화면 한국어에는 위험이 있습니다.** GamePad의 펌웨어가 아니라 언어 그림 데이터를 씁니다. 하지만 쓰는 도중에 전원이나 연결이 끊기면 GamePad 화면 표시가 망가진 채로 남을 수 있고, 공식 복구 수단이 없을 수 있습니다. 앱은 본체에 있는 원본 그림을 그대로 두고, 언제든 원본 그림을 다시 쓸 수 있습니다. 실제 본체에서는 **GamePad 1대로만** 시험했습니다. 본인 책임으로 사용하세요. 자세한 내용은 [GamePad 한국어](#gamepad-한국어)에 있습니다.
>
> **망가지면 알려진 복구 방법은 하드웨어 작업뿐입니다.** GamePad를 분해해 플래시 칩(Micron 25Q256A)에 납땜하거나 칩을 떼어 내고, SPI 프로그래머로 플래시를 다시 써야 합니다. 이를 감수할 수 있을 때만 쓰세요. 참고: [WiiUBrew: GamePad](https://wiiubrew.org/wiki/GamePad) · [GBAtemp: Gamepad repair guide / tools](https://gbatemp.net/threads/idea-gamepad-repair-guide-tools.665684/) · [Kuribo64: WiiU gamepad haxing](https://kuribo64.net/board/thread.php?pid=79544) · [NESdev: Hacking the Wii U Gamepad](https://forums.nesdev.org/viewtopic.php?t=25464)

> [!IMPORTANT]
> **실제 본체 시험은 일본판 Wii U 1대뿐입니다**(시스템 5.5.5 J, 2026-07-04 빌드의 Aroma, GamePad 1대). 미국판·유럽판 본체는 **PC에서만** 확인했습니다(Cemu 2.6, 그리고 원본 파일의 사본에 패치를 설치하고 되돌려 봄). **실제 본체에서는 시험하지 않았습니다.** [실제로 시험한 환경](#실제로-시험한-환경)을 보세요.

## 화면

실제 일본판 Wii U에서 캡처 보드로 찍은 화면입니다.

| Wii U 메뉴 | HOME 버튼 메뉴 |
|---|---|
| ![Wii U 메뉴](../images/real-wiiu-menu.png) | ![HOME 버튼 메뉴](../images/real-home-menu.png) |
| **본체 설정** | **유저 설정** |
| ![본체 설정](../images/real-system-settings.png) | ![유저 설정](../images/real-user-settings.png) |
| **일일 기록** | **일일 기록, 하루** |
| ![일일 기록](../images/real-daily-log-month.png) | ![일일 기록, 하루](../images/real-daily-log-day.png) |
| **친구 목록** | **다운로드 관리** |
| ![친구 목록](../images/real-friend-list.png) | ![다운로드 관리](../images/real-download-management.png) |
| **Miiverse**(대체 서버) | |
| ![Miiverse](../images/real-miiverse.png) | |

그림 두 장의 네트워크 ID는 흐리게 가렸습니다. 게임과 커뮤니티 이름은 원래 이름 그대로입니다.

**GamePad 한국어**를 적용한 실제 GamePad 사진입니다.

| TV 리모컨 | 퀵 스타트(게임 이름 표시) |
|---|---|
| ![TV 리모컨](../images/gamepad-tv-remote.jpg) | ![퀵 스타트(게임 이름 표시)](../images/gamepad-quick-start-name.jpg) |
| **퀵 스타트 설정** | **퀵 스타트 안내 (1)** |
| ![퀵 스타트 설정](../images/gamepad-quick-start-settings.jpg) | ![퀵 스타트 안내 (1)](../images/gamepad-quick-start-guide-1.jpg) |
| **퀵 스타트 안내 (2)** | **알림 수신 안내** |
| ![퀵 스타트 안내 (2)](../images/gamepad-quick-start-guide-2.jpg) | ![알림 수신 안내](../images/gamepad-notifications-guide.jpg) |

미국판·유럽판 시스템 소프트웨어를 **에뮬레이터 Cemu**에서 찍은 화면입니다(실제 본체가 아님).

| | 미국판 | 유럽판 |
|---|---|---|
| 본체 설정(GamePad 화면) | ![미국판 본체 설정](../images/emu-settings-usa.png) | ![유럽판 본체 설정](../images/emu-settings-eur.png) |
| 청소년 보호 기능 | ![미국판 청소년 보호 기능](../images/emu-parental-controls-usa.png) | ![유럽판 청소년 보호 기능](../images/emu-parental-controls-eur.png) |
| 건강과 안전에 관한 주의사항 | ![미국판 건강과 안전에 관한 주의사항](../images/emu-health-and-safety-usa.png) | ![유럽판 건강과 안전에 관한 주의사항](../images/emu-health-and-safety-eur.png) |

설치기 **Korean Patch**의 화면입니다. 첫 화면 두 장은 같은 일본판 Wii U에서 패치를 설치한 뒤 캡처했습니다(일본판 본체는 파일 283개). 나머지는 사진이 아니라, 설치기 자신의 그리기 코드(`homebrew/src/gfx.cpp`, 시험 프로그램은 `homebrew/host_stub/`)와 본체의 글꼴로 PC에서 그린 것입니다. 파일 목록은 11개짜리 짧은 예시입니다(실제 패키지는 697개).

| 첫 화면 | 첫 화면, 영어(− 버튼) |
|---|---|
| ![첫 화면](../images/real-installer-main-ko.png) | ![첫 화면, 영어](../images/real-installer-main-en.png) |
| **A를 누르고 있으면 시작** | **A를 누르고 있으면 시작, 영어** |
| ![A를 누르고 있으면 시작](../images/installer-confirm-ko.png) | ![A를 누르고 있으면 시작, 영어](../images/installer-confirm-en.png) |
| **쓰는 중** | **되돌리기(SD 글꼴 플러그인이 있을 때)** |
| ![쓰는 중](../images/installer-progress-ko.png) | ![되돌리기(SD 글꼴 플러그인이 있을 때)](../images/installer-restore-ko.png) |
| **끝남** | **끝남, 영어** |
| ![끝남](../images/installer-report-ko.png) | ![끝남, 영어](../images/installer-report-en.png) |

> [!WARNING]
> **이 패치는 본체의 시스템 파일을 바꿉니다.** 시스템 글꼴과 시스템 앱의 메시지 파일입니다. 파일이 잘못되면 Wii U 메뉴가 켜지지 않을 수 있습니다. 설치하기 전에 본체를 백업하고(NAND, 가능하면 MLC도), Wii U 메뉴 없이도 쓸 수 있는 복구 수단을 준비하세요. 예: [UDPIH](https://github.com/GaryOderNichts/udpih)와 [recovery_menu](https://github.com/GaryOderNichts/recovery_menu).

> [!NOTE]
> **이 저장소에는 닌텐도 파일이 들어 있지 않습니다.** 한국어 문장, 본체 그림에 대한 한국어 그림의 차분, 도구만 있습니다. 배포 파일에는 프로그램과, 본체 원본 파일과 한국어 파일 사이의 차분이 들어 있습니다. 한국어 파일은 내 본체에서 본체의 파일로 만듭니다.

## 할 수 있는 일

- **시스템 소프트웨어 한국어**: Wii U 메뉴, 본체 설정, 청소년 보호 기능, 유저 설정, 일일 기록, 알림 목록, 친구 목록, HOME 버튼 메뉴, 에러 화면, 앱 이름, 그리고 기본 앱인 Mii 스튜디오, 소프트웨어와 데이터 이사, 본체 업데이트, 다운로드 관리, 인터넷 브라우저, 닌텐도 e숍, Miiverse, 어카운트 설정, Wii U Chat
- **새로 한 번역.** 닌텐도가 Wii U를 한국에 정식 발매했다면 이렇게 냈겠다 싶게, 닌텐도 공식 한국판 3DS의 용어와 문체를 따랐습니다. 다른 사람이 만든 한글 패치의 번역이나 글꼴은 쓰지 않았습니다
- **한글 글자**: 모든 Wii U에 이미 들어 있는 한국어 글꼴(`CafeKr.ttf`)의 한글 11,172자를 기본 시스템 글꼴(`CafeStd.ttf`)에 더합니다. 한글로 입력한 이름이나 닉네임도 보입니다
- **그림 속 한국어**: Miiverse·닌텐도 e숍·인터넷 브라우저 로딩 로고, 소프트웨어와 데이터 이사 시작 화면, 본체 설정과 유저 설정의 TV 안내 그림
- **일본판, 미국판, 유럽판 본체**. 본체 언어 설정과 상관없이 한국어로 나옵니다
- **두 가지 방법**: 설치기 앱으로 본체에 설치하거나, 플러그인 `kopatch-font`로 한국어 글꼴과 앱 이름을 SD 카드에서 읽어 씁니다(본체에 아무것도 쓰지 않음)
- **GamePad 한국어**(선택): GamePad 화면에 한국어 그림을 넣고, 버튼 하나로 원본 그림으로 되돌립니다
- 이용 약관 본문은 원문 그대로 둡니다(번역에는 법적 효력이 없음). 약관 제목, 버튼, 약관을 여는 메뉴는 한국어입니다

## 간단한 설치 방법

1. [Aroma](https://wiiu.hacks.guide/aroma/getting-started)가 있는 일본판·미국판·유럽판 Wii U와, FAT32로 포맷하고 1GB쯤 비어 있는 SD 카드가 필요합니다.
2. 본체를 백업하고 복구 수단을 준비합니다(위의 안내 참고).
3. **Releases**에서 zip을 받아 `wiiu` 폴더를 SD 카드의 맨 위(루트)에 복사합니다. 들어 있는 것은 다음과 같습니다.
   - `wiiu/apps/kopatch.wuhb`: 설치기 **Korean Patch**. **GamePad 한국어**도 이 앱에 있습니다
   - `wiiu/apps/kopatch-backup.wuhb`: **Korean Patch Backup**. 패치가 바꿀 본체 파일을 SD 카드의 `wiiu/kopatch/console-backup-N`에 복사합니다. 본체는 읽기만 합니다
   - `wiiu/apps/kopatch-gamepad.wuhb`: 읽기만 하는 **GamePad Check**(아래 참고)
   - `wiiu/kopatch/`: 세 지역 모두를 담은 패키지(`manifest.txt`와 `diffs/`), Korean Patch Backup이 쓰는 `backup-list.txt`, GamePad 한국어에 쓰는 `gamepad/ko_00.kpd` … `ko_12.kpd`
4. Aroma로 Wii U를 켭니다. 원하면 먼저 **Korean Patch Backup**을 실행하고 그 폴더를 PC에 보관해 두세요.
5. Wii U 메뉴에서 **Korean Patch**를 엽니다.
6. 목록을 확인하고 **A**를 누른 뒤, **A**를 3초 동안 누르고 있으면 시작합니다. 끝날 때까지 전원을 끄거나 SD 카드를 빼지 마세요.
7. 문제 없이 끝나면 **B**를 눌러 Wii U 메뉴로 나갑니다. 전원 버튼으로 본체를 끄고, 전원 코드를 뽑고 10초 뒤 다시 꽂은 다음 켭니다. 시험한 본체에서는 AC 어댑터를 뽑았다 꽂은 뒤에야 새 글꼴이 나왔으니 이 단계를 건너뛰지 마세요.

설치기는 파일을 바꾸기 전에 하나하나 확인합니다. 예상한 원본과 다른 파일이 있으면(다른 지역, 다른 시스템 버전, 다른 패치) 아무것도 설치하지 않고 이유를 보여 줍니다. 원본은 `wiiu/kopatch/backup/`에 백업해 두고, **X: 백업에서 복원**으로 되돌립니다. 이 폴더는 지우지 마세요. SD 카드에 플러그인 `kopatch-font.wps`가 있으면 복원할 때 플러그인도 끌지 고를 수 있습니다(**Y**, 기본은 '예'). 이름을 `kopatch-font.wps.off`로 바꾸며, 다시 시작하면 적용됩니다. 나중에 다시 설치할 때 다시 켤 수 있습니다. 설치기 화면은 한국어이고, − 버튼으로 영어로 바꿀 수 있습니다. 다른 패치를 넣었던 파일은 사본을 `wiiu/kopatch/backup-other/`에 남기며, 설치 화면에서 **X**를 누르면 닌텐도 서버에서 원본을 받아 바꾼 뒤 설치합니다. 백업이 없어 되돌릴 수 없는 파일도 같은 방법으로 되돌립니다(인터넷 필요, 실제 본체 시험 안 됨).

### 본체를 바꾸지 않는 방법: SD 글꼴 플러그인

zip에는 `optional-sd-font-plugin` 폴더도 있습니다. Aroma 플러그인 `kopatch-font.wps`(`wiiu/environments/aroma/plugins/`에 넣음)는 본체 글꼴 대신 SD 카드의 `wiiu/kopatch/CafeStd.ttf`를 앱에 주고, 시스템 앱의 이름을 `wiiu/kopatch/names.txt`의 이름으로 바꿉니다. 본체에는 아무것도 쓰지 않습니다. 플러그인을 빼면 모두 원래대로 돌아옵니다.

- **글꼴 파일은 배포 파일에 없습니다.** 내 본체의 글꼴로 PC에서 만듭니다. 본체의 `storage_mlc/sys/title/0005001b/10042400/content/`에서 `CafeStd.ttf`와 `CafeKr.ttf`를 복사해 오고(예: FTP), `python tools/font_merge.py --std CafeStd.ttf --kr CafeKr.ttf --out CafeStd-ko.ttf`를 실행한 뒤(Python 3.11과 `pip install fonttools`), 결과를 SD 카드에 `wiiu/kopatch/CafeStd.ttf`라는 이름으로 넣습니다.
- 그 파일이 본체에 이미 있는 글꼴과 똑같으면(예: 패치를 설치한 뒤) 플러그인은 아무것도 바꾸지 않습니다.
- **중국어 한자**(중국어 키보드로 입력한 폴더 이름 등): 같은 방법에 `--cn CafeCn.ttf`(같은 폴더에 있음)를 더해 `wiiu/kopatch/CafeStd-cn.ttf`를 만듭니다. 플러그인 설정 **Chinese characters**로 언제 쓸지 정합니다: *with the Chinese keyboard*(기본값: 별도의 다국어 키보드 플러그인이 `wiiu/ukbd_settings.txt`에서 중국어 입력을 켰을 때만), *off*, *on*. 바꾼 설정은 본체를 다음에 켤 때부터 적용됩니다. 이 글꼴은 시스템 소프트웨어에만 주고 게임에는 절대 주지 않습니다. 게임(Wii Sports Club)에 줬더니 영어 낱말 사이의 띄어쓰기가 사라졌기 때문입니다.

## GamePad 한국어

> [!WARNING]
> - GamePad의 **언어 그림 데이터**를 씁니다. GamePad 펌웨어는 건드리지 않습니다.
> - 쓰는 도중에 전원이나 GamePad 연결이 끊기면 GamePad 화면 표시가 망가진 채로 남을 수 있습니다. **공식 복구 수단이 없을 수 있습니다.**
> - 한국어 파일은 본체가 가진 그림 파일로 본체에서 만들고, 보내기 전에 두 파일 모두 알려진 값과 대조합니다. **원본으로 되돌리기**는 언제든 본체의 원본 그림을 다시 씁니다.
> - 실제 본체에서는 **GamePad 1대로만** 시험했습니다.
> - 본인 책임으로 사용하세요.

1. 먼저 **GamePad Check**(`kopatch-gamepad.wuhb`)를 실행해 두면 좋습니다. 읽기만 하는 앱으로, GamePad가 알려 주는 정보와 본체에 있는 GamePad 데이터 사본을 SD 카드의 새 폴더 `wiiu/kopatch/gamepad-backup-N`에 저장합니다.
2. SD 카드의 `wiiu/kopatch/gamepad/`에 내 GamePad 언어에 맞는 파일(`ko_NN.kpd`, zip에 13개 모두 있음)이 있는지 확인합니다.
3. **Korean Patch**를 열고 **+**(**+: 게임패드 한국어**)를 누릅니다. 이 버튼은 설치기가 한국어를 표시할 수 있을 때, 즉 패치를 설치한 뒤나 SD 글꼴 플러그인을 쓸 때 나옵니다.
4. **한국어로 바꾸기**를 고릅니다. 앱이 충전기를 확인하고(뽑고 A, 다시 꽂기), 이어서 TV를 확인합니다. 쓰는 동안 GamePad 화면이 꺼지고 안내는 TV에만 나오기 때문입니다. TV에 나오는 버튼 세 개를 차례로 누르면 쓰기가 시작됩니다.
5. 쓰는 데 약 3분이 걸립니다. GamePad를 본체 가까이에 두고, 충전기를 꽂아 둔 채 아무것도 끄지 마세요.
6. **원본으로 되돌리기**도 같은 순서로 본체의 원본 그림을 다시 씁니다.

앱이 아는 버전(0x1702)의 언어 데이터를 가진 GamePad만 받습니다. 본체 언어를 바꾸면 GamePad에는 본체의 원본 그림이 다시 들어갑니다. 그때는 다시 실행하세요. 결과가 확실하지 않을 때는 본체를 껐다 켠 뒤 다시 열면 지금 GamePad에 어떤 그림이 있는지 보여 줍니다. 모든 기록은 `wiiu/kopatch/gamepad/log.txt`에 남습니다.

## 바뀌는 것

| 위치 | 내용 | 되돌리는 방법 |
|---|---|---|
| 본체 메모리(MLC), 설치기를 쓸 때 | 시스템 글꼴 `CafeStd.ttf`, 시스템 앱의 메시지 파일, 앱 이름(`meta.xml`), 전자 설명서, 일부 그림 파일. 정확한 목록은 `manifest.txt` | 설치기의 **X: 백업에서 복원**, 또는 `wiiu/kopatch/backup/`의 파일을 되돌려 놓기 |
| SD 카드, `wiiu/kopatch/` | 패키지, 원본 백업, `log.txt` | 복원한 **뒤에** 지우기 |
| SD 카드, `wiiu/environments/aroma/plugins/`(플러그인을 쓸 때만) | `kopatch-font.wps` | 파일 지우기, 또는 **X: 백업에서 복원**에서 끄기(이름을 `kopatch-font.wps.off`로 바꿈) |
| GamePad(GamePad 한국어를 쓸 때만) | 언어 그림 데이터 | **원본으로 되돌리기** |

바뀌지 않는 것: 본체 언어와 지역 설정, 유저·Mii·저장 데이터, 게임, vWii(Wii 모드), 한국어 글꼴 `CafeKr.ttf`, GamePad 펌웨어.

`CafeStd.ttf`가 2022년에 나온 예전 한글 패치의 글꼴이면 설치기는 그 글꼴을 그대로 두고 나머지를 설치합니다. 복원할 때도 그 글꼴은 그대로 둡니다.

설치기가 도중에 멈춰도 대부분은 본체에 온전한 파일이 하나 남고, 설치기를 다음에 실행할 때 정리합니다. Wii U 메뉴가 켜지지 않으면 준비해 둔 복구 수단과 SD 카드의 백업을 쓰세요. 위험, 특히 조심할 파일, 복구 방법은 [docs/INSTALL.md](../INSTALL.md)에 자세히 있습니다.

## 실제로 시험한 환경

> [!IMPORTANT]
> v1.1의 설치기는 실제 본체에서 실행해 보지 않았습니다. 아래의 본체 시험 결과는 v1.0의 것입니다.

| 본체 | 시스템 | 홈브류 | 시험한 것 |
|---|---|---|---|
| Wii U 일본판, GamePad 1대 | 5.5.5 J | Aroma, 2026-07-04 빌드 | 실제 본체에서: 설치기(패치의 모든 파일을 여러 번에 나눠 설치), Korean Patch Backup, GamePad Check, GamePad 한국어(한국어로 바꾸기와 원본으로 되돌리기), SD 글꼴 플러그인(Wii U 메뉴, 그리고 기본 설정으로 Wii Sports Club) |
| PC의 Cemu 2.6, 미국판·유럽판 시스템 파일 | 닌텐도 업데이트 서버의 최신판 | 없음 | 시스템 소프트웨어의 한국어 화면, 원본 파일의 사본에 패키지를 설치하고 되돌리기(되돌린 파일은 원본과 같았음) |

배포 파일은 이 시험 뒤에, 같은 도구와 번역(그 뒤에 고친 번역 일부 포함)으로 만들었습니다. 배포 파일 전체는 PC에서만 확인했습니다.

**그 밖의 환경은 실제 본체에서 시험하지 않았습니다.** 예를 들면 다음과 같습니다.

- 미국판·유럽판 본체. PC에서만 확인했습니다
- 시험한 1대 말고 다른 GamePad
- 다른 시스템 버전, 다른 버전의 Aroma

Wii U 메뉴 자체는 Cemu에서 켜지지 않아서(에러 157-9999) 실제 일본판 본체에서만 확인했습니다.

다른 본체에서 써 보셨다면 이슈를 열어 결과를 알려 주세요.

## 닌텐도 파일은 들어 있지 않습니다

이 저장소와 배포 파일에는 닌텐도의 프로그램, 글꼴, 파일 통째가 없습니다. 패치에는 한국어 문장과 본체 파일에 대한 차분만 들어 있고, 본체의 파일이 있어야만 쓸모가 있습니다. 원본 파일은 사용하기 전에, 만든 파일은 만든 뒤에 모두 검사합니다. 내 본체에서 만든 파일, 백업, GamePad 데이터(`eeprom.bin`은 그 GamePad만의 것)는 다른 사람에게 나눠 주거나 이슈에 첨부하지 마세요.

## 작동 방식

내 본체의 파일로 패치를 어떻게 만드는지, 설치기가 시스템 파일을 어떻게 안전하게 바꾸는지, GamePad 한국어와 SD 글꼴 플러그인이 어떻게 작동하는지 설명합니다.

**[작동 방식 읽기](../how-it-works/ko.md)**

## 개발자용

| 폴더 | 내용 |
|---|---|
| `translations/` | 한국어 문장(일본어판 라벨 → 한국어), 용어집, 그림용 레시피와 차분 |
| `tools/` | 내 원본 파일로 패치 빌드, 검사(글자 넘침, 태그, 문체), 패키지 만들기, 글꼴 만들기 |
| `engine/` | 설치기의 C 엔진: 차분, 확인, 백업과 복원 |
| `homebrew/` | GamePad 한국어가 든 설치기, Korean Patch Backup, GamePad Check(Aroma, `.wuhb`) |
| `sdfont/` | SD 글꼴 플러그인 `kopatch-font`(Aroma, `.wps`) |
| `tests/` | PC에서 돌리는 시험 |

빌드 방법: [docs/DEVELOPMENT.md](../DEVELOPMENT.md), [docs/BUILD-PACKAGE.md](../BUILD-PACKAGE.md). 한국어 GamePad 그림을 만든 도구는 이 저장소에 없고, `ko_NN.kpd` 파일은 배포 파일에 있습니다.

## 크레딧

- 이 저장소의 코드와 문서는 Claude Code를 사용해 Claude(Anthropic)와 함께 작성했습니다. [CREDITS.md](../../CREDITS.md)를 보세요.
- 용어와 문체는 닌텐도 공식 한국판 3DS를 따랐습니다.
- 그림 한 장(유저 설정의 Wii U Chat 사진)의 손글씨는 나눔손글씨 펜(NAVER, SIL Open Font License 1.1)으로 썼습니다. 글꼴 파일은 들어 있지 않습니다.

## 라이선스

[MIT License](../../LICENSE). 배포 파일의 프로그램에는 각자의 라이선스를 가진 라이브러리도 들어 있습니다. [THIRD_PARTY.md](../../THIRD_PARTY.md)를 보세요.

hamsterb0t의 비공식 팬 프로젝트입니다. 닌텐도가 만들거나 지원하는 것이 아닙니다. Wii U, Wii U GamePad, Miiverse, 닌텐도 e숍(Nintendo eShop)은 닌텐도의 상표입니다. 본인 책임으로 사용하고 백업을 해 두세요.
