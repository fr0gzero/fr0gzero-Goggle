exec 2>&1
A=/mnt/extsd/AR; cd $A || exit 1
if [ -e /tmp/now_recording ] || { [ -s /tmp/fr0g_copy.state ] && ! grep -q ' idle$' /tmp/fr0g_copy.state; }; then
  echo 'LOGS BUSY'
  exit 41
fi
echo "== now"; date; uptime; df /mnt/extsd | tail -1
P=$(pidof record); echo "record pid [$P]"; for p in $P; do ls -l /proc/$p/exe; done
for p in $(pidof HDZGOGGLE); do ls -l /proc/$p/exe; done
ls -la /mnt/extsd $A; ls -la /mnt/extsd/DCIM/100HDZRO | tail -4; ls -la /dev/shm /tmp | head -40
md5sum /mnt/extsd/HDZGOGGLE record libawmd.so swap.sh /mnt/extsd/develop.sh
for f in crash.txt alive.txt swap_log.txt tap.txt show.txt sound.txt hud.txt room.txt laps.txt race.txt race_log.txt tracks.txt start_gate.txt; do echo "== $f"; tail -90 $f; done
# Keep regular post-flight diagnostics bounded, even after a long session.
for f in around.txt motion.txt radio.txt noise.txt link.txt; do
  echo "== $f"
  if [ ! -s "$A/$f" ]; then echo "(empty or unavailable)"; continue; fi
  case "$f" in around.txt) cap=32768;; motion.txt) cap=3145728;; radio.txt) cap=1048576;; *) cap=131072;; esac
  # A clipped tail can begin in the middle of a row. Drop that fragment.
  bytes=$(ls -l "$A/$f" | awk '{print $5}')
  if [ "${bytes:-0}" -gt "$cap" ]; then
    echo "# Last complete rows from $cap bytes of $bytes"
    tail -c "$cap" "$A/$f" | tail -n +2
  else
    tail -c "$cap" "$A/$f"
  fi
  echo
done
echo "== record_log"; head -c 6000 record_log.txt; echo; echo ...; tail -c 9000 record_log.txt
ls -la /mnt/extsd/log | tail -8
echo "== kernel"; dmesg | tail -40
echo "END OF LOGS"
