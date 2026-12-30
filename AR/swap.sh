#!/bin/sh
# fr0gOS live AR: put our recorder (the one with the video tap) in place of the stock one, until the next restart.
# Runs beside the HUD, so a slow swap never holds up the picture. If ours won't start, the stock one goes back.
AR=/mnt/extsd/AR; REC=/mnt/app/app/record
export LD_LIBRARY_PATH=$LD_LIBRARY_PATH:/lib/libffmpeg:/lib/eyesee-mpp:$AR
exec > $AR/swap_log.txt 2>&1 < /dev/null
cd /
echo "uptime $(cat /proc/uptime)"
if ls -l /proc/$(pidof record)/exe | grep -q "$AR/record"; then echo "ours is already running"; echo "RESULT: GAME READY"; exit 0; fi
# ask again every second: a request sent while the stock recorder is still starting gets thrown away
N=0
while pidof record > /dev/null && [ $N -lt 45 ]; do
	$REC/gogglecmd -rec quit
	sleep 1
	N=$((N + 1))
done
echo "stock recorder: asked $N times, uptime $(cat /proc/uptime)"
if pidof record > /dev/null; then echo "RESULT: STOCK RECORDER WOULD NOT STOP, left alone"; sync; exit 1; fi
$AR/record $REC/confs/record.conf > $AR/record_log.txt 2>&1 &
sleep 5
if pidof record > /dev/null; then
	echo "RESULT: GAME READY"
else
	echo "RESULT: OURS DIED, stock one put back"
	$REC/record > /dev/null 2>&1 &
	sleep 2
	echo "stock pid [$(pidof record)]"
fi
sync
