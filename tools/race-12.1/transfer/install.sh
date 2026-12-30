#!/bin/sh
# fr0gOS 12 bench. Only replace an existing, known app/record pair on the SD card.
set -u
SD=/mnt/extsd
A=$SD/AR
fail() { echo "RESULT: BAD $*"; exit 1; }
[ "$#" = 5 ] || fail "arguments"
run=$1; version=$2; apphash=$3; rechash=$4; mode=$5
case "$run" in ''|*[!0-9]*) fail "run id";; esac
case "$version" in 12.1|11.6) ;; *) fail "version";; esac
echo "RUN $run"
m() { md5sum "$1" 2>/dev/null | cut -c1-32; }
model=$(cat /mnt/app/platform 2>/dev/null)
if [ ! -e /mnt/app/platform ] && [ "$(cat /mnt/app/version 2>/dev/null)" = 9.5.1 ] &&
   [ "$(m /mnt/app/app/HDZGOGGLE)" = df04f203fbac7b4e4221aac38b730c78 ]; then model=HDZGOGGLE2; fi
[ "$model" = HDZGOGGLE2 ] || fail "wrong model"
grep -q " $SD [^ ]* rw," /proc/mounts || fail "no writable SD card"
cd "$A" || fail "missing AR folder"
[ -s "$SD/develop.sh" ] && [ -s swap.sh ] && [ -s libawmd.so ] && grep -q '^lens ' room.txt || fail "incomplete card"
[ -s art.bin ] && [ -s sounds.bin ] && [ -s faces.bin ] && [ -s walls.txt ] || fail "incomplete content"
[ -s "$SD/HDZGOGGLE" ] && [ -s record ] || fail "previous pair missing"
[ ! -e .update-lock ] || fail "another updater is active"
idle() {
    [ ! -e /tmp/now_recording ] && [ "$(tr -d '\000' </tmp/record.dat 2>/dev/null)" = 0 ] || fail "recording or unknown"
    line=$(tail -n 1 alive.txt 2>/dev/null)
    case "$line" in *", signal 0 0, recording 0, card 1 |"*", HD arm state unknown |"*) ;; *) fail "switch quad off and wait for idle";; esac
    stamp=$(echo "$line" | cut -d' ' -f1)
    case "$stamp" in ''|*[!0-9]*) fail "heartbeat";; esac
    now=$(cut -d. -f1 /proc/uptime)
    [ "$now" -ge "$stamp" ] && [ "$((now-stamp))" -le 12 ] || fail "stale status"
}
idle
case "$mode" in check) echo "RESULT: OK idle"; exit 0;; install) ;; *) fail "mode";; esac
[ "$(m "lab-$run/app")" = "$apphash" ] && [ "$(m "lab-$run/rec")" = "$rechash" ] || fail "damaged upload"
[ "$(echo "$apphash$rechash" | wc -c)" = 65 ] || fail "missing digests"
free=$(df -k "$SD" | tail -1 | awk '{print $4}')
[ "$free" -ge 24576 ] || fail "insufficient space"
mkdir .update-lock || fail "card busy"
trap 'rmdir .update-lock' EXIT
B=before-lab-$run
mkdir "$B" || fail "backup folder"
cp "$SD/HDZGOGGLE" "$B/HDZGOGGLE" && cp record "$B/record" && cp room.txt "$B/room.txt" || fail "backup"
oldapp=$(m "$B/HDZGOGGLE"); oldrec=$(m "$B/record")
[ -n "$oldapp" ] && [ -n "$oldrec" ] && [ "$oldapp" = "$(m "$SD/HDZGOGGLE")" ] &&
    [ "$oldrec" = "$(m record)" ] && [ "$(m room.txt)" = "$(m "$B/room.txt")" ] || fail "backup verification"
for file in tracks.txt start_gate.txt walls.txt; do
    if [ -f "$file" ]; then
        cp "$file" "$B/$file" && [ "$(m "$file")" = "$(m "$B/$file")" ] || fail "backup $file"
    fi
done
if [ -s "$SD/fr0g/theme.ini" ]; then
    cp "$SD/fr0g/theme.ini" "$B/theme.ini" && [ "$(m "$SD/fr0g/theme.ini")" = "$(m "$B/theme.ini")" ] || fail "backup theme"
fi
chmod +x "lab-$run/app" "lab-$run/rec" || fail "permissions"
sync
idle
n=0
while pidof record >/dev/null && [ "$n" -lt 30 ]; do
    /mnt/app/app/record/gogglecmd -rec quit
    sleep 1
    n=$((n+1))
done
pidof record >/dev/null && fail "recorder did not exit"
restore() {
    ok=yes
    cp "$B/HDZGOGGLE" "$B/app.tmp" && chmod +x "$B/app.tmp" && mv "$B/app.tmp" "$SD/HDZGOGGLE" || ok=no
    cp "$B/record" "$B/rec.tmp" && chmod +x "$B/rec.tmp" && mv "$B/rec.tmp" record || ok=no
    sync
    [ "$(m "$SD/HDZGOGGLE")" = "$oldapp" ] && [ "$(m record)" = "$oldrec" ] || ok=no
    fail "write failed, restored $ok. Check AR/$B"
}
mv "lab-$run/app" "$SD/HDZGOGGLE" && mv "lab-$run/rec" record || restore
sync
[ "$(m "$SD/HDZGOGGLE")" = "$apphash" ] && [ "$(m record)" = "$rechash" ] || restore
if [ -f alive.txt ]; then mv alive.txt "$B/alive.txt" || restore; fi
sync
echo "RESULT: OK $version. Backup in AR/$B"

