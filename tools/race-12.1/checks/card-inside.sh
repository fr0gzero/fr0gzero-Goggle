#!/bin/bash
set -euo pipefail
test "$(stat -f -c %T /mnt/extsd)" = tmpfs && test -f /installer && test -f /pair/record.new
mkdir -p /mnt/app /mnt/extsd/AR/lab-12
cd /mnt/extsd/AR
cp /pair/HDZGOGGLE.new lab-12/app
cp /pair/record.new lab-12/rec
m() { md5sum "$1"|cut -c1-32; }
app=$(m lab-12/app); rec=$(m lab-12/rec)
for f in ../HDZGOGGLE record swap.sh ../develop.sh libawmd.so art.bin sounds.bin faces.bin walls.txt; do echo OLD >"$f"; done
echo 'lens CALIBRATED' >room.txt
mkdir /mnt/extsd/fr0g
echo race_gate=1 >/mnt/extsd/fr0g/theme.ini
echo 'track 1' >tracks.txt
echo 'confirm 88 1.00' >start_gate.txt
printf '0\0' >/tmp/record.dat
echo "$(cut -d. -f1 /proc/uptime) s | main 99, signal 0 0, recording 0, card 1 | radio 5 ms ago, trigger -1.00, HD arm state unknown | HD feed no video, packets 0" >alive.txt
call() { sh /installer 12 12.1 "$app" "$1" "$2"; }
expect_fail() { if call "$1" install; then exit 1; fi; grep -qx OLD ../HDZGOGGLE; grep -qx OLD record; }
echo HDZGOGGLE1 >/mnt/app/platform
expect_fail "$rec"
echo HDZGOGGLE2 >/mnt/app/platform
call "$rec" check
expect_fail 00000000000000000000000000000000
touch /tmp/now_recording
expect_fail "$rec"
mv /tmp/now_recording /tmp/old
mkdir .update-lock
expect_fail "$rec"
rmdir .update-lock
# Inject a single second-rename failure after the new main app went in.
printf '#!/bin/sh\nif [ "$1" = "lab-12/rec" ]; then exit 1; fi\nexec /usr/bin/mv "$@"\n' >/tmp/mv
chmod +x /tmp/mv
PATH=/tmp:$PATH expect_fail "$rec"
test -s before-lab-12/HDZGOGGLE
mv before-lab-12 failed-attempt
cp /pair/HDZGOGGLE.new lab-12/app
call "$rec" install
cmp ../HDZGOGGLE /pair/HDZGOGGLE.new
cmp record /pair/record.new
cmp room.txt before-lab-12/room.txt
cmp tracks.txt before-lab-12/tracks.txt
cmp start_gate.txt before-lab-12/start_gate.txt
cmp walls.txt before-lab-12/walls.txt
cmp /mnt/extsd/fr0g/theme.ini before-lab-12/theme.ini
grep -qx OLD before-lab-12/HDZGOGGLE
grep -qx OLD before-lab-12/record
test -s before-lab-12/alive.txt && test ! -e .update-lock
echo 'PASS isolated SD update, preflight, wrong model, recording, lock, bad digest, injected partial write, restore, pair and calibration verification'

