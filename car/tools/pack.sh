#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Builds for the car and makes the two USB drives in dist/. Run in Linux (WSL).
set -euo pipefail
cd "$(dirname "$0")/.."
OUT=${OUT:-/work/build/qnx} DL=${DL:-/work/dl}
[ "${1:-}" = --no-build ] || OUT=$OUT bash tools/build.sh qnx
version=$(tr -d '\r\n' < app/version.txt)
rm -rf dist
for kind in install uninstall; do
    d=dist/Moonlight-$version-$kind
    mkdir -p "$d/SyncMyMod/app"
    : > "$d/DONTINDX.MSA"
    cp packaging/autoinstall.sh "$d/SyncMyMod/"
    cp app/version.txt "$d/SyncMyMod/app/"
    if [ $kind = install ]; then
        cp app/*.qml app/*.png "$d/SyncMyMod/app/"
        mkdir "$d/SyncMyMod/files"
        cp "$OUT/moonlight" tests/fixtures/clip.h264 packaging/boot.sh "$d/SyncMyMod/files/"
        cp LICENSE THIRD_PARTY.md "$d/SyncMyMod/"
        for f in moonlight-common-c/LICENSE.txt moonlight-common-c/enet/LICENSE moonlight-common-c/nanors/LICENSE \
                 mbedtls-3.6.8/LICENSE opus/COPYING libexpat/COPYING; do
            printf '\n===== %s =====\n\n' "$f"; tr -d '\r' < "$DL/$f"
        done > "$d/SyncMyMod/LICENSES.txt"
        printf '\n===== TI XDAIS headers =====\n\n' >> "$d/SyncMyMod/LICENSES.txt"
        sed -n '1,/\*\//p' third_party/ti-xdais/ti/xdais/ialg.h >> "$d/SyncMyMod/LICENSES.txt"
    else
        : > "$d/SyncMyMod/uninstall"
    fi
    if grep -lr $'\r' "$d" --include='*.sh' --include='*.qml'; then echo "CRLF above"; exit 1; fi
    (cd "$d" && find . -type f ! -name SHA256SUMS | sort | xargs sha256sum > SHA256SUMS)
    (cd "$d" && zip -qrX "../Moonlight-$version-$kind.zip" .)
done
file "dist/Moonlight-$version-install/SyncMyMod/files/moonlight"
ls -l dist dist/*/SyncMyMod/files
