#!/bin/bash
set -eu
out=$(mktemp -d)
cc -O3 -Isrc tests/sky.c src/ar/{ar_fx,ar_gore,ar_share,fr0g_ar_draw,fr0g_ar_pose}.c src/core/{fr0g_ar_cowl,fr0g_trigger}.c -lm -pthread -o "$out/sky"
BENCH=1 "$out/sky" "$1"
