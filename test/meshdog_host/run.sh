#!/usr/bin/env bash
# Builds and runs MeshDog's PC tests: the screens' logic and drawing, without the firmware.
# Needs g++ and git. Fetches LovyanGFX (the version the pager build uses) into .cache on first run.
# Usage: test/meshdog_host/run.sh [test_name ...]   (default: all)
# Screenshots land in test/meshdog_host/out as .ppm files.
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../.." && pwd)
CACHE="$HERE/.cache"
OUT="$HERE/out"
LGFX_VERSION=$(grep -oE 'lovyan03/LovyanGFX@[0-9.]+' "$ROOT/variants/esp32s3/tlora-pager/platformio.ini" | head -1 | cut -d@ -f2)
L="$CACHE/LovyanGFX-$LGFX_VERSION/src"
mkdir -p "$CACHE" "$OUT"
if [ ! -d "$L" ]; then
	git clone -q --depth 1 --branch "$LGFX_VERSION" https://github.com/lovyan03/LovyanGFX "$CACHE/LovyanGFX-$LGFX_VERSION"
fi
R="$ROOT/src/graphics/pagerui"
G="$ROOT/src/mesh/generated"
FLAGS=(-std=gnu++17 -g -O1 -fsanitize=address,undefined -DPAGER_UI -DLGFX_LINUX_FB -isystem "$L" -I"$R" -I"$HERE/stub" -I"$G")
LIB="$CACHE/lgfx-$LGFX_VERSION"
if [ ! -f "$LIB/.done" ]; then
	mkdir -p "$LIB"
	for f in "$L"/lgfx/v1/*.cpp "$L"/lgfx/utility/*.c "$L"/lgfx/Fonts/IPA/*.c "$L"/lgfx/Fonts/efont/*.c; do
		o="$LIB/$(basename "$f").o"
		case "$f" in
		*.c) gcc -O1 -g -fsanitize=address,undefined -DLGFX_LINUX_FB -isystem "$L" -c "$f" -o "$o" ;;
		*) g++ "${FLAGS[@]}" -w -c "$f" -o "$o" ;;
		esac
	done
	touch "$LIB/.done"
fi
SRC=("$R"/PagerSettings.cpp "$R"/PagerNodes.cpp "$R"/PagerChat.cpp "$R"/PagerMap.cpp "$R"/PagerUiCore.cpp "$R"/Hotdog.cpp
	"$R"/Mamba.cpp "$R"/Wubb.cpp "$R"/PagerTheme.cpp "$R"/PagerHunt.cpp "$R"/PagerGps.cpp "$R"/PagerNfcParse.cpp)
TESTS=("$@")
[ ${#TESTS[@]} -eq 0 ] && TESTS=(core theme map chat nodes settings hunt gps nfc ota)
cd "$OUT"
cp "$HERE/tile.png" .
fail=0
for t in "${TESTS[@]}"; do
	if g++ "${FLAGS[@]}" -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers "$HERE/test_$t.cpp" "${SRC[@]}" \
		"$LIB"/*.o -o "t_$t" -lpthread 2> "build_$t.log" && ./"t_$t" > "run_$t.log" 2>&1; then
		echo "PASS $t: $(tail -n 1 "run_$t.log")"
	else
		echo "FAIL $t (see $OUT/build_$t.log and run_$t.log)"
		fail=1
	fi
	grep -E 'warning' "build_$t.log" | grep -v test_ | head -n 5 || true
done
exit $fail
