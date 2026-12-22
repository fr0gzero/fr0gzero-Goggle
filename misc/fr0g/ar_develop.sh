#!/bin/sh
# fr0gOS live AR test card. Everything runs from the SD card; nothing is written to the goggles.
# Take the AR folder off the card and this is plain fr0gOS again.

SD=/mnt/extsd
AR=$SD/AR

if [ -d $AR ]; then
	# 1. one-time hardware test: about half a minute, results in AR/bench.txt
	if [ -e $AR/RUN_BENCH ] && [ -e $AR/fr0g_ar_bench ]; then
		mv $AR/RUN_BENCH $AR/BENCH_STARTED
		$AR/fr0g_ar_bench $AR > $AR/bench.txt 2>&1
		mv $AR/BENCH_STARTED $AR/BENCH_DONE
		sync
	fi
	# 2. swap in the recorder with the video tap, until the next restart
	if [ -e $AR/record ]; then
		REC=/mnt/app/app/record
		$REC/gogglecmd -rec quit
		N=0
		while pidof record > /dev/null && [ $N -lt 30 ]; do
			sleep 0.2
			N=$((N + 1))
		done
		if pidof record > /dev/null; then
			echo "stock recorder would not stop; left alone" > $AR/record_log.txt
		else
			$AR/record $REC/confs/record.conf > $AR/record_log.txt 2>&1 &
			sleep 2
			# if ours did not stay up, put the stock one back
			pidof record > /dev/null || $REC/record &
		fi
	fi
fi

if [ -e $SD/HDZGOGGLE ]; then
	$SD/HDZGOGGLE &
else
	/mnt/app/app/HDZGOGGLE &
fi
