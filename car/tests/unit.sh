#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
cd "$(dirname "$0")/.."
DL=${DL:-/work/dl} OUT=${OUT:-/work/build/unit}
mkdir -p "$OUT"
make -s -j"$(nproc)" TARGET=host OUT="$OUT" DL="$DL" libs
gcc -g -std=gnu11 -D_GNU_SOURCE -Wall -Wextra -Werror -fsanitize=address,undefined \
    -fno-sanitize-recover=all -DUSE_MBEDTLS -DML_VERSION='"test"' -Isrc -I"$DL/moonlight-common-c/src" -I"$DL/moonlight-common-c/nanors" -I"$DL/moonlight-common-c/nanors/deps/obl" \
    -I"$DL/mbedtls-3.6.8/include" tests/unit.c src/pad.c src/host.c src/httpc.c src/identity.c src/pair_crypto.c src/copy_neon.c \
    src/util.c -o "$OUT/unit" "$OUT/libml.a" "$OUT/libmbed.a" "$OUT/libexpat.a" -lpthread
"$OUT/unit"
