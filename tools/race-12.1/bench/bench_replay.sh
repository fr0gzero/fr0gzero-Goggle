#!/bin/bash
# Supply local files only. The script writes positions and times in the bench folder.
set -euo pipefail
case "$#" in 3) ;; *) echo "Pass paths to room.txt, hdz_0527.ts and hdz_0528.ts in that order.";exit 1;;esac
room="$(realpath "$1")"
a="$(realpath "$2")"
b="$(realpath "$3")"
cd "$(dirname "$0")"
bash capture.sh
for n in 0527 0528; do
    clip="$a"; if test "$n" = 0528;then clip="$b";fi
    ffmpeg -v error -i "$clip" -vf 'crop=960:720,extractplanes=y' -fps_mode passthrough -an -pix_fmt gray -f rawvideo - | ./capture "$room" MK4-1 > "$n.dat"
done
bash test.sh
