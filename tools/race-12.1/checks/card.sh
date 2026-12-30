#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
exec bwrap --die-with-parent --new-session --unshare-all --clearenv \
 --ro-bind /usr /usr --symlink usr/bin /bin --symlink usr/lib /lib --symlink usr/lib64 /lib64 \
 --ro-bind "$(readlink -f /usr/bin/awk)" /etc/alternatives/awk \
 --proc /proc --dev /dev --tmpfs /tmp --tmpfs /mnt --tmpfs /mnt/extsd \
 --ro-bind "$PWD/../release" /pair --ro-bind "$PWD/../transfer/install.sh" /installer \
 --ro-bind "$PWD/card-inside.sh" /script --setenv PATH /usr/bin:/bin --setenv LC_ALL C --chdir /tmp bash /script

