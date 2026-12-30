#!/bin/bash
set -eu
a=../current/src/ar
gcc -O3 -ffast-math -D_GNU_SOURCE -DHDZGOGGLE2 -I../current/src capture.c "$a"/{ar_live,ar_tags,fr0g_ar_pose,ar_share,ar_sheet}.c -lm -pthread -o capture
