#!/bin/sh
# Build a tree that apply.py has worked on and put the SD card files in a folder. Writes nothing to any card or goggle.
#
#   agent-kit/build.sh <your checkout> <empty output folder> --stock <version> [--model goggle2|goggle|boxpro]
#
# --stock: the firmware version the owner's goggles show on their firmware page, e.g. 9.5.1. The card refuses to start on any other.
# --model: goggle2 (default) is the only one anything like this has run on.
# Note: HDZero's setup.sh deletes build_* in the checkout and downloads a compiler (about 50 MB) the first time.
set -eu
die() { echo "build.sh: $*" >&2; exit 1; }
KIT=$(cd "$(dirname "$0")" && pwd)
REPO=$(dirname "$KIT")
[ $# -ge 2 ] || die "usage: build.sh <checkout> <empty folder> --stock <version> [--model goggle2|goggle|boxpro]"
TARGET=$(cd "$1" && pwd) || die "no such checkout: $1"
OUT=$2
shift 2
STOCK=
MODEL=goggle2
while [ $# -gt 0 ]; do
    case "$1" in
    --stock) STOCK=${2:-}; shift 2 ;;
    --model) MODEL=${2:-}; shift 2 ;;
    *) die "unknown option $1" ;;
    esac
done
[ -n "$STOCK" ] || die "--stock is needed: ask the owner what firmware version the goggles show"
case "$MODEL" in
goggle2) PLATFORM=HDZGOGGLE2 ;;
goggle) PLATFORM=HDZGOGGLE ;;
boxpro) PLATFORM=HDZBOXPRO ;;
*) die "--model is goggle2, goggle or boxpro" ;;
esac
STATE=$TARGET/agent-kit-applied.json
[ -f "$STATE" ] || die "apply.py has not been run on $TARGET"
[ ! -e "$OUT" ] || [ -z "$(ls -A "$OUT")" ] || die "$OUT is not empty"
FEATURES=$(python3 -I -c 'import json,sys; print(" ".join(json.load(open(sys.argv[1]))["features"]))' "$STATE")
has() { case " $FEATURES " in *" $1 "*) return 0 ;; esac; return 1; }

if [ "$MODEL-$STOCK" != goggle2-9.5.1 ]; then
    echo "NOTE: only a Goggle 2 with stock 9.5.1 has ever run this code. $MODEL with $STOCK is compile-checked at most."
fi
case "$STOCK" in
9.6*) git -C "$TARGET" merge-base --is-ancestor f9ff184 HEAD 2>/dev/null ||
    echo "NOTE: stock $STOCK brought a new FPGA. Base your tree on HDZero's $STOCK source (or later), not on an older commit." ;;
9.5*) if git -C "$TARGET" merge-base --is-ancestor f9ff184 HEAD 2>/dev/null; then
    echo "NOTE: your source is HDZero 9.6.0 or later but the goggles run $STOCK. Use base commit 2005740, or update the goggles first (the owner's choice)."
fi ;;
esac

(cd "$TARGET" && bash setup.sh automated_build)
make -C "$TARGET/build_$MODEL" -j"$(nproc 2>/dev/null || echo 2)" HDZGOGGLE record   # only these two: "make" or "make all" would also pack a flash file

mkdir -p "$OUT/AR/licences"
cp "$TARGET/build_$MODEL/HDZGOGGLE" "$OUT/HDZGOGGLE"
"$TARGET/toolchain/bin/arm-linux-strip" "$OUT/HDZGOGGLE"
cp "$KIT/card/develop.sh" "$OUT/develop.sh"
# Our own recorder goes on the card only if something in it is wanted: otherwise the goggles' own one is left alone
if has race || has monsters || has tracker || has fix-recorder-memory-safety; then
    cp "$TARGET/build_$MODEL/record" "$OUT/AR/record"
    "$TARGET/toolchain/bin/arm-linux-strip" "$OUT/AR/record"
    cp "$REPO/misc/fr0g/ar/swap.sh" "$REPO/misc/fr0g/ar/libawmd.so" "$OUT/AR/"
fi
echo "$PLATFORM $STOCK" > "$OUT/AR/built_for.txt"
cp "$REPO/LICENSE" "$OUT/AR/licences/HDZERO_GOGGLE_LICENCE.txt"
cp "$KIT/licences/APRILTAG_LICENCE.txt" "$OUT/AR/licences/"

if has race; then
    cp "$REPO/misc/fr0g/apexfonts/OFL.txt" "$OUT/AR/licences/TITILLIUM_OFL.txt"
fi
if has monsters; then
    cp "$REPO/misc/fr0g/ar/art.bin" "$REPO/misc/fr0g/ar/sounds.bin" "$REPO/misc/fr0g/ar/faces.bin" "$OUT/AR/"
    cp "$REPO"/misc/fr0g/art/*_LICENCE.txt "$REPO/misc/fr0g/art/FREEDOOM_CREDITS.txt" "$REPO/misc/fr0g/art/FREEDOOM_SAW_LICENSE.md" \
        "$REPO/misc/fr0g/art/FREEDOOM_SAW_CREDITS.txt" "$OUT/AR/licences/"
    cp "$REPO/misc/fr0g/art/chainsaw/README.txt" "$OUT/AR/licences/CHAINSAW_CC0.txt"
    # The room file is fr0g's, for 190 mm sheets and his big cube. print_sheets.py prints 170 mm, and 160 mm on the cube: say so on this card
    sed -e 's/^# Every black square is 190 mm wide, except on the cube\./# Every black square is 170 mm wide (160 on the cube): what print_sheets.py prints./' \
        -e 's/^marker_mm 190$/marker_mm 170/' -e 's/^cube maw 240 300 300 300 /cube maw 160 200 200 200 /' \
        "$REPO/misc/fr0g/ar/room.txt" | cat - "$KIT/card/settings_monsters.txt" > "$OUT/AR/room.txt"
    grep -q '^marker_mm 170' "$OUT/AR/room.txt" && grep -q '^cube maw 160 ' "$OUT/AR/room.txt" ||
        die "misc/fr0g/ar/room.txt has changed: set marker_mm and the cube line in $OUT/AR/room.txt to the size of the printed sheets"
    if has race; then
        printf '# doom or race; race sheets are 80 and up\nkit_mode doom\nkit_beep 1\nname 80 START\nname 81 FINISH\n' >> "$OUT/AR/room.txt"
    fi
elif has race || has tracker; then
    cp "$KIT/card/room_race.txt" "$OUT/AR/room.txt"
fi

echo
echo "Card files in $OUT. Features: $FEATURES. For: $PLATFORM $STOCK."
echo "Nothing has been written to a card. See AGENT_INSTALL.md: back up the card first, ask the owner, then copy."
