#!/bin/sh
# fr0gOS agent kit: card launcher. The goggles' own start script runs this file if it is on the SD card. Nothing is written to the goggles.
# To go back to stock: turn off, take develop.sh, HDZGOGGLE and the AR folder off the card, turn on.

SD=/mnt/extsd
AR=$SD/AR
STOCK=/mnt/app/app/HDZGOGGLE

built_for=$(cat $AR/built_for.txt 2>/dev/null)     # "<platform> <stock firmware version>", written by build.sh
platform=$(cat /mnt/app/platform 2>/dev/null)
version=$(cat /mnt/app/version 2>/dev/null)
# The Goggle 2's stock 9.5.1 has no platform file: known by its program
if [ ! -e /mnt/app/platform ] && [ "$version" = 9.5.1 ] &&
    [ "$(md5sum $STOCK 2>/dev/null | cut -c1-32)" = df04f203fbac7b4e4221aac38b730c78 ]; then
    platform=HDZGOGGLE2
fi

# A program built for another goggle or another firmware is never started
match=no
if [ -n "$built_for" ] && [ "$platform" = "${built_for%% *}" ] && [ -s $SD/HDZGOGGLE ]; then
    case "$version" in "${built_for#* }"*) match=yes ;; esac
fi
if [ $match != yes ]; then
    {
        echo "kit NOT started: this card was built for [$built_for], the goggles say platform [$platform] version [$version]"
        md5sum $STOCK
    } > $SD/kit_log.txt 2>&1
    $STOCK &
    exit 0
fi
echo "kit started on [$platform] [$version]" > $SD/kit_log.txt 2>&1

if [ -e $AR/swap.sh ] && [ -e $AR/record ]; then
    sh $AR/swap.sh &
fi
$SD/HDZGOGGLE &
APP=$!
# if ours stops in the first 20 seconds, the goggles' own one takes over
( sleep 20; kill -0 $APP 2>/dev/null || $STOCK ) &
