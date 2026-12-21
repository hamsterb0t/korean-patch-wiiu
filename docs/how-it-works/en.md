# How Korean Patch for Wii U works

**English** · [한국어](ko.md) · [日本語](ja.md) · [简体中文](zh_cn.md) · [繁體中文](zh_tw.md) · [Français](fr.md) · [Deutsch](de.md) · [Italiano](it.md) · [Español](es.md) · [Português](pt.md) · [Nederlands](nl.md) · [Русский](ru.md)

This page explains where the Korean comes from, why the download contains no Nintendo files, what the installer does on the console, and how GamePad in Korean and the SD font plugin work. You do not need it to install the patch. For that, see the [README](../../README.md).

## 1. What has to change

The system software of the Wii U is a set of titles in the console's internal storage (MLC). The texts, pictures and fonts are files inside them:

| What | Where (examples) | Kind of file |
|---|---|---|
| system font | title `0005001B10042400`, `content/CafeStd.ttf` | TrueType font |
| messages of System Settings, User Settings … | `content/Common/Message/AllMessage.szs` | MSBT files in a SARC archive, compressed with Yaz0 |
| HOME Menu, error screens | `Hbm.pack`, `erreula.pack` | archives with layouts and messages |
| app names | `meta/meta.xml` | XML |
| Miiverse, Nintendo eShop, Internet Browser, Account Settings | `.oma` | archives of the NWF framework, with zlib-compressed parts |
| built-in apps such as Mii Maker or System Transfer | `.msbt`, `.msbt.zlb`, `.sgarc` | MSBT, alone or packed |
| electronic manuals | `.bfma` | archives with zlib-compressed pages and JPEG pictures |
| Wii U Chat | `content/art/FE/<language>.data` | a string table of its own (NLOC) |

Japanese, American and European consoles have different titles for the same app (the title ID differs in one digit: 0 Japan, 1 Americas, 2 Europe), and the files inside are not exactly the same. The released package covers 697 files of the three regions.

## 2. The Korean texts

The translation is kept as text in `translations/`: for every message, its label in the Japanese file and the Korean sentence. Control tags (colours, variables such as a user name, line breaks) are written as `{group:kind:value}` and must stay where the original has them. Sentences that exist only in the American and European software, or whose tags are arranged differently there, are translated from English (`translations/regional/`).

The tools put these sentences back into the console's own files and change nothing else: in an MSBT file only the text block is rebuilt, the other blocks stay byte for byte. Before a release, checks run over all of it:

- `tools/fitcheck.py` measures every sentence with the font and the text box of its layout (BFLYT) and reports text that would not fit.
- `tools/trcheck.py` checks that tags come in pairs, the spacing, the particles after variables and the terms of the glossary.
- `tools/manual.py` lays out the manual pages again, and `tools/manual_overlap.py` looks for Korean lines that now cover a picture.

The words and style follow Nintendo's official Korean 3DS ([style guide](../style-guide-ko.md), in Korean).

## 3. Korean letters

Every Wii U already has a Korean font, `CafeKr.ttf`, but the system software draws most text with the standard font `CafeStd.ttf`, which has no Hangul. `tools/font_merge.py` makes a new `CafeStd.ttf`: the original, plus the outlines of all 11,172 Hangul syllables (and the compatibility jamo) from `CafeKr.ttf`. The letters that were already there do not change.

In the package this font is not stored as a font. Its difference (see below) names `CafeKr.ttf` as a second source, so the Hangul outlines are copied on the console from the console's own `CafeKr.ttf`.

## 4. Korean pictures

Some texts are pictures: the loading logos of Miiverse, Nintendo eShop and the Internet Browser, the start screen of System Transfer, the TV guide pictures in System Settings and User Settings, and pictures in the manuals. For each one there is a finished Korean picture (a "master"). The repository does not contain the masters, because they are drawn over Nintendo's pictures. It contains the **XOR difference** between each master and the console's original texture (`translations/images/diff/`). Only with the same original does the difference give the master back, and its SHA-1 is checked.

`tools/texture.py` then encodes the master like the original: same size, same GX2 format, same tiling and swizzling. Blocks of 4×4 pixels that did not change keep the original bytes. One master goes into every region and every language slot of the same archive.

## 5. A package made of differences

The patch is built once by the maintainer, from the original files of the three regions: `tools/build_release.py` makes the Korean files, and `tools/kpkg.py build` compares each of them with its original and writes only the **difference**. The format is described exactly in [package-format.md](../package-format.md) (in Korean). In short:

