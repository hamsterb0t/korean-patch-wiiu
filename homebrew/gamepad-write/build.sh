#!/usr/bin/env bash
# GamePad 한국어 앱을 빌드한다. 기본은 연습용(게임패드에 아무것도 보내지 않음), LIVE=1이면 실제로 쓰는 판.
#   DEVKITPRO=/opt/devkitpro [LIVE=1] bash homebrew/gamepad-write/build.sh [출력 폴더]
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
home=$(cd "$here/.." && pwd)
root=$(cd "$home/.." && pwd)
out=${1:-$here/build}
: "${DEVKITPRO:=/opt/devkitpro}"
PPC=${DEVKITPPC:-$DEVKITPRO/devkitPPC}/bin/powerpc-eabi-
WUT=$DEVKITPRO/wut
if [ -n "${STAGE:-}" ]; then echo "단계별 판은 끝났습니다(STAGE 없음)." >&2; exit 1; fi
if [ "${LIVE:-0}" = 1 ]; then app=kopatch-gamepad-korean; def=(-DLIVE); name="게임패드 한국어"; else app=kopatch-gamepad-rehearsal; def=(); name="게임패드 한국어 연습"; fi
obj=$out/obj-$app
mkdir -p "$obj"
mach=(-mcpu=750 -meabi -mhard-float -DESPRESSO -D__WIIU__ -D__WUT__)
inc=(-I"$home/src" -I"$root/engine/include" -I"$WUT/usr/include" -isystem "$WUT/include" -isystem "$DEVKITPRO/portlibs/ppc/include")
objs=()
for f in "$here"/source/*.c "$here"/core/*.c "$home"/src/platform_wiiu.c "$home"/src/text.c "$home"/src/gfx.cpp "$root"/engine/src/sha1.c; do
    o=$obj/$(basename "$f").o
    case $f in
        *.cpp) "${PPC}g++" "${mach[@]}" "${inc[@]}" -std=gnu++17 -O2 -Wall -Wextra -fno-exceptions -fno-rtti -ffunction-sections -fdata-sections -c "$f" -o "$o" ;;
        *) "${PPC}gcc" "${mach[@]}" "${inc[@]}" "${def[@]}" -std=gnu11 -O2 -Wall -Wextra -Werror -ffunction-sections -fdata-sections -c "$f" -o "$o" ;;
    esac
    objs+=("$o")
done
"${PPC}g++" "${mach[@]}" -specs="$WUT/share/wut.specs" -Wl,--gc-sections -Wl,-Map,"$out/$app.map" -o "$out/$app.elf" "${objs[@]}" \
    -L"$WUT/usr/lib" -L"$DEVKITPRO/portlibs/ppc/lib" -L"$WUT/lib" -lmocha -lz -lwut
cp "$out/$app.elf" "$obj/s.elf"
"${PPC}strip" -g "$obj/s.elf"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
"$DEVKITPRO/tools/bin/elf2rpl" "$obj/s.elf" "$out/$app.rpx"
cp "$out/$app.rpx" "$tmp/a.rpx"
cp "$home/gamepad/icon.png" "$tmp/icon.png"
# wuhbtool이 한글 인자를 CP949로 적으므로, 바이트 수가 같은 자리표시를 넣고 바꿔 친다
hold=$(printf "%*s" "$(printf %s "$name" | wc -c)" "" | tr " " "@")
(cd "$tmp" && "$DEVKITPRO/tools/bin/wuhbtool" a.rpx a.wuhb --name="$hold" --short-name="$app" --author=hamsterb0t --icon=icon.png)
LC_ALL=C sed -b -i "s/$hold/$name/" "$tmp/a.wuhb"
LC_ALL=C grep -aq "^longname=$name\$" "$tmp/a.wuhb" || { echo "앱 이름을 넣지 못했습니다" >&2; exit 1; }
cp "$tmp/a.wuhb" "$out/$app.wuhb"
ls -l "$out/$app.wuhb"
