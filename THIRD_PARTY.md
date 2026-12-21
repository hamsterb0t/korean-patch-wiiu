# Third-party software

## Libraries in the programs of the download

| Name | Used for | License |
|---|---|---|
| [wut](https://github.com/devkitPro/wut) | access to the Wii U system (all programs) | zlib |
| [libmocha](https://github.com/wiiu-env/libmocha) | access to the system storage through MochaPayload (installer, Korean Patch Backup, GamePad Check) | LGPL-3.0 |
| [WiiUPluginSystem](https://github.com/wiiu-env/WiiUPluginSystem) (libwups) | the Aroma plugin `kopatch-font` | LGPL-3.0 |
| [zlib](https://zlib.net/) (devkitPro `ppc-zlib`) | compressed system files (installer) | zlib |
| newlib and the GCC runtime (from [devkitPPC](https://devkitpro.org/)) | C and C++ library | several permissive licenses; GPL with the GCC Runtime Library Exception |

Their source code is not part of this repository. They are linked into the finished programs.

libmocha and libwups are under the GNU Lesser General Public License 3.0. They are linked statically. The complete source code of the programs and the build scripts are in this repository (`homebrew/`, `engine/`, `sdfont/`), so you can build the programs again with a changed version of these libraries.

wut and zlib:

> This software is provided 'as-is', without any express or implied warranty. In no event will the authors be held liable for any damages arising from the use of this software.
>
> Permission is granted to anyone to use this software for any purpose, including commercial applications, and to alter it and redistribute it freely, subject to the following restrictions:
>
> 1. The origin of this software must not be misrepresented; you must not claim that you wrote the original software. If you use this software in a product, an acknowledgment in the product documentation would be appreciated but is not required.
> 2. Altered source versions must be plainly marked as such, and must not be misrepresented as being the original software.
> 3. This notice may not be removed or altered from any source distribution.

## Python packages used by the tools

The tools in `tools/` use [oead](https://github.com/zeldamods/oead) (GPL-2.0), [fontTools](https://github.com/fonttools/fonttools) (MIT), [Pillow](https://github.com/python-pillow/Pillow) (MIT-CMU) and [PyCryptodome](https://github.com/Legrandin/pycryptodome) (BSD-2-Clause and public domain). They are installed with `pip` and are not part of this repository or the download.

## Programs used next to this one

They are not part of this repository or the download.

- [Aroma](https://github.com/wiiu-env/Aroma) runs the apps and the plugin. Its MochaPayload gives the installer access to the system storage.
- [UDPIH](https://github.com/GaryOderNichts/udpih) and [recovery_menu](https://github.com/GaryOderNichts/recovery_menu) are suggested as a way to repair the console.

## Font in one picture

The handwriting in one Korean picture was drawn with Nanum Pen Script (NAVER, SIL Open Font License 1.1). Only the picture difference is in this repository, not the font.
