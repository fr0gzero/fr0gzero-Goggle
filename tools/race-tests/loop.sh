#!/bin/bash
# The tracker reading a picture with our own drawing in it (loop.c). Run ui.sh first, with the same folder: it makes liblv.a
set -euo pipefail
R="$(cd "$(dirname "$0")/../.." && pwd)"; cd "$1"
I=(-D_GNU_SOURCE -DHDZGOGGLE2 -DLV_CONF_INCLUDE_SIMPLE -I"$R" -I"$R/src" -I"$R/src/core" -I"$R/src/driver" -I"$R/src/ar" -I"$R/lib" -I"$R/lib/lvgl" -I"$R/lib/lvgl/lvgl" -I"$R/lib/minIni/src" -I"$R/lib/log/include" -I"$R/lib/softwinner/include")
sed 's/^static void passed(/void passed(/' "$R/src/ar/ar_race.c" > race_open.c   # the test starts races by hand
gcc -O3 -ffast-math -w "${I[@]}" -DRACE_FILE='"/nowhere/tracks.txt"' -include stdint.h "$R/tools/race-tests/loop.c" race_open.c "$R"/src/ar/{ar_steady,fr0g_ar_pose,ar_live,ar_tags,ar_sheet}.c -ffunction-sections -Wl,--gc-sections liblv.a -Wl,--wrap=ar_now_us -lm -pthread -o loop
./loop
