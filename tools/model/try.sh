#!/bin/bash
# try.sh second:what ... : what = a model number on the radio (41 51 61), rec1 or rec0. Runs until 8 seconds after the last one, then says how long the picture was off
cd "$(dirname "$0")"; L="${@: -1}"; S=$(( ${L%%:*} + 8 )); rm -f /tmp/fsck.* /tmp/now_recording
timeout $((S+9)) python3 radio.py "$@" >/tmp/bench/r.txt 2>&1 & timeout $((S+2)) python3 recorder.py .3 >/dev/null 2>&1 & sleep .5
./run.sh $S; python3 switch_report.py
