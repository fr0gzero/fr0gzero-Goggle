#!/usr/bin/env bash
set -euo pipefail
kind="$1"
label="$2"
binary="$(realpath "$3")"
cd "$(dirname "$0")"
case "$kind" in
    menu) bash check.sh "$label" "$binary" 42 5:41 10:right 12:centre 13:down 13.3:centre 14:right 14.3:centre 15:right 15.25:centre 16:arm 17:wheelL 20:disarm 23:51 28:rec1 31:41 35:61;;
    reject|noion) FAULT="$kind" bash check.sh "$label" "$binary" 24 5:41 9:wheelL 12:arm 16:disarm 18:51;;
    dvr) CLOSE=1.2 bash check.sh "$label" "$binary" 30 4:41 9:wheelL 12:51 17:rec1 21:41;;
    *) echo 'usage: bash scenario.sh menu|reject|noion|dvr LABEL BINARY'; exit 2;;
esac
