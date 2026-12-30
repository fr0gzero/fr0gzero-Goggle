#!/usr/bin/env bash
# Keep __FILE__, timestamps and ELF loader paths independent of the PC folder.
set -euo pipefail
cd "$(dirname "$0")"
dst="${1:-rebuilt}"
d="${LAB_TOOLS:-$HOME/FrogZero/dive-lab}"
b="$(mktemp -d /tmp/fr0g-build.XXXXXX)"
mkdir -p "$dst"
echo "Linux build folder: $b"
tar cf - -C current CMakeLists.txt lib src conf VERSION | tar xf - -C "$b"
bwrap --die-with-parent --new-session --unshare-all --clearenv \
  --ro-bind /usr /usr --symlink usr/bin /bin --symlink usr/lib /lib --symlink usr/lib64 /lib64 \
  --ro-bind /etc/alternatives /etc/alternatives --proc /proc --dev /dev --tmpfs /tmp \
  --ro-bind "$d/cmaketool/cmake/data" /cmake --ro-bind "$d/live/toolchain" /arm \
  --bind "$b" /fr0g --bind "$(realpath "$dst")" /out --chdir /fr0g \
  --setenv HOME /tmp --setenv LC_ALL C --setenv TZ UTC --setenv SOURCE_DATE_EPOCH 1798579646 \
  --setenv PATH /cmake/bin:/arm/bin:/usr/bin:/bin \
  bash -euo pipefail -c '
cmake -S /fr0g -B /fr0g/build -DHDZ_GOGGLE2=ON -DCMAKE_SKIP_RPATH=ON -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE=/arm/share/buildroot/toolchainfile.cmake >/out/config.log 2>&1 || { tail -26 /out/config.log; exit 1; }
make -C build -j6 HDZGOGGLE record >/out/compile.log 2>&1 || { tail -24 /out/compile.log; exit 1; }
for app in HDZGOGGLE record; do
 arm-linux-strip -o "/out/$app.new" "build/$app"
 arm-linux-nm -n "build/$app" | grep -i " t " | gzip -9n > "/out/SYMBOLS_$app.gz"
 if arm-linux-readelf -d "/out/$app.new" | grep -E "RPATH|RUNPATH"; then exit 1; fi
 sha256sum "/out/$app.new"
done'

