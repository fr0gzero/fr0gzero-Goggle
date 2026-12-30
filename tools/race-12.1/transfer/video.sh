# the recordings of more than 20 MB from the last session: the newest, and the ones from the 3 hours before it. The newest comes last
cd /mnt/extsd/DCIM/100HDZRO || { echo "VIDEO none"; exit; }
size() { ls -l "$1" | awk '{ print $5 }'; }
L=$(ls -l hdz_*.ts 2>/dev/null | awk '$5 > 20000000 { print $NF }')
F=$(echo "$L" | tail -1)
[ -n "$F" ] || { echo "VIDEO none"; exit; }
A=$(size "$F"); sleep 3; B=$(size "$F")
if [ "$A" != "$B" ]; then echo "VIDEO recording"; exit; fi
T=$(date -r "$F" +%s)
for f in $L; do
  [ "$f" = "$F" ] && continue
  D=$((T - $(date -r "$f" +%s)))
  [ "$D" -ge 0 ] && [ "$D" -lt 10800 ] && echo "VIDEO $f $(size "$f")"
done
echo "VIDEO $F $B"
