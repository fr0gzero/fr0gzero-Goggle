#!/bin/sh
# fr0gOS live AR test card 2. Everything runs from the SD card; nothing is written to the goggles.
# Take the AR folder off the card and this is plain fr0gOS again.

SD=/mnt/extsd
AR=$SD/AR

if [ -e $AR/swap.sh ] && [ -e $AR/record ]; then
	sh $AR/swap.sh &
fi

if [ -e $SD/HDZGOGGLE ]; then
	$SD/HDZGOGGLE &
else
	/mnt/app/app/HDZGOGGLE &
fi
