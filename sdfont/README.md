# kopatch-font (Aroma plugin)

Korean system font and app names from the SD Card. It writes nothing to the console: without the plugin, the installed font and names are back (the Wii U Menu may keep a new name in its icon cache until that app is updated).

- **Font**: apps get the standard system font with `OSGetSharedData(FONT_STANDARD)`. When `SD:/wiiu/kopatch/CafeStd.ttf` exists, is a complete font (100 KB to 16 MB) and is not the very font the console already has, they get a copy of that file instead.
- **Chinese characters** (setting): *with the Chinese keyboard* (default), *off* or *on*. With the default, `SD:/wiiu/kopatch/CafeStd-cn.ttf` is used when `SD:/wiiu/ukbd_settings.txt` (the settings of a separate multilingual keyboard plugin) has `enabled=1` and at least one Chinese input (`zh_…=1`). This font goes to system software only (title IDs `00050010…` and `00050030…`), never to games: a game (Wii Sports Club) lost the spaces between English words with it. It is decided once per power-on.
- **Names**: `SD:/wiiu/kopatch/names.txt` (`<title ID> = <name>`, see [names.txt](names.txt)) replaces the names of the listed system apps when the Wii U Menu, the Daily Log or another app reads them (`meta.xml` and the menu's icon database). Names it met but does not know are written to `names_found.txt`. This also happens after the patch is restored: to see the original names, turn the plugin off or delete `names.txt`.
- **Log**: `SD:/wiiu/kopatch/font_log.txt` says which font was given, which font the console itself keeps in memory, and how many names were replaced.

Make the font files with `tools/font_merge.py` from your own console's `CafeStd.ttf`, `CafeKr.ttf` (and `CafeCn.ttf`), see the [README](../README.md#without-changing-the-console-sd-font-plugin).

## Build

```sh
make -C sdfont        # sdfont/kopatch-font.wps (devkitPro wut + WUPS)
```

`tests/test_names.cpp` checks the parser of `names.txt` and the icon database on a PC: `g++ -std=gnu++20 -Isrc tests/test_names.cpp -o t && ./t names.txt <BaristaIconDataBase.dat>` (the menu's save file is not in this repository).
