#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
gcc -O2 -I../current/src fakerace.c ../current/src/ar/ar_share.c -lm -o fakerace
sed -e 's/mode=1\\n/mode=2\\n/' -e 's|/input/faketrack |/fakerace |' ../model/inside.sh >inside-race.sh
out="$(mktemp -d "$PWD/full-XXXXXX")"
echo "$out" >full-path.txt
sha256sum ../release/HDZGOGGLE.new
bwrap --die-with-parent --new-session --unshare-all --clearenv \
  --ro-bind /usr /usr --symlink usr/bin /bin --symlink usr/lib /lib --symlink usr/lib64 /lib64 \
  --proc /proc --dev /dev --tmpfs /tmp --tmpfs /mnt --tmpfs /mnt/extsd \
  --ro-bind "$PWD/../model" /input --ro-bind "$PWD/inside-race.sh" /inside --ro-bind "$PWD/fakerace" /fakerace \
  --ro-bind "$PWD/../release/HDZGOGGLE.new" /program --bind "$out" /result \
  --setenv FAULT none --setenv CLOSE 0.3 \
  --setenv PATH /usr/bin:/bin --setenv HOME /tmp --setenv LC_ALL C --chdir /tmp \
  bash /inside 28 4:41 6:arm 23:disarm >"$out/bench.log" 2>&1 || { tail -8 "$out/bench.log"; exit 1; }
cd "$out"
cat track.txt AR/race_log.txt AR/tracks.txt
test "$(grep -c 'start 0' AR/race_log.txt)" = 1
test "$(grep -c 'checkpoint 1 (sheet 83): 3.000' AR/race_log.txt)" = 1
test "$(grep -c 'finish, run 1 (sheet 81): 6.000' AR/race_log.txt)" = 1
test "$(wc -l <AR/race_log.txt)" = 3
echo 'PASS release binary, armed 4-1, 80 without confirmation ignored, paired start > 83 > 81 and saved course'
