#!/bin/bash
# aim.sh <room.txt> <art.bin> <folder with DOOM1.WAD or DOOM2.WAD> [quad]. The room file is private: it stays on his PC
set -euo pipefail
R="$(cd "$(dirname "$0")/../.." && pwd)"; o="$(mktemp -d /tmp/aim.XXXXXX)"
gcc -O1 -g -w -ffunction-sections -fdata-sections -Wl,--gc-sections -fsanitize=address,undefined -D_GNU_SOURCE -DHDZGOGGLE2 -DLV_CONF_INCLUDE_SIMPLE -I"$R" -I"$R/src" -I"$R/src/core" -I"$R/src/driver" -I"$R/lib" -I"$R/lib/lvgl" -I"$R/lib/lvgl/lvgl" -I"$R/lib/minIni/src" -I"$R/lib/log/include" -I"$R/lib/softwinner/include" \
  "$R/tools/game-tests/aim.c" "$R"/src/ar/{ar_tally,ar_share,ar_gore,ar_fx,ar_wad,fr0g_ar_draw,ar_steady,fr0g_ar_pose,ar_card}.c -lm -pthread -o "$o/aim"
ASAN_OPTIONS=detect_leaks=0 "$o/aim" "$1" "$2" "$3" "${4:-4-1}"
