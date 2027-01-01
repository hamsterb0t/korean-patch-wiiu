# Homebrew apps (Aroma)

| Folder | App | What it does |
|---|---|---|
| `src/` + `build.sh` (or `CMakeLists.txt`) | `kopatch.wuhb`, **Korean Patch** | the installer. It applies the package in `SD:/wiiu/kopatch/` (`manifest.txt` + `diffs/`, see [docs/package-format.md](../docs/package-format.md)) to the system storage (MLC), with backup and restore. **+** opens GamePad in Korean (`gamepad-write/`) |
| `gamepad-write/` | (inside the installer) | GamePad in Korean: writes the GamePad's language pictures, see [gamepad-write/README.md](gamepad-write/README.md) |
| `backup/` | `kopatch-backup.wuhb`, **Korean Patch Backup** | copies the console files listed in `SD:/wiiu/kopatch/backup-list.txt` to a new folder `SD:/wiiu/kopatch/console-backup-N`. Reads the console only |
| `gamepad/` | `kopatch-gamepad.wuhb`, **GamePad Check** | saves what the GamePad reports and the console's copies of the GamePad data to `SD:/wiiu/kopatch/gamepad-backup-N`. Reads only |
| `host_stub/` | — | runs the installer's screens on a PC with a fake console and a fake engine (`make -C homebrew/host_stub test`) |
| `icons/` | — | the app icons and the script that drew them |

The work of the installer (differences, hash checks, backup, restore, recovery after a power loss) is done by the engine in [`engine/`](../engine/README.md). The installer itself only does the screens, the input and the console set-up (`src/platform_wiiu.c` holds all console calls).

## Build

devkitPro with `wiiu-dev` and `ppc-zlib`, and [libmocha](https://github.com/wiiu-env/libmocha) installed into `$DEVKITPRO/wut/usr` (`make install` in its source).

```sh
DEVKITPRO=/opt/devkitpro bash homebrew/build.sh out     # out/kopatch.wuhb (with GamePad in Korean)
make -C homebrew/backup                                  # homebrew/backup/kopatch-backup.wuhb
make -C homebrew/gamepad                                 # homebrew/gamepad/kopatch-gamepad.wuhb
```

`build.sh` works without CMake and in folders whose path is not ASCII. `cmake -S homebrew -B build -DCMAKE_TOOLCHAIN_FILE=$DEVKITPRO/cmake/WiiU.cmake` builds the installer without GamePad in Korean.

## The installer

1. It mounts the system storage with libmocha (`/vol/storage_mlc01`). Without Aroma/MochaPayload it shows "Mocha/Aroma not available" and changes nothing.
2. It reads the region and system version of the console, then `manifest.txt`, and checks every file: original, already patched, older version of the patch, unknown (not touched), or not on this console.
3. **A** install or update, **X** restore from the backup, **Y** check again, **B** exit, **+** GamePad in Korean, **−** Korean/English screens (kept in `SD:/wiiu/kopatch/language.txt`).
4. Before it changes anything it checks everything (states, differences, backup places, free space). If one file is not ready, it installs nothing. Writing starts only after **A** is held for three seconds. While it writes, the HOME button and automatic power-off are blocked.
5. Every original is copied to `SD:/wiiu/kopatch/backup/` and read back before the console file is replaced. A new file is written as `<file>.kptmp`, checked, then the old one is renamed to `<file>.kpold` and the new one moved in. The next start of the installer repairs an interrupted replacement. Owner, group and mode of the original are kept.
6. Everything is written to `SD:/wiiu/kopatch/log.txt`. The first screen also shows whether the font that the console has in memory now is the new one (`font_memory.txt`).
7. If the SD font plugin `SD:/wiiu/environments/aroma/plugins/kopatch-font.wps` is there, the restore screen offers **Y: also turn off the SD font plugin** (yes by default). After a restore without failures it renames the plugin to `kopatch-font.wps.off` (Aroma loads only `.wps` files, at boot); after failures it leaves it alone. If only `kopatch-font.wps.off` is there, the install screen offers to turn it back on in the same way. These two names are the only files on the SD Card that the installer renames or deletes.
8. When an install or a restore finished without failed or skipped files, the report screen shows **B: exit  A: back** and says: exit with B, turn the console off with the POWER button, unplug the power cord, wait 10 seconds, plug it back in and turn it on (the "Exiting..." screen says it again). B goes back to the Wii U Menu like B on the menu. Turning the console off and on is not enough: on the tested console the new font appeared only after the AC adapter had been unplugged. After failures A and B both go back to the menu as before.

The power button cannot be blocked by an app. See [docs/INSTALL.md](../docs/INSTALL.md) (in Korean) for the risks and for the repair.

## Originals from Nintendo's server

Used when another patch changed files or when there is no backup (**X** on the confirmation screen). `src/platform_wiiu.c` reads the console's own common key with `Mocha_ReadOTP` and keeps it in memory only, asks `MCP_GetTitleInfo` for the installed title version and calls `engine/src/nus.c`. HTTP is done by `engine/net/kp_http.c` (BSD sockets, no extra library). A downloaded file is used only if its SHA-1 is the original one in the package.

PC test: `python -m unittest tests.test_nus` (a fake server and a made-up title). **Not checked on a real console:** reading the common key, the network connection and its speed, and the real server responses.
