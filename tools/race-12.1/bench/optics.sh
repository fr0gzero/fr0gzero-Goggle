#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
a=../current/src/ar
gcc -O3 -I../current/src decode.c "$a/ar_tags.c" -lm -o decode
for i in 25.4 19.05 12.7 8.46; do pdftoppm -r "$i" -singlefile -gray ../Start-confirmation-88-A4.pdf "marker-test$i"; ./decode <"marker-test$i.pgm"; done | tee decode.log
gcc -O3 -ffast-math -D_GNU_SOURCE -DHDZGOGGLE2 -I../current/src optics.c "$a"/{ar_live,ar_tags,fr0g_ar_pose,ar_share,ar_sheet,ar_race}.c -lm -pthread -o optics
./optics | tee optics.log

