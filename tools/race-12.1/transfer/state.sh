#!/bin/sh
# Read-only device and SD preflight.
SD=/mnt/extsd
echo "GOGGLES"
echo "UP $(cut -d. -f1 /proc/uptime)"
echo "BOOT $(cat /proc/sys/kernel/random/boot_id)"
# The Goggle 2 stock 9.5.1 image predates /mnt/app/platform. Match the
# known stock program there, independent of anything copied onto the SD.
# Never override a platform file or use the shared SoC as a model ID.
model=$(cat /mnt/app/platform 2>/dev/null)
if [ ! -e /mnt/app/platform ] && [ "$(cat /mnt/app/version 2>/dev/null)" = 9.5.1 ] &&
   [ "$(md5sum /mnt/app/app/HDZGOGGLE 2>/dev/null | cut -c1-32)" = df04f203fbac7b4e4221aac38b730c78 ]; then
    model=HDZGOGGLE2
fi
echo "PLATFORM ${model:-UNKNOWN}"
echo "STOCK $(cat /mnt/app/version 2>/dev/null)"
active() {
    for pid in $(pidof "$1"); do
        [ "$(readlink "/proc/$pid/exe")" = "$2" ] && return 0
    done
    return 1
}
if active HDZGOGGLE "$SD/HDZGOGGLE" && active record "$SD/AR/record"; then
    echo "GAME ready"
    awk '/^---- fr0gOS .* started/{v=$3} END {if(v) print "RUNNING " v}' "$SD/AR/alive.txt" 2>/dev/null
fi
if ! grep -q " $SD " /proc/mounts; then echo "CARD none"
elif grep -q " $SD [^ ]* rw," /proc/mounts && [ -w "$SD" ]; then echo "CARD ok"
else echo "CARD locked"; fi
echo "FREE $(df -m $SD 2>/dev/null | tail -1 | awk '{ print $4 }')"
for f in voxels:$SD/AR/voxels.bin voxels.new:$SD/AR/voxels.new HDZGOGGLE:$SD/HDZGOGGLE record:$SD/AR/record art:$SD/AR/art.bin sounds:$SD/AR/sounds.bin faces:$SD/AR/faces.bin HDZGOGGLE.new:$SD/AR/HDZGOGGLE.new record.new:$SD/AR/record.new art.new:$SD/AR/art.new sounds.new:$SD/AR/sounds.new faces.new:$SD/AR/faces.new install.sh:$SD/AR/install.sh walls.txt:$SD/AR/walls.txt DOOM1.WAD:$SD/AR/DOOM1.WAD DOOM2.WAD:$SD/AR/DOOM2.WAD DOOM.WAD:$SD/AR/DOOM.WAD; do
  [ "$1" = files ] && [ -f "${f#*:}" ] && echo "MD5 ${f%%:*} $(md5sum "${f#*:}" | cut -c1-32)"
done
echo "STATE END"
