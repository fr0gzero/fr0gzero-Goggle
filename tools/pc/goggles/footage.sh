# $1: list = only look, wipe = delete the footage hdz_NNNN.* in the DVR folder and nothing else
D=/mnt/extsd/DCIM/100HDZRO
cd $D || { echo "RESULT: NO DVR FOLDER"; exit; }
F=$(ls | grep -E '^hdz_[0-9]+\.(ts|mp4|jpg)$')
V=$(echo "$F" | grep -E '\.(ts|mp4)$')
if [ "$1" = list ]; then
  echo "$V"
  exit
fi
[ "$1" = wipe ] || exit
A=$(ls -l | awk '{s+=$5} END {print s}'); sleep 3; C=$(ls -l | awk '{s+=$5} END {print s}')
[ "$A" = "$C" ] || { echo "RESULT: STILL RECORDING, nothing deleted. Unplug the quad and run this again."; exit; }
L=$(echo "$V" | sed 's/^hdz_//; s/\..*//' | sort -n | tail -1)
N=0
for f in $F; do rm -f "$f" && N=$((N+1)); done
[ -n "$L" ] && : > "hdz_$L.ts"
sync
df -h /mnt/extsd | tail -1
R=$(ls | grep -cE '^hdz_[0-9]+\.(ts|mp4|jpg)$')
[ "$R" -le 1 ] && echo "RESULT: FOOTAGE DELETED, $N files" || echo "RESULT: $R FILES WOULD NOT GO, tell Claude"
