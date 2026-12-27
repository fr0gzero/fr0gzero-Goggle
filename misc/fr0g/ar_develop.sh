#!/bin/sh
# fr0gOS live AR test card 2. Everything runs from the SD card; nothing is written to the goggles.
# Take the AR folder off the card and this is plain fr0gOS again.

SD=/mnt/extsd
AR=$SD/AR

# The Goggle 2 stock 9.5.1 image predates /mnt/app/platform. Match the
# known stock program there, independent of anything copied onto the SD.
# Never override a platform file or use the shared SoC as a model ID.
model=$(cat /mnt/app/platform 2>/dev/null)
if [ ! -e /mnt/app/platform ] && [ "$(cat /mnt/app/version 2>/dev/null)" = 9.5.1 ] &&
   [ "$(md5sum /mnt/app/app/HDZGOGGLE 2>/dev/null | cut -c1-32)" = df04f203fbac7b4e4221aac38b730c78 ]; then
    model=HDZGOGGLE2
fi
if [ "$model" != HDZGOGGLE2 ] || [ ! -s "$SD/HDZGOGGLE" ]; then
    /mnt/app/app/HDZGOGGLE &
    exit 0
fi

if [ -e $AR/swap.sh ] && [ -e $AR/record ]; then
	sh $AR/swap.sh &
fi

if [ -e $SD/HDZGOGGLE ]; then
	$SD/HDZGOGGLE &
else
	/mnt/app/app/HDZGOGGLE &
fi
