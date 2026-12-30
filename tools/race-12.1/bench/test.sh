#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
src=../current/src/ar/ar_race.c
cc="$HOME/FrogZero/dive-lab/live/toolchain/bin/arm-linux-gcc"
q=../model/usr/bin/qemu-arm
flags=(-O1 -g -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=all -I../current/src)

gcc "${flags[@]}" start_test.c "$src" -lm -o start_test
./start_test | tee starts.txt
gcc "${flags[@]}" race116/sim.c "$src" -lm -o sim
./sim | tee regression.txt
gcc "${flags[@]}" decisions.c "$src" -lm -o decisions
for clip in 0527 0528;do if test -s "$clip.dat";then ./decisions "$clip.dat"|tee "replay$clip.txt";fi;done
"$cc" -O3 -ffast-math -I../current/src -mcpu=cortex-a7 -mfpu=neon-vfpv4 -mfloat-abi=hard -static start_test.c "$src" -lm -o arm_test
"$q" -cpu cortex-a7 ./arm_test >arm-test.txt
tail -3 arm-test.txt
