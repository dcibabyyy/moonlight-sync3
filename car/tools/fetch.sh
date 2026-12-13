#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# The exact library sources this program is built from, into $DL.
set -euo pipefail
DL=${DL:-/work/dl}
mkdir -p "$DL"; cd "$DL"
pin() {
    [ -d "$1" ] || git clone -q "$2" "$1"
    git -C "$1" checkout -q "$3"
    git -C "$1" submodule update -q --init --recursive
}
pin moonlight-common-c https://github.com/moonlight-stream/moonlight-common-c 91a754bf76db35a04438ccb68c340eaa76553528
pin opus https://github.com/xiph/opus ddbe48383984d56acd9e1ab6a090c54ca6b735a6
pin libexpat https://github.com/libexpat/libexpat bbdb35e85b68284cb20ad8876c56e9b80175babb
[ -d mbedtls-3.6.8 ] || {
    curl -fLO https://github.com/Mbed-TLS/mbedtls/releases/download/mbedtls-3.6.8/mbedtls-3.6.8.tar.bz2
    echo "bc54b818e87f49c0b3281dd85d24adaede0e63b4e822e3fbd49c005a38b9595b  mbedtls-3.6.8.tar.bz2" | sha256sum -c
    tar xf mbedtls-3.6.8.tar.bz2
}
