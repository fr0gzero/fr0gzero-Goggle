exec 2>&1
A=/mnt/extsd/AR; cd $A
echo "== now"; date; uptime; df /mnt/extsd | tail -1
P=$(pidof record); echo "record pid [$P]"; for p in $P; do ls -l /proc/$p/exe; done
for p in $(pidof HDZGOGGLE); do ls -l /proc/$p/exe; done
ls -la /mnt/extsd $A; ls -la /mnt/extsd/DCIM/100HDZRO | tail -4; ls -la /dev/shm /tmp | head -40
md5sum /mnt/extsd/HDZGOGGLE record libawmd.so swap.sh /mnt/extsd/develop.sh
for f in crash.txt alive.txt swap_log.txt tap.txt show.txt sound.txt hud.txt room.txt laps.txt; do echo "== $f"; tail -90 $f; done
echo "== record_log"; head -c 6000 record_log.txt; echo; echo ...; tail -c 9000 record_log.txt
ls -la /mnt/extsd/log | tail -8
echo "== kernel"; dmesg | tail -40
echo "END OF LOGS"
