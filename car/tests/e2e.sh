#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# e2e.py with its own network: nothing here can reach a real Sunshine.
set -euo pipefail
cd "$(dirname "$0")/.."
export OUT=${OUT:-/work/build/host}
APPDEFS=-DML_HIDDEN_LIMIT_S=8 bash tests/build-fakes.sh > "$OUT.log" 2>&1 || { tail -30 "$OUT.log"; exit 1; }
exec unshare -n bash -c 'ip link set lo up; ip addr add 10.77.0.1/32 dev lo; exec python3 tests/e2e.py'
