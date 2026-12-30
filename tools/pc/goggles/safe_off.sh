# runs on the goggles: closes the recording for good, so the power can go. The goggles start a new one by themselves while there is picture, so the program that does that is frozen first
H=$(pidof HDZGOGGLE); kill -STOP $H
/mnt/app/app/record/gogglecmd -rec stop
for i in 1 2 3 4 5 6 7 8 9 10 11 12; do sleep 1; A=$(ls -l /mnt/extsd/DCIM/100HDZRO | tail -2); sleep 1; [ "$A" = "$(ls -l /mnt/extsd/DCIM/100HDZRO | tail -2)" ] && break; done
sync; sleep 1; F=$(ls /mnt/extsd/DCIM/100HDZRO/*.ts | tail -1); R=$(ls -l /proc/$(pidof record)/fd 2>/dev/null | grep -c "DCIM.*\.ts")
echo "$F open $R"; if [ "$R" = 0 ]; then sync; echo SAFE; else kill -CONT $H; echo "NOT SAFE"; fi
