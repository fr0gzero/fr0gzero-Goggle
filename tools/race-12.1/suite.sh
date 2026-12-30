#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")"
tag="${1:-r121}"
image="${2:-release/HDZGOGGLE.new}"
for k in menu dvr noion reject; do
    bash model/scenario.sh "$k" "$k$tag" "$image" >"model/$k$tag.log" 2>&1 || { tail -20 "model/$k$tag.log"; exit 1; }
done
python3 model/assess.py model/*"$tag"-* | tee "model/tests$tag.txt"
exit "${PIPESTATUS[0]}"
