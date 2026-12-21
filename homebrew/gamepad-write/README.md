# GamePad in Korean (language picture data writer)

> [!CAUTION]
> This code writes the GamePad's **language picture data** (not its firmware). If the power or the connection is lost while it writes, the GamePad's screen may stay broken, and there may be no official way to repair it. It was tested on a real console with only one GamePad. Use it at your own risk.

It is built into the installer (`homebrew/build.sh`, `-DKOPATCH_COMBINED -DLIVE`) and opened there with **+**. Its screens are in Korean.

## What it writes

- **한국어로 바꾸기** (Change to Korean): the console's own `lang_NN.bin` for the GamePad's language, with the patch `SD:/wiiu/kopatch/gamepad/ko_NN.kpd` applied (format KOGP 1: XOR against the console's file, see `core/kodiff.h`). Without the console's file the patch is no picture at all.
- **원본으로 되돌리기** (Back to the original): the console's own `lang_NN.bin`, unchanged.

Both the console's file and the result must have the SHA-256 listed in `source/langs.h` (13 languages, language data version 0x1702). The file to send is written to `storage_mlc01/usr/tmp/kopatch_lang.bin`, read back and checked, and deleted afterwards. Everything is written to `SD:/wiiu/kopatch/gamepad/log.txt`.

**The last byte of the number**: if the first four bytes of the file (language, version in two bytes, last byte) are the same as the GamePad's, the system sends nothing and ends with `0xFFEE0070`. So only the last byte is changed to the job's number. The console does not read this byte as language or version; the GamePad keeps it and reports it back. All other bytes are checked with SHA-256.

Rule: **when in doubt, stop without writing.**

## Order (`core/langcore.c`, `lc_run`)

1. Read the GamePad and check the conditions: same version, battery level 4 or more with the charger in, confirmation by the user (charger out and in again, three buttons shown on the TV).
2. Read the stored file again and check it against the allow list and the file checks. A practice build (without `LIVE`) stops here.
3. Switch to the update state and start the transfer.
4. Wait for the end of the transfer within a time limit. On failure, disconnection or timeout: stop. No automatic retry.
5. Read again just before activating: the language and the bank must be unchanged.
6. Activate once.
7. Read again and report. After activating, a failure is reported as "not certain".

The console calls follow the language change of `nn_ccr.rpl` (`source/pad.c`).

## Files

| Path | Content |
|---|---|
| `core/langcore.h`, `core/langcore.c` | file checks (header, CRC32 per block, table, pictures), check against the original, allow list (SHA-256), the write order `lc_run`. No dynamic allocation |
| `core/kodiff.h`, `core/kodiff.c` | applying `ko_NN.kpd` |
| `source/pad.c` | the console calls |
| `source/glue.c` | the files that may be written, connecting the core to the console calls, checking that the bank changed after writing |
| `source/main.c` | screens: charger check, TV check |
| `source/langs.h` | SHA-256 of each console file and of its Korean result |
| `tests/` | PC tests with a fake GamePad and generated files (`make -C homebrew/gamepad-write/tests check`: tests, AddressSanitizer, short fuzzing). No Nintendo files are used |

`build.sh` builds the writer as an app of its own (`LIVE=1` for the real one, otherwise a practice build that writes nothing). The release uses the installer instead.
