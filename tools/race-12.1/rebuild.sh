#!/usr/bin/env bash
# Ubuntu. No writes to the source repository or the tested app pair.
set -euo pipefail
cd "$(dirname "$0")"
d="${LAB_TOOLS:-$HOME/FrogZero/dive-lab}"
export PATH="$d/cmaketool/cmake/data/bin:$d/live/toolchain/bin:$PATH"
repo="${1:?Pass a local fr0gzero-goggle Git repository containing the base commit}"
base="$(cat release/BASE)"
git -C "$repo" cat-file -e "$base^{commit}"
if [[ -e current ]]; then
  echo 'Use a fresh extraction. The source directory current already exists.' >&2
  exit 1
fi
mkdir current
git -C "$repo" archive "$base" CMakeLists.txt VERSION LICENSE lib src conf | tar xf - -C current
(cd current && git apply --check ../release/fr0gOS-12.patch && git apply ../release/fr0gOS-12.patch)
bash build.sh rebuilt
for app in HDZGOGGLE record; do
 cmp "release/$app.new" "rebuilt/$app.new"
 echo "$app byte-identical"
done
