#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# The app and the real service together. Needs tests/build-fakes.sh first.
set -u
cd "$(dirname "$0")/.."
OUT=${OUT:-/work/build/host}
W=$(mktemp -d); mkdir "$W"/{data,run,usb}; mkfifo "$W/pads"; sleep 600 > "$W/pads" & hold=$!
LD_LIBRARY_PATH=$OUT ML_PORT=47813 ML_CLIP=$PWD/tests/fixtures/clip.h264 ML_DRIVE=$W/usb ML_SOURCE_TOOL=true FAKE_USB=$W/pads \
    "$OUT/moonlight" "$W/data" "$W/run" > "$W/run/moonlight.log" 2>&1 & service=$!
sleep 1
QT_QPA_PLATFORM=offscreen QML_XHR_ALLOW_FILE_WRITE=1 QT_QUICK_BACKEND=software \
    timeout 250 qmltestrunner -input tests/tst_real.qml 2>&1 | grep -v "propagateSizeHints"
code=${PIPESTATUS[0]}
kill -0 $service 2>/dev/null || { echo "the service died"; code=1; }
ls "$W/usb"
[ "$code" = 0 ] || tail -40 "$W/run/moonlight.log"
kill $service $hold; rm -rf "$W"
[ "$code" = 0 ] && echo "app and service: ok" || echo "app and service: FAILED"
exit "$code"
