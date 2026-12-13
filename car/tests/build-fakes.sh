#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# The service for this PC, with stand-ins for the car's libraries: $OUT
set -euo pipefail
cd "$(dirname "$0")/.."
export OUT=${OUT:-/work/build/host}
mkdir -p "$OUT"
F="-g -O1 -fPIC -Wall -Wextra -Werror ${SAN:-}"
gcc $F -Isrc -Ithird_party/ti-xdais -shared tests/fake/dce.c -lavcodec -lavutil -o "$OUT/libdce.so.1"
ln -sf libdce.so.1 "$OUT/libmemmgr.so.1"
gcc $F -Isrc -shared tests/fake/screen.c -o "$OUT/libscreen.so.1"
gcc $F -Isrc -shared tests/fake/asound.c -o "$OUT/libasound.so.2"
gcc $F -Itests/fake -shared tests/fake/usbdi.c -o "$OUT/libusbdi.so.2"
bash tools/build.sh host EXTRA_INC=-Itests/fake SAN="${SAN:-}"
