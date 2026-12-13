#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Installer and boot service on a pretend car, with dash and with QNX's own ksh.
set -eu
cd "$(dirname "$0")/.."
rc=0
for shell in dash /opt/qnx650/host/linux/x86/usr/bin/ksh; do
    docker run --rm --network none -v "$PWD:/src:ro" "${ML_QNX_IMAGE:-qnx65-armv7-toolchain:8.5}" \
        bash /src/tests/installer-in-container.sh "$shell" || rc=1
done
[ $rc = 0 ] && echo "installer: ok" || echo "installer: FAILED"
exit $rc
