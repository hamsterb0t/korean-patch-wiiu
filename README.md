**English** · [한국어](docs/readme/ko.md) · [日本語](docs/readme/ja.md) · [简体中文](docs/readme/zh_cn.md) · [繁體中文](docs/readme/zh_tw.md) · [Français](docs/readme/fr.md) · [Deutsch](docs/readme/de.md) · [Italiano](docs/readme/it.md) · [Español](docs/readme/es.md) · [Português](docs/readme/pt.md) · [Nederlands](docs/readme/nl.md) · [Русский](docs/readme/ru.md)

# Korean Patch for Wii U

The Wii U was never sold in Korea, so its system software has no Korean. This patch shows the system software of Japanese, American and European consoles in Korean: the Wii U Menu, System Settings, User Settings, Parental Controls, Friend List, Miiverse, Nintendo eShop, the HOME Menu and more. It can also put Korean pictures on the screen of the Wii U GamePad.

> [!CAUTION]
> **Korean on the GamePad screen has a risk.** It writes the GamePad's language pictures, not its firmware. But if the power or the connection is lost while it writes, the GamePad's screen may stay broken, and there may be no official way to repair it. The app keeps the console's original pictures and can write them back at any time. It was tested on a real console with **only one GamePad**. Use it at your own risk. See [GamePad in Korean](#gamepad-in-korean).
>
> **If it breaks, the only known repair is hardware work:** open the GamePad, solder to (or remove) its flash chip (Micron 25Q256A) and rewrite the flash with an SPI programmer. Only try GamePad Korean if you accept that. References: [WiiUBrew: GamePad](https://wiiubrew.org/wiki/GamePad) · [GBAtemp: Gamepad repair guide / tools](https://gbatemp.net/threads/idea-gamepad-repair-guide-tools.665684/) · [Kuribo64: WiiU gamepad haxing](https://kuribo64.net/board/thread.php?pid=79544) · [NESdev: Hacking the Wii U Gamepad](https://forums.nesdev.org/viewtopic.php?t=25464)

> [!IMPORTANT]
> **Tested on a real console: only one Japanese Wii U** (system 5.5.5 J, Aroma build of 2026-07-04, one GamePad). American and European consoles were checked **only on a PC** (Cemu 2.6, and installing and restoring the patch on copies of the original files). **They have not been tested on a real console.** See [What has been tested](#what-has-been-tested).

## Pictures

On a real Japanese Wii U, taken with a capture card:

| Wii U Menu | HOME Menu |
|---|---|
| ![Wii U Menu](docs/images/real-wiiu-menu.png) | ![HOME Menu](docs/images/real-home-menu.png) |
| **System Settings** | **User Settings** |
| ![System Settings](docs/images/real-system-settings.png) | ![User Settings](docs/images/real-user-settings.png) |
| **Daily Log** | **Daily Log, one day** |
| ![Daily Log](docs/images/real-daily-log-month.png) | ![Daily Log, one day](docs/images/real-daily-log-day.png) |
| **Friend List** | **Download Management** |
| ![Friend List](docs/images/real-friend-list.png) | ![Download Management](docs/images/real-download-management.png) |
| **Miiverse** (on a replacement server) | |
| ![Miiverse](docs/images/real-miiverse.png) | |

The Network ID in two pictures is blurred. Names of games and of communities stay as they are.

Photos of the real GamePad with **GamePad in Korean**:

| TV Remote | Quick Start, with the name of a game |
|---|---|
| ![TV Remote](docs/images/gamepad-tv-remote.jpg) | ![Quick Start, with the name of a game](docs/images/gamepad-quick-start-name.jpg) |
| **Quick Start settings** | **Quick Start guide (1)** |
| ![Quick Start settings](docs/images/gamepad-quick-start-settings.jpg) | ![Quick Start guide (1)](docs/images/gamepad-quick-start-guide-1.jpg) |
| **Quick Start guide (2)** | **Guide to receiving notifications** |
| ![Quick Start guide (2)](docs/images/gamepad-quick-start-guide-2.jpg) | ![Guide to receiving notifications](docs/images/gamepad-notifications-guide.jpg) |

American and European system software in the **Cemu emulator** (not a real console):

| | American | European |
|---|---|---|
| System Settings (GamePad screen) | ![American System Settings](docs/images/emu-settings-usa.png) | ![European System Settings](docs/images/emu-settings-eur.png) |
| Parental Controls | ![American Parental Controls](docs/images/emu-parental-controls-usa.png) | ![European Parental Controls](docs/images/emu-parental-controls-eur.png) |
| Health and Safety Information | ![American Health and Safety Information](docs/images/emu-health-and-safety-usa.png) | ![European Health and Safety Information](docs/images/emu-health-and-safety-eur.png) |

The screens of the installer **Korean Patch**. The two start screens were captured on the same Japanese Wii U after the patch was installed (283 files on a Japanese console). The others are not photos: they were drawn on a PC by the installer's own drawing code (`homebrew/src/gfx.cpp`, with the test program in `homebrew/host_stub/`) and the fonts of a console, with a short sample list of 11 files (the real package has 697):

| Start screen | Start screen, in English (− button) |
|---|---|
| ![Start screen](docs/images/real-installer-main-ko.png) | ![Start screen, in English](docs/images/real-installer-main-en.png) |
| **Hold A to start** | **Hold A to start, in English** |
| ![Hold A to start](docs/images/installer-confirm-ko.png) | ![Hold A to start, in English](docs/images/installer-confirm-en.png) |
| **While it writes** | **Restore, with the SD font plugin** |
| ![While it writes](docs/images/installer-progress-ko.png) | ![Restore, with the SD font plugin](docs/images/installer-restore-ko.png) |
| **Finished** | **Finished, in English** |
| ![Finished](docs/images/installer-report-ko.png) | ![Finished, in English](docs/images/installer-report-en.png) |

> [!WARNING]
> **This patch replaces system files of the console**: the system font and the message files of system apps. If a file is wrong, the Wii U Menu may not start any more. Before you install, make a backup of the console (NAND, and the MLC if you can) and prepare a way to repair it that works even without the Wii U Menu, such as [UDPIH](https://github.com/GaryOderNichts/udpih) with [recovery_menu](https://github.com/GaryOderNichts/recovery_menu).

> [!NOTE]
> **There are no Nintendo files in this repository.** It holds the Korean texts, the differences between the Korean pictures and the console's own pictures, and the tools. The download holds the programs and the differences between the console's original files and the Korean files. The Korean files are made on your console from its own files.

## What it does

- **Korean system software**: Wii U Menu, System Settings, Parental Controls, User Settings, Daily Log, Notifications, Friend List, HOME Menu, error screens and app names, and the built-in apps Mii Maker, System Transfer, System Update, Download Management, Internet Browser, Nintendo eShop, Miiverse, Account Settings and Wii U Chat
- **A new translation.** It follows the words and style of Nintendo's official Korean 3DS, as if Nintendo had released the Wii U in Korea. No translations or fonts from other people's Korean patches were used
- **Korean letters**: all 11,172 Hangul syllables from the Korean font that is already on every Wii U (`CafeKr.ttf`) are added to the standard system font (`CafeStd.ttf`), so names and nicknames typed in Korean show too
- **Korean in pictures**: the loading logos of Miiverse, Nintendo eShop and Internet Browser, the System Transfer start screen, and the TV guide pictures of System Settings and User Settings
- **Japanese, American and European consoles**. Korean is shown whatever language the console is set to
- **Two ways to use it**: install it into the console with the installer app, or load the Korean font and app names from the SD Card with the plugin `kopatch-font` (nothing is written to the console)
- **GamePad in Korean** (optional): Korean pictures on the GamePad screen, and the original pictures back with one button
- The terms of use stay in the original language (a translation has no legal force). Their titles, buttons and the menus that open them are in Korean

## Install in short

1. You need a Japanese, American or European Wii U with [Aroma](https://wiiu.hacks.guide/aroma/getting-started) and an SD Card formatted as FAT32 with about 1 GB free.
2. Make a backup of the console and prepare a way to repair it (see above).
3. Download the zip from **Releases** and copy the folder `wiiu` to the root of the SD Card. It holds:
   - `wiiu/apps/kopatch.wuhb`: the installer **Korean Patch**. It also has **GamePad in Korean**
   - `wiiu/apps/kopatch-backup.wuhb`: **Korean Patch Backup**, which copies the console files that the patch replaces to `wiiu/kopatch/console-backup-N` on the SD Card. It only reads the console
   - `wiiu/apps/kopatch-gamepad.wuhb`: **GamePad Check**, which only reads (see below)
   - `wiiu/kopatch/`: the package (`manifest.txt` and `diffs/`) for all three regions, `backup-list.txt` for Korean Patch Backup, and `gamepad/ko_00.kpd` … `ko_12.kpd` for GamePad in Korean
4. Start the Wii U with Aroma. If you like, run **Korean Patch Backup** first and keep its folder on your PC.
5. Open **Korean Patch** from the Wii U Menu.
6. Check the list, press **A**, and hold **A** for three seconds to start. Do not turn off the console or take out the SD Card until it is done.
7. When it finishes without problems, press **B** to exit to the Wii U Menu. Turn the console off with the POWER button, unplug the power cord, wait 10 seconds, plug it back in and turn the console on. On the tested console the new font appeared only after the AC adapter had been unplugged, so do not skip this.

The installer checks every file before it changes it. If a file is not the original it expects (another region, another system version, another patch), it installs nothing and tells you why. The installer keeps a backup of the originals in `wiiu/kopatch/backup/`; **X: Restore from backup** puts them back. Do not delete this folder. If the plugin `kopatch-font.wps` is on the SD Card, the restore also offers to turn it off (**Y**, yes by default): it renames it to `kopatch-font.wps.off`, which takes effect after a restart. A later install offers to turn it back on. The screens of the installer are in Korean; the − button switches them to English. Files changed by another patch are copied to `wiiu/kopatch/backup-other/`; if you press **X** on the install screen, the installer downloads the originals from Nintendo's server, puts them back and installs. Restoring does the same for files that have no backup (needs the Internet; not yet tried on a real console).

### Without changing the console: SD font plugin

The zip also has the folder `optional-sd-font-plugin`. The Aroma plugin `kopatch-font.wps` (put it in `wiiu/environments/aroma/plugins/`) gives apps the font `wiiu/kopatch/CafeStd.ttf` from the SD Card instead of the console's font, and replaces the names of system apps with the names in `wiiu/kopatch/names.txt`. It writes nothing to the console. Without the plugin, everything is as before.

- **The font file is not in the download.** Make it on a PC from your own console's fonts: copy `CafeStd.ttf` and `CafeKr.ttf` from `storage_mlc/sys/title/0005001b/10042400/content/` of your console (for example over FTP), then run `python tools/font_merge.py --std CafeStd.ttf --kr CafeKr.ttf --out CafeStd-ko.ttf` (Python 3.11 and `pip install fonttools`) and copy the result to the SD Card as `wiiu/kopatch/CafeStd.ttf`.
- If that file is the very font that the console already has (for example after you installed the patch), the plugin replaces nothing.
- **Chinese characters** (for text typed with a Chinese keyboard, such as folder names): make `wiiu/kopatch/CafeStd-cn.ttf` the same way, adding `--cn CafeCn.ttf` (from the same folder). The plugin setting **Chinese characters** decides when it is used: *with the Chinese keyboard* (default: only when a separate multilingual keyboard plugin has Chinese input turned on in `wiiu/ukbd_settings.txt`), *off* or *on*. The change counts from the next start of the console. This font is given only to system software, never to games: with it, a game (Wii Sports Club) lost the spaces between English words.

## GamePad in Korean

> [!WARNING]
> - It writes the GamePad's **language pictures**. It does not touch the GamePad's firmware.
> - If the power or the connection to the GamePad is lost while it writes, the GamePad's screen may stay broken. **There may be no official way to repair it.**
> - The Korean file is made on the console from its own picture file, and both are checked against known values before anything is sent. **원본으로 되돌리기** (Back to the original) writes the console's original pictures again at any time.
> - It was tested on a real console with **only one GamePad**.
> - Use it at your own risk.

1. Optionally, first run **GamePad Check** (`kopatch-gamepad.wuhb`). It only reads, and saves what the GamePad reports and the console's copies of the GamePad data to a new folder `wiiu/kopatch/gamepad-backup-N` on the SD Card.
2. Make sure that `wiiu/kopatch/gamepad/` on the SD Card has the file for your GamePad's language (`ko_NN.kpd`; the zip has all 13).
3. Open **Korean Patch** and press **+** (**+: 게임패드 한국어**). The button is there when the installer can show Korean, that is after the patch is installed or with the SD font plugin.
4. Choose **한국어로 바꾸기** (Change to Korean). The app checks the charger (take it out, press A, put it back), then the TV: the GamePad screen turns off while it writes, so the steps are shown on the TV. Press the three buttons that the TV shows. Then the writing starts.
5. Writing takes about three minutes. Keep the GamePad near the console and the charger in, and do not turn anything off.
6. **원본으로 되돌리기** (Back to the original) writes the console's original pictures again in the same way.

Only GamePads whose language data has the version the app knows (0x1702) are accepted. If the console's language is changed, the GamePad gets the console's original pictures again. Then run it again. If a result is not certain, restart the console and open it again: it shows which pictures the GamePad has now. Everything is written to `wiiu/kopatch/gamepad/log.txt`.

## What it changes

| Where | What | How to undo |
|---|---|---|
| Console memory (MLC), with the installer | the system font `CafeStd.ttf`, message files, app names (`meta.xml`), manuals and some picture files of the system apps. The exact list is in `manifest.txt` | **X: Restore from backup** in the installer, or copy the files from `wiiu/kopatch/backup/` back |
| SD Card, `wiiu/kopatch/` | the package, the backup of the originals, `log.txt` | delete it **after** restoring |
| SD Card, `wiiu/environments/aroma/plugins/` (only with the plugin) | `kopatch-font.wps` | delete the file, or turn it off with **X: Restore from backup** (renames it to `kopatch-font.wps.off`) |
| GamePad (only with GamePad in Korean) | its language pictures | **원본으로 되돌리기** (Back to the original) |

Not changed: the console's language and region, users, Mii and save data, games, vWii (Wii mode), the Korean font `CafeKr.ttf`, and the GamePad's firmware.

If `CafeStd.ttf` is the Korean font of an older community patch from 2022, the installer leaves that font as it is and installs the rest; restoring then also leaves that font.

If the console stops in the middle of the installer, a whole file is still left on the console in most cases, and the installer cleans up at its next start. If the Wii U Menu does not start, use your repair tool and the backup on the SD Card. [docs/INSTALL.md](docs/INSTALL.md) (in Korean) explains the risks, the files that matter most, and the repair in detail.

## What has been tested

> [!IMPORTANT]
> The installer in v1.1 has not been run on a real console. The real-console results below are from v1.0.

| Console | System | Homebrew | What was tested |
|---|---|---|---|
| Wii U, Japan, with one GamePad | 5.5.5 J | Aroma, build of 2026-07-04 | on the real console: the installer (all files of the patch, installed in several steps), Korean Patch Backup, GamePad Check, GamePad in Korean (change to Korean and back to the original), and the SD font plugin (Wii U Menu, and Wii Sports Club with the default setting) |
| Cemu 2.6 on a PC, American and European system files | the latest from Nintendo's update server | none | the Korean screens of the system software; installing and restoring the package on copies of the original files (the restored files were the same as the originals) |

The download was built after these tests, from the same tools and translations with some later fixes of the translation. As a whole it was checked on a PC only.

**Nothing else has been tested on a real console.** That includes:

- American and European consoles. They were checked on a PC only
- GamePads other than the one tested
- other system versions, and other versions of Aroma

The Wii U Menu itself does not start in Cemu (error 157-9999), so it was checked only on the real Japanese console.

If you try it on another console, please open an issue and say how it went.

## No Nintendo files inside

Neither this repository nor the download contains Nintendo's programs, fonts or whole files. The patch holds the Korean texts and the differences to the console's own files, and they are only useful together with those files. Every original file is checked before it is used, and every result afterwards. Please do not share the files made on your console, your backups or the GamePad data (`eeprom.bin` belongs to your GamePad), and do not attach them to issues.

## How it works

How the patch is made from your console's own files, how the installer replaces system files safely, and how GamePad in Korean and the SD font plugin work.

**[Read how it works](docs/how-it-works/en.md)**

## For developers

| Folder | Content |
|---|---|
| `translations/` | the Korean texts (Japanese label → Korean), the glossary, the recipes and differences for pictures |
| `tools/` | building the patch from your own original files, the checks (overflow, tags, style), the package maker, the font maker |
| `engine/` | the installer's engine in C: differences, checks, backup and restore |
| `homebrew/` | the installer with GamePad in Korean, Korean Patch Backup and GamePad Check (Aroma, `.wuhb`) |
| `sdfont/` | the SD font plugin `kopatch-font` (Aroma, `.wps`) |
| `tests/` | tests that run on a PC |

How to build: [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md) and [docs/BUILD-PACKAGE.md](docs/BUILD-PACKAGE.md) (in Korean). The tool that made the Korean GamePad pictures is not in this repository; the files `ko_NN.kpd` are in the download.

## Credits

- The code and documentation in this repository were written with Claude (Anthropic) using Claude Code. See [CREDITS.md](CREDITS.md).
- Words and style follow Nintendo's official Korean 3DS.
- The handwriting in one picture (the Wii U Chat photo in User Settings) uses Nanum Pen Script (NAVER, SIL Open Font License 1.1). The font itself is not included.

## License

[MIT License](LICENSE). The programs in the download also contain libraries with their own licenses: see [THIRD_PARTY.md](THIRD_PARTY.md).

This is an unofficial fan project by hamsterb0t. It is not made or supported by Nintendo. Wii U, Wii U GamePad, Miiverse and Nintendo eShop are trademarks of Nintendo. Use it at your own risk and keep a backup.
