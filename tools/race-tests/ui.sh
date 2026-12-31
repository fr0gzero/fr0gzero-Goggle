#!/bin/bash
# The race screens (ui.c), at 720p and 1080p, with the address sanitizer. Needs gcc. Everything it makes goes into the folder given, or a new one in /tmp
set -euo pipefail
R="$(cd "$(dirname "$0")/../.." && pwd)"; out="${1:-$(mktemp -d /tmp/race-ui.XXXXXX)}"; mkdir -p "$out"; cd "$out"
I=(-D_GNU_SOURCE -DHDZGOGGLE2 -DLV_CONF_INCLUDE_SIMPLE -I"$R" -I"$R/src" -I"$R/src/core" -I"$R/src/driver" -I"$R/lib" -I"$R/lib/lvgl" -I"$R/lib/lvgl/lvgl" -I"$R/lib/minIni/src" -I"$R/lib/log/include" -I"$R/lib/softwinner/include")
if [ ! -f liblv.a ]; then
  mkdir -p o && cd o
  find "$R/lib/lvgl/lvgl/src" -name '*.c' -print0 | xargs -0 -n 12 -P 8 gcc -O2 -w "${I[@]}" -c
  gcc -O2 -w "${I[@]}" -c "$R"/src/fonts/fr0g_tb*.c
  ar rcs ../liblv.a ./*.o && cd ..
fi
gcc -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -Wall -Wno-unused-function -Wno-misleading-indentation -Wno-format-truncation "${I[@]}" -DRACE_FILE="\"$out/tracks.txt\"" "$R/tools/race-tests/ui.c" "$R"/src/ar/{ar_race,ar_steady,fr0g_ar_pose}.c -ffunction-sections -Wl,--gc-sections liblv.a -Wl,--wrap=ar_now_us -lm -pthread -o ui
for w in 1280 1920; do ASAN_OPTIONS=detect_leaks=0 ./ui $w; done
echo "in $out"
