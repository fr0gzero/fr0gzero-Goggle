#!/usr/bin/env bash
# Only model, package and firmware image inputs are read. All writes are to this copy.
set -euo pipefail
cd "$(dirname "$0")"
src="$(realpath "${1:-../src/src}")"
cc="${ARM_CC:-$HOME/FrogZero/dive-lab/live/toolchain/bin/arm-linux-gcc}"
fw="${FW_IMAGES:-/mnt/d/Downloads/GOGGLE_FIRMWARE_official}"
base="${BASE80:-/mnt/d/Downloads/AR_card_fix/build80}"
if ! test -x usr/bin/qemu-arm; then
    # Ubuntu Resolute amd64. Use an existing qemu-arm if available.
    if command -v qemu-arm >/dev/null; then
        mkdir -p usr/bin
        cp "$(command -v qemu-arm)" usr/bin/qemu-arm
    else
        package='qemu-user=1:10.2.1+ds-1ubuntu3'
        apt-get download "$package"
        sum=$(apt-cache show "$package" | awk '/^SHA256:/ {print $2;exit}')
        deb=$(ls qemu-user*.deb)
        echo "$sum  $deb" | sha256sum -c -
        dpkg-deb --fsys-tarfile "$deb" | tar xf - ./usr/bin/qemu-arm
    fi
fi
if ! test -s rootfs.fex; then
    unzip -p "$fw"/WAY_BACK*/*.zip '*HDZG_OS.bin' | python3 -c 'import sys;sys.stdout.buffer.write(sys.stdin.buffer.read()[8311808:8311808+7733248])' >rootfs.fex
fi
if ! test -s app.fex; then
    tar xOf "$fw"/NEW*/*.bin hdzgoggle_app_ota-9.6.0-rc1.tar | tar xOf - app.fex >app.fex
fi
cp "$base/walls.txt" .
cp "$base/HDZGOGGLE.new" HDZ80
"$cc" -O2 -marm -march=armv7-a -mfloat-abi=hard -mfpu=vfpv3 -fPIC -shared -nostdlib -ffreestanding -fno-stack-protector -fno-builtin -Wl,--hash-style=both -w chips.c -o chips.so
gcc -O2 -I"$src" faketrack.c "$src/ar/ar_share.c" -lm -o faketrack
usr/bin/qemu-arm --version
