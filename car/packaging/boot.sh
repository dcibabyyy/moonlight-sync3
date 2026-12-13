#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Moonlight's service for SYNC 3. The installer puts this file in
# /fs/mp/scripts/fmods/, which FMods Tools starts with SYNC; the app starts it
# too ("now") when nothing answers. Only one runs.
# Off switches: $data/disabled, or Moonlight-disable at the root of a USB drive.
ROOT=${SYNC3_ROOT:-}            # PC tests only
data=$ROOT/fs/images/fmods_apps_data/Moonlight
run=$ROOT/fs/tmpfs/moonlight    # RAM: spares the flash
pidfile=$run/supervisor.pid
log=$run/moonlight.log
PATH=$ROOT/fs/rwdata/dev:/fs/mp/bin:$PATH
export PATH

off() {
    [ -f "$data/disabled" ] && return 0
    for drive in "$ROOT"/fs/usb*; do
        [ -f "$drive/Moonlight-disable" ] && return 0
    done
    return 1
}

# Ford's audio goes back whatever happened to the program.
give_back() {
    [ -f "$run/source-attached" ] || return 0
    srcvirtutility detach > /dev/null 2>&1
    rm -f "$run/source-attached"
}

ours() {                        # is this process a supervisor of ours?
    case "$1" in ''|*[!0-9]*) return 1 ;; esac
    pidin -p "$1" ar 2>/dev/null | grep -q Moonlight
}

main() {
    [ -x "$data/moonlight" ] || exit 0
    [ "${1:-}" = now ] || sleep "${START_DELAY:-5}"
    off && exit 0
    mkdir -p "$run" "$data/data" || exit 0
    chmod 700 "$data/data"
    old=$(cat "$pidfile" 2>/dev/null)
    [ "$old" != $$ ] && ours "$old" && exit 0
    echo $$ > "$pidfile"
    sleep 1                     # two started together: the last one written stays
    [ "$(cat "$pidfile" 2>/dev/null)" = $$ ] || exit 0

    child=
    trap 'kill $child 2>/dev/null; give_back; rm -f "$pidfile"; exit 0' TERM INT HUP
    quick=0
    while ! off; do
        : > "$log"
        "$data/moonlight" "$data/data" "$run" >> "$log" 2>&1 < /dev/null &   # >>: see the cut below
        child=$!
        seconds=0
        while kill -0 $child 2>/dev/null; do
            off && kill $child 2>/dev/null
            sleep 2
            seconds=$((seconds + 2))
            # A log that grows without end would fill the car's memory.
            if [ $((seconds % 60)) = 0 ] && [ "$(wc -c < "$log")" -gt 2000000 ]; then
                tail -c 200000 "$log" > "$log.cut" && cat "$log.cut" > "$log"
                rm -f "$log.cut"
            fi
        done
        wait $child
        code=$?
        give_back
        off && break
        echo "exit=$code after=$seconds" >> "$log"
        tail -c 60000 "$log" > "$data/data/last-crash.log"
        # Dying again and again: slower each time, at most a minute.
        if [ $seconds -lt 30 ]; then quick=$((quick + 1)); else quick=0; fi
        [ $quick -gt 10 ] && quick=10
        sleep $((2 + quick * 6))
    done
    rm -f "$pidfile"
}

main "$@"; exit 0
