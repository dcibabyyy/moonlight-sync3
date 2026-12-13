#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# The app's pages with a pretend service; pictures of each in /tmp/ml-shots.
set -u
cd "$(dirname "$0")/.."
rm -rf /tmp/ml-shots /tmp/ml-commands; mkdir -p /tmp/ml-shots
python3 tests/fake-service.py 47899 & fake=$!
sleep 0.5
QT_QPA_PLATFORM=offscreen QML_XHR_ALLOW_FILE_WRITE=1 QML_XHR_ALLOW_FILE_READ=1 QT_QUICK_BACKEND=software \
    timeout 170 qmltestrunner -input tests/tst_app.qml 2>&1 | grep -v "propagateSizeHints"
code=${PIPESTATUS[0]}
kill $fake
grep -q '/bin/sh /fs/mp/scripts/fmods/Moonlight.sh' /tmp/ml-commands || { echo "the start command was not written"; code=1; }
[ "$code" = 0 ] && echo "app: ok" || echo "app: FAILED"
exit "$code"
