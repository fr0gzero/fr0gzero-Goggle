#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
p="$(mktemp -d)"
repo="$(realpath "$1")"
for f in ar_race.c ar_race.h; do git -C "$repo" show "$(cat ../release/BASE):src/ar/$f" >"$p/$f"; done
for name in 116 121; do
   src="$p"; if [[ "$name" = 121 ]]; then src=../current/src/ar; fi
   gcc -O3 -ffast-math -I"$src" compare.c "$src/ar_race.c" -lm -o "compare$name"
   echo "Build $name"
   ./"compare$name" | tee "single$name.txt"
done
