#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# tools/build.sh host|qnx    Run in Linux (WSL). Needs tools/fetch.sh once.
set -euo pipefail
cd "$(dirname "$0")/.."
target=${1:-qnx}
DL=${DL:-/work/dl}
OUT=${OUT:-/work/build/$target}
mkdir -p "$OUT"
if [ "$target" = qnx ]; then
    exec docker run --rm --network none -v "$PWD:/src:ro" -v "$DL:/dl:ro" -v "$OUT:/out" -w /src \
        "${ML_QNX_IMAGE:-qnx65-armv7-toolchain:8.5}" \
        make -k -j"$(nproc)" ${USB:+USB=$USB} TARGET=qnx OUT=/out DL=/dl AR=arm-unknown-nto-qnx6.5.0eabi-ar
fi
exec make -j"$(nproc)" TARGET=host OUT="$OUT" DL="$DL" "${@:2}"
