#!/usr/bin/env bash
# CMake 없이 설치기(kopatch.rpx, kopatch.wuhb)를 빌드한다. 옵션은 CMakeLists.txt와 devkitPro의 CafeOS.cmake를 따른다.
#   DEVKITPRO=/opt/devkitpro bash homebrew/build.sh [출력 폴더]
# 필요: devkitPPC, wut, wut-tools, ppc-zlib, libmocha($DEVKITPRO/wut/usr)
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/.." && pwd)
out=${1:-$here/build}
: "${DEVKITPRO:=/opt/devkitpro}"
PPC=${DEVKITPPC:-$DEVKITPRO/devkitPPC}/bin/powerpc-eabi-
WUT=$DEVKITPRO/wut
[ -f "$WUT/usr/lib/libmocha.a" ] || { echo "libmocha가 없습니다: $WUT/usr/lib/libmocha.a" >&2; exit 1; }
[ -f "$DEVKITPRO/portlibs/ppc/lib/libz.a" ] || { echo "ppc-zlib이 없습니다" >&2; exit 1; }
mkdir -p "$out/obj"
mach=(-mcpu=750 -meabi -mhard-float -DESPRESSO -D__WIIU__ -D__WUT__)
inc=(-I"$here/src" -I"$root/engine/include" -I"$root/engine/net" -I"$WUT/usr/include" -isystem "$WUT/include" -isystem "$DEVKITPRO/portlibs/ppc/include")
objs=()
for f in "$here"/src/*.c "$root"/engine/src/*.c "$root"/engine/net/*.c; do
    b=$(basename "$f" .c)
    case $b in cli*|main_*) continue ;; esac   # PC용 명령줄 앞단은 자기 main()이 있다
    case $f in "$root"/engine/*) o=$out/obj/engine_$b.o ;; *) o=$out/obj/app_$b.o ;; esac
    "${PPC}gcc" "${mach[@]}" "${inc[@]}" -DKOPATCH_GAMEPAD -std=gnu11 -O2 -Wall -Wextra -ffunction-sections -fdata-sections -c "$f" -o "$o"
    objs+=("$o")
done
for f in "$here"/src/*.cpp; do
    o=$out/obj/app_$(basename "$f" .cpp).o
    "${PPC}g++" "${mach[@]}" "${inc[@]}" -std=gnu++17 -O2 -Wall -Wextra -fno-exceptions -fno-rtti -ffunction-sections -fdata-sections -c "$f" -o "$o"
    objs+=("$o")
done
# 게임패드 한국어(gamepad-write)도 같은 앱에 넣는다: 처음 화면에서 + 버튼. 실제로 쓰는 판(LIVE)이다.
gp=$here/gamepad-write
for f in "$gp"/source/*.c "$gp"/core/*.c; do
    o=$out/obj/gp_$(basename "$f" .c).o
    "${PPC}gcc" "${mach[@]}" "${inc[@]}" -DLIVE -DKOPATCH_COMBINED -std=gnu11 -O2 -Wall -Wextra -Werror -ffunction-sections -fdata-sections -c "$f" -o "$o"
    objs+=("$o")
done
# libmocha가 C++라 g++로 링크한다
"${PPC}g++" "${mach[@]}" -specs="$WUT/share/wut.specs" -Wl,--gc-sections -Wl,-Map,"$out/kopatch.map" -o "$out/kopatch.elf" "${objs[@]}" \
    -L"$WUT/usr/lib" -L"$DEVKITPRO/portlibs/ppc/lib" -L"$WUT/lib" -lmocha -lz -lwut
cp "$out/kopatch.elf" "$out/kopatch.strip.elf"
"${PPC}strip" -g "$out/kopatch.strip.elf"
"$DEVKITPRO/tools/bin/elf2rpl" "$out/kopatch.strip.elf" "$out/kopatch.rpx"
rm -f "$out/kopatch.strip.elf"
# Windows용 wuhbtool은 경로의 한글을 읽지 못하므로 영문 임시 폴더에서 상대 경로로 포장한다
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cp "$out/kopatch.rpx" "$tmp/"
cp "$here/icons/installer.png" "$tmp/icon.png"
# wuhbtool이 한글 인자를 CP949로 적으므로, UTF-8 이름과 바이트 수가 같은 자리표시를 넣고 바꿔 친다
name="Korean Patch"
hold=$(printf "%*s" "$(printf %s "$name" | wc -c)" "" | tr " " "@")
(cd "$tmp" && "$DEVKITPRO/tools/bin/wuhbtool" kopatch.rpx kopatch.wuhb \
    --name="$hold" --short-name=kopatch --author=hamsterb0t --icon=icon.png)
size=$(wc -c < "$tmp/kopatch.wuhb")
LC_ALL=C sed -b -i "s/$hold/$name/" "$tmp/kopatch.wuhb"
LC_ALL=C grep -aq "^longname=$name\$" "$tmp/kopatch.wuhb" || { echo "앱 이름을 넣지 못했습니다" >&2; exit 1; }
[ "$(wc -c < "$tmp/kopatch.wuhb")" = "$size" ] || { echo "이름을 바꾸다 파일 크기가 달라졌습니다" >&2; exit 1; }
cp "$tmp/kopatch.wuhb" "$out/"
ls -l "$out/kopatch.rpx" "$out/kopatch.wuhb"
