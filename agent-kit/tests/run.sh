#!/bin/sh
# Host tests of the kit's own code (the glue). The race rules have their own tests in tools/race-tests.
set -e
cd "$(dirname "$0")/../.."
out=$(mktemp -d)
for feature in "-DKIT_RACE=1" "-DKIT_MONSTERS=1"; do
    ${CC:-gcc} -std=gnu11 -O1 -g -fsanitize=address,undefined -ffunction-sections -fdata-sections -Wl,--gc-sections \
        -DKIT=1 $feature -D_GNU_SOURCE -DHDZGOGGLE2=1 -DLV_CONF_INCLUDE_SIMPLE -Isrc -Isrc/core -Ilib/lvgl -Ilib/lvgl/lvgl -Ilib/log/include \
        -o "$out/armed" agent-kit/tests/armed.c
    "$out/armed"
done
rm -rf "$out"
