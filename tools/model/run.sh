#!/bin/bash
# run.sh seconds [program] : the real program on the modelled goggles. At power-on the display is in menu mode, as rc.sh leaves it
cd "$(dirname "$0")"; F=${FW:-/home/claude/fw}; rm -f /tmp/bench/chips.log; printf 'screen 0:\n\tvdpo output mode(9)\n' > /tmp/bench/disp_sys
timeout ${1:-20} qemu-arm -L $F/rootfs -E LD_LIBRARY_PATH=$PWD/xl:/usr/lib/eyesee-mpp:/usr/lib -E LD_PRELOAD=$PWD/chips.so ${2:-./HDZ} > run.txt 2>&1; true
