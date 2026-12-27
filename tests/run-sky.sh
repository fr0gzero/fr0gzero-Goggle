#!/bin/bash
set -eu
out=$(mktemp -d)
python3 tests/core_model.py "$out/Core.pk3"
args=()
for i in {0..7}; do args+=("boss.$i=voxels/core$i.kvx"); done
python3 misc/fr0g/ar/voxel_pack.py "$out/Core.pk3" "${args[@]}" -o "$out/voxels.bin"
if [ "${VOXELS:-}" = off ]; then unset VOXELS; else export VOXELS=${VOXELS:-$out/voxels.bin}; fi
cc -O0 -g -Isrc -Wall -Wextra -Werror -Wno-format-truncation -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer tests/sky.c src/ar/{ar_fx,ar_gore,ar_share,fr0g_ar_draw,fr0g_ar_pose}.c src/core/{fr0g_ar_cowl,fr0g_trigger}.c -lm -pthread -o "$out/sky"
"$out/sky" "${1:-tests/sky-room.txt}"
cc -O2 -Isrc tests/two_tags.c src/ar/ar_tags.c -lm -o "$out/tags"
"$out/tags"
cc -O2 -ffunction-sections -fdata-sections -Wl,--gc-sections -Isrc tests/geometry.c src/ar/{ar_share,ar_live,fr0g_ar_pose}.c -lm -o "$out/geometry"
"$out/geometry" tests/sky-room.txt
