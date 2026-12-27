#!/bin/sh
# fr0gOS live AR for the original HDZero Goggle. Everything runs from the SD card; nothing is written to the goggles.
# Take this file, HDZGOGGLE and the AR folder off the card and the goggles are as they were.

SD=/mnt/extsd
AR=$SD/AR

# Each model's program sets up its own screen and radio chips, so never run this one on another goggle
if [ "$(cat /mnt/app/platform)" != "HDZGOGGLE" ] || [ ! -e $SD/HDZGOGGLE ]; then
	/mnt/app/app/HDZGOGGLE &
	exit 0
fi

if [ -e $AR/swap.sh ] && [ -e $AR/record ]; then
	sh $AR/swap.sh &
fi
$SD/HDZGOGGLE &
APP=$!
# if ours stops in the first 20 seconds, the goggles' own one takes over
( sleep 20; kill -0 $APP 2> /dev/null || /mnt/app/app/HDZGOGGLE ) &
