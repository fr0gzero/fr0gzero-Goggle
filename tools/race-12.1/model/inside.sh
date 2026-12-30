#!/usr/bin/env bash
set -eu
mkdir -p /tmp/bench /mnt/app /mnt/extsd/AR /mnt/extsd/fr0g
case "$FAULT" in
  noion|reject) touch "/tmp/bench/$FAULT";;
  none) ;;
  *) exit 2;;
esac
unsquashfs -q -n -d /tmp/root /input/rootfs.fex > /tmp/extract.log 2>&1 || test -d /tmp/root/lib
mv /tmp/root/mnt /tmp/root/mnt-empty
python3 /input/prepare_app.py
printf '[game]\nmode=1\nskill=1\n' >/mnt/extsd/fr0g/theme.ini
printf 'HDZGOGGLE2' > /mnt/app/platform
printf '[autoscan]\nstatus=2\nlast_source=0\nsource=1\n[elrs]\nenable=true\n[settings]\nfile_version=1\n' > /mnt/app/setting.ini
truncate -s 16588800 /tmp/bench/fb.raw
printf 'screen 0:\n\tvdpo output mode(9)\n' > /tmp/bench/disp_sys
{
  printf 'lens 236 236 240 180 0 0 0 0\ngun 1\nflat 1\nfireballs 1\nweapon_cycle 0\nwheel 1\nsky 48\nreach 0.5\nstart_guns 2\nboss_kills 10\nrespawn_ms 10000\n'
  cat /input/walls.txt
  printf '\nfit 48 2.00\ncubes 1\nshade 0\nskin 1\nosd_trigger 1\nmusic 0\ndvr_music 0\ndvr_sound 0\n'
} >/mnt/extsd/AR/room.txt
python3 - <<'PY'
from pathlib import Path
import struct
# Synthetic blank textures, so layer allocation can run without loading any game packs.
def block(n):return struct.pack('<II',n,0)+bytes(n)
Path('/mnt/extsd/AR/art.bin').write_bytes(b'FRA1'+block(704510)+block(257694)+b'FRU4'+bytes(4+2*16*128*128))
PY
S=$1; shift
python3 /input/radio.py "$@" >/tmp/bench/r.txt 2>&1 &
python3 /input/recorder.py "$CLOSE" >/tmp/bench/rec.txt 2>&1 &
/input/faketrack "$S" 48 >/tmp/bench/track.txt 2>&1 &
sleep .4
result=0
timeout -k 1 "$S" /input/usr/bin/qemu-arm -L /tmp/root -E LD_LIBRARY_PATH=/lib/eyesee-mpp:/usr/lib/eyesee-mpp:/usr/lib -E LD_PRELOAD=/input/chips.so /program >run.txt 2>&1 || result=$?
echo "timeout code $result (124 expected)"
cp /tmp/bench/*.log /tmp/bench/*.txt run.txt /result/ || true
mkdir /result/AR
cp /mnt/extsd/AR/*.txt /result/AR/
cp /tmp/fr0g_copy.state /result/copy.state 2>/dev/null || true
cp /mnt/extsd/fr0g/*.ini /result/ 2>/dev/null || true
grep -iE 'fr0gOS|error|failed' run.txt | grep -v 'gpadc\|hdmi\|HDMI\|i2c' | tail -10 || true
tail -5 /mnt/extsd/AR/show.txt || true
test -s /tmp/bench/chips.log
python3 /input/switch_report.py | tee /result/switches.txt
grep -E 'GLASS|ION ALLOC' /tmp/bench/chips.log || true
test "$result" -eq 124
