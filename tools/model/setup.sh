#!/bin/bash
# setup.sh HDZEROGOGGLE2_Rev20250715.zip HDZERO_GOGGLE2-77-198-9.6.0-rc1.bin HDZGOGGLE.new : builds the bench on a fresh Linux box, as root
# Both firmware files are in D:\Downloads\GOGGLE_FIRMWARE_official, HDZGOGGLE.new is in any AR_card_fix\buildNN
set -e; Z=$(readlink -f "$1"); N=$(readlink -f "$2"); H=$(readlink -f "$3"); cd "$(dirname "$0")"; B=$PWD; F=${FW:-/home/claude/fw}
need() { command -v $1 >/dev/null || PK="$PK $2"; }; need qemu-arm qemu-user; need unsquashfs squashfs-tools; need arm-linux-gnueabihf-gcc gcc-arm-linux-gnueabihf; need unzip unzip
[ -z "$PK" ] || { apt-get update -qq || true; apt-get install -y -qq $PK; }
command -v jefferson >/dev/null || pip install -q --break-system-packages jefferson
mkdir -p $F/x /tmp/bench /mnt/extsd; unzip -qoj "$Z" '*HDZG_OS.bin' -d $F/x; tar xf "$N" -C $F/x; tar xf $F/x/hdzgoggle_app_ota-*.tar -C $F/x
dd if=$F/x/HDZG_OS.bin of=$F/x/rootfs.fex iflag=skip_bytes,count_bytes skip=8311808 count=7733248 bs=1M status=none
rm -rf $F/rootfs $F/app; unsquashfs -q -n -d $F/rootfs $F/x/rootfs.fex >/dev/null 2>&1 || [ -d $F/rootfs/lib ]
jefferson -f -d $F/app $(find $F/x -name app.fex | head -1) >/dev/null 2>&1; A=$(dirname "$(find $F/app -name setting.ini | head -1)")
[ -e /mnt/app ] && mv /mnt/app /mnt/app.old.$$; cp -r "$A" /mnt/app; printf 'HDZGOGGLE2' > /mnt/app/platform; rm -f /mnt/app/setting.ini
printf '[autoscan]\nstatus=2\nlast_source=0\nsource=1\n[elrs]\nenable=true\n[settings]\nfile_version=1\n' > /mnt/app/setting.ini
mkdir -p xl; for l in lib_ise_mo.so libmpp_ise.so; do cp "$(find $F/rootfs /mnt/app -name $l | head -1)" xl/; done
truncate -s 16588800 /tmp/bench/fb.raw; cp "$H" HDZ; chmod +x HDZ
mountpoint -q /mnt/extsd || mount -t tmpfs card /mnt/extsd; mountpoint -q $F/rootfs/mnt/extsd || mount --bind /mnt/extsd $F/rootfs/mnt/extsd
arm-linux-gnueabihf-gcc -O2 -marm -march=armv7-a -mfloat-abi=hard -mfpu=vfpv3 -fPIC -shared -nostdlib -ffreestanding -fno-stack-protector -fno-builtin -Wl,--hash-style=both -w chips.c -o chips.so
echo "BENCH READY. Try: $B/try.sh 6:41 14:51 21:rec1 24:41 31:rec1 34:51"
