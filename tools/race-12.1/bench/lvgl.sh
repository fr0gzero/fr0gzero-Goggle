#!/bin/bash
set -eu
cd "$(dirname "$0")"
out="$PWD"
tmp="$(mktemp -d /tmp/fr0g-lv.XXXXXX)"
echo "$tmp" >lv-temp.txt
tar cf - -C ../current lib/lvgl src/fonts conf | tar xf - -C "$tmp"
cd "$tmp"
find lib/lvgl/lvgl/src -type f -name '*.c' -print0 | xargs -0 -n 12 -P 5 gcc -O2 -w -DHDZGOGGLE2 -DLV_CONF_INCLUDE_SIMPLE -Ilib/lvgl -Ilib/lvgl/lvgl -c
gcc -O2 -w -DHDZGOGGLE2 -Ilib -Ilib/lvgl -Ilib/lvgl/lvgl -DLV_CONF_INCLUDE_SIMPLE -c src/fonts/fr0g_tbi_{20,30,46}.c
ar rcs "$out/liblv.a" ./*.o