- `manifest.txt` lists every file: its path, the SHA-1 of the original, how the file is packed, the SHA-1 of the result and the name of its difference.
- A difference (`.kdf`) is a list of three operations that build the result from the start: **COPY** a piece of a source, **ADD** new bytes, **FILL** with one byte. Source 0 is the console's original file. Further sources (`ref`) are other files of the console, such as `CafeKr.ttf` for the font.

### Differences between unpacked files

Many files are compressed. A few changed sentences change almost every compressed byte, so a difference between the compressed files would be as large as the file and would carry Nintendo's bytes. That is why the differences are made between the **unpacked** contents: Yaz0 (`.szs`) is unpacked to its SARC archive, zlib to its contents. The console unpacks its original in the same way, applies the difference, checks the SHA-1 of the result and packs it again.

Some files have compressed parts **inside**: the zlib pages of a manual, the Yaz0 layouts inside a `.pack`, the zlib body of an NWF `.oma`. For these there is a second kind of difference, **KDF2**:

- *Derived sources* are parts of the original, unpacked on the console, which COPY can then use. So the Nintendo parts that did not change are taken from the console, not from the package.
- In a *GROUP*, the operations build an unpacked part, and the console compresses it again (zlib, or Yaz0 and LH with the engine's own compressors).

The result is checked over the whole file, compressed parts included. That only works if the console's compressor gives exactly the same bytes as the maintainer's build, so the build tools make these parts with the very same compressors. If the console's zlib ever gave other bytes, the SHA-1 would not match and the file would not be installed: safe, but not installed.

The builder stops if a whole Nintendo file member (64 bytes or more) would end up in ADD, and it warns about every longer piece of original bytes it finds there. The released package has 424 difference files (34 of them KDF2), about 235 MB in all.

### One package for three regions

A file of another region has another path, and a path that is not on the console is skipped without a word. The same path with other contents (another system version) gets a separate **variant**, recognised by the SHA-1 of the original. So one package serves Japanese, American and European consoles.

One variant is special. Some consoles still have the Korean `CafeStd.ttf` of a community patch from 2022. For that font the package has a variant whose result is the same file (its difference is a single COPY): the installer leaves the font as it is and installs everything else. Restoring leaves it too.

## 6. On the console: the installer

The installer **Korean Patch** (`kopatch.wuhb`) is an Aroma app. It mounts the internal storage through MochaPayload (libmocha), reads the region and system version, and looks at every file of the package:

| State | Meaning | What happens |
|---|---|---|
| original | the SHA-1 of a known original | installed |
| patched | unpacked, it is the known result | skipped |
| old patch | the result of an earlier version of the patch | updated, with the backup as the original |
| unknown | none of these | not touched |
| absent | not on this console | skipped |

### Everything or nothing

Before the first file is written, everything is checked by reading only: the state of each file, the difference files and their SHA-1, the backup places, leftovers of an interrupted run, and the free space on the SD Card and in the internal storage. If one file is not ready, **nothing** is installed and the screen says why. The system font is always the first file, so the console never has Korean messages without Korean letters.

Writing starts only after **A** has been held for three seconds. Meanwhile the HOME button and the automatic power-off are blocked. (No app can block the POWER button.)

### One file

1. The original is unpacked, the difference applied, and the result checked with its SHA-1, all in memory.
2. The result is packed again, unpacked once more and checked again.
3. The original is copied to `SD:/wiiu/kopatch/backup/<same path>`, read back and checked. A backup that is already there is used only if it is this original. Someone else's backup is never overwritten.
4. The new file is written next to the old one as `<file>.kptmp`, read back and checked. It gets the owner, group and permissions of the original.
5. The old file is renamed to `<file>.kpold`, the new one to the real name, and `<file>.kpold` is deleted.

So at every moment either the original or the finished result is on the console. If the power goes off in the middle, the installer finds the `.kptmp` and `.kpold` files at its next start and repairs the state:

| Found | Meaning | Repair |
|---|---|---|
| file + `.kptmp` | the new file was not finished | delete `.kptmp` |
| `.kpold` only | stopped between the two renames | `.kpold` back to the real name |
| file + `.kpold` | the new file is in place | delete `.kpold` (if the file is broken and `.kpold` is a known file: put `.kpold` back) |
| `.kptmp` only | the file is missing, only the new copy is left | use `.kptmp` if it is the result, else copy the backup |

Every step is written to `SD:/wiiu/kopatch/log.txt`.

### Restoring

**X: Restore from backup** writes the backups back in the same safe way, but only over files that this package knows as its result. A file that has changed since (by a system update, for example) is not overwritten with an old backup. The backups are not deleted.

If the SD font plugin `kopatch-font.wps` is installed, the restore also offers to turn it off: after a restore without failures it renames the file to `kopatch-font.wps.off`. Aroma loads only `.wps` files, and only when the console starts. A later install offers to turn it back on. These two names are the only files on the SD Card that the installer renames.

### Why the power has to be cut

The console loads its system fonts into memory when it starts, and apps take them from there. A new `CafeStd.ttf` is therefore used only after a restart. On the tested console it appeared only after the power cord had been unplugged, which is why the guide asks for it. The installer compares the SHA-1 of the font in memory with the file and shows whether the new font is in use.

## 7. Without changing the console: kopatch-font

The Aroma plugin `kopatch-font.wps` works in memory only:

- **Font.** Apps get the standard font with `OSGetSharedData`. The plugin answers with a copy of `SD:/wiiu/kopatch/CafeStd.ttf` instead, if that file is a complete font of 100 KB to 16 MB and not the very font the console already has.
- **Chinese characters.** A font with Chinese characters (`CafeStd-cn.ttf`) is given only to system software (title IDs `00050010…` and `00050030…`), never to games: with it, a game lost the spaces between English words. By default it is used only when Chinese input is switched on in our separate Multilingual Keyboard.
- **Names.** When the Wii U Menu, the Daily Log or another app reads `meta.xml` or the menu's icon database, the names in `SD:/wiiu/kopatch/names.txt` replace the names of the system apps.

Without the plugin everything is as before. The font file is not in the download: everyone makes it with `tools/font_merge.py` from their own console's fonts.

## 8. GamePad in Korean

The GamePad draws some screens itself, without the console: the TV Remote, Quick Start and some guides, such as the one about receiving notifications. Their pictures are stored in the GamePad, one set for its language. The console has a copy of the set of each language, `lang_NN.bin` (titles `0005001010044000`, `…4100`, `…4200`), and sends it to the GamePad when the language changes.

GamePad in Korean goes the same way:

1. It reads the console's `lang_NN.bin` for the GamePad's language and applies the patch `ko_NN.kpd` from the SD Card. The patch is an XOR difference (format KOGP 1). Without the console's file it is no picture at all.
2. The original and the result must have the SHA-256 that the app knows (13 languages, language data version 0x1702). The file is also checked inside: its header, a CRC32 for each block, its table and its pictures. **When in doubt, it stops without writing.**
3. The GamePad must report the same version, a battery level of at least 4 and the charger in. The user confirms by taking the charger out and putting it back, and then by pressing three buttons shown on the TV, because the GamePad screen goes dark while it receives.
4. The console's own function for a language change sends the file (about three minutes). On a failure, a disconnection or a timeout, the app stops and does not try again by itself.
5. Just before the new data is switched on, the GamePad is read again. After the switch the app checks that the GamePad now uses its other storage bank.

One detail: if the first four bytes of the file (language, version and a last byte) are the same as the GamePad's, the system sends nothing. So the app changes only that last byte, to the number of the job. The console does not read it as language or version.

**Back to the original** sends the console's original `lang_NN.bin` in the same way. The GamePad's firmware is never touched. But if the power or the connection is lost while the language data is being written, the GamePad's screens may stay broken, and there may be no official way to repair them. The app was tested with one GamePad only.

## 9. What is not changed

The console's language and region, users, Mii and save data, games, vWii, the Korean font `CafeKr.ttf` and the GamePad's firmware. What is changed and how to undo it is listed in the [README](../../README.md#what-it-changes).

## Where to find it in the source code

| Subject | File |
|---|---|
| texts into MSBT, SARC, packs | `tools/msbt.py`, `tools/container.py`, `tools/build_pack.py`, `tools/apps.py` |
| text that does not fit, other checks | `tools/fitcheck.py`, `tools/trcheck.py`, `tools/lint.py` |
| font | `tools/font_merge.py` |
| pictures | `tools/build_images.py`, `tools/texture.py`, `tools/masters.py` |
| manuals | `tools/manual.py` |
| package builder | `tools/kpkg.py`, `tools/kpkg_diff.py`, `tools/kpkg_wrap.py` |
| apply, check, backup, restore, repair | `engine/src/install.c`, `engine/src/diff.c`, `engine/src/wrap.c` |
| installer screens and console calls | `homebrew/src/ui.c`, `homebrew/src/platform_wiiu.c` |
| GamePad in Korean | `homebrew/gamepad-write/core/langcore.c`, `homebrew/gamepad-write/source/pad.c` |
| SD font plugin | `sdfont/src/main.cpp` |
