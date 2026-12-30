#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
R="$PWD/../current"
gcc -O1 -g -fsanitize=address,undefined -w -D_GNU_SOURCE -DHDZGOGGLE2 -DLV_CONF_INCLUDE_SIMPLE -I"$R" -I"$R/src" -I"$R/src/core" -I"$R/src/driver" -I"$R/lib" -I"$R/lib/lvgl" -I"$R/lib/lvgl/lvgl" -I"$R/lib/minIni/src" -I"$R/lib/log/include" -I"$R/lib/softwinner/include" ui.c "$R/src/core/fr0g_race_ui.c" "$R/src/ar/ar_race.c" liblv.a -Wl,--wrap=ar_now_us -lm -pthread -o ui
for w in 1280 1920; do
  for opt in 1 0 2; do
  bwrap --unshare-all --die-with-parent --ro-bind /usr /usr --symlink usr/bin /bin --symlink usr/lib /lib --symlink usr/lib64 /lib64 --proc /proc --dev /dev --tmpfs /mnt --tmpfs /tmp --bind "$PWD" /lab --chdir /lab --setenv ASAN_OPTIONS detect_leaks=0 --setenv UBSAN_OPTIONS halt_on_error=1 ./ui "$w" "$opt"
  done
done
