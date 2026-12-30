#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
[[ "$1" =~ ^[a-zA-Z0-9_.-]+$ && "$1" != .. ]]
out="$(mktemp -d "$PWD/$1-XXXXXX")"
echo "$out"
binary="$(realpath "$2")"
shift 2
test -s "$binary"
sha256sum "$binary" | tee "$out/hash.txt"
exec bwrap --die-with-parent --new-session --unshare-all --clearenv \
  --ro-bind /usr /usr --symlink usr/bin /bin --symlink usr/lib /lib --symlink usr/lib64 /lib64 \
  --proc /proc --dev /dev --tmpfs /tmp --tmpfs /mnt --tmpfs /mnt/extsd \
  --ro-bind "$PWD" /input --ro-bind "$binary" /program --bind "$out" /result \
  --setenv FAULT "${FAULT:-none}" --setenv CLOSE "${CLOSE:-0.3}" \
  --setenv PATH /usr/bin:/bin --setenv HOME /tmp --setenv LC_ALL C --chdir /tmp \
  bash /input/inside.sh "$@"
