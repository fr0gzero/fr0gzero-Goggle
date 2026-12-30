#!/bin/sh
set -eu
cd "$(dirname "$0")"
cc="${CC:-$HOME/FrogZero/dive-lab/live/toolchain/bin/arm-linux-gcc}"
qemu="${QEMU:-../model/usr/bin/qemu-arm}"
src="${SRC:-../current/src/ar}"
C="-O3 -Werror -Wall -Wno-psabi -mcpu=cortex-a7 -mfpu=neon-vfpv4 -mfloat-abi=hard -ffast-math -fno-math-errno"
"$cc" $C -I"$src" -c ref116.c -o ref-arm.o -Dar_tags_search=ref_search -Dar_tag_code=ref_code -Dar_tag_guided=ref_guided
"$cc" $C -I"$src" -c "$src/ar_tags.c" -o tags-arm.o
"$cc" $C -I"$src" tag_test.c tags-arm.o ref-arm.o -static -lm -o test_arm
"$qemu" -cpu cortex-a7 ./test_arm
"$cc" $C -I"$src" kinematic.c "$src/ar_steady.c" -static -lm -o sim_arm
"$qemu" -cpu cortex-a7 ./sim_arm
