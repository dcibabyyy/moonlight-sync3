#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Installs, updates or removes Moonlight for SYNC 3. No file of Ford's is
# changed; the Custom Apps list gets one entry. LF line endings.
#
# Drive:  DONTINDX.MSA
#         SyncMyMod/autoinstall.sh      this file
#         SyncMyMod/app/...             the pages, the icons, version.txt
#         SyncMyMod/files/...           moonlight, clip.h264, boot.sh
#         SyncMyMod/pair/...            optional: a pairing made on the PC. It opens
#                                       that PC, so it leaves the drive once copied.
#         SyncMyMod/uninstall           optional empty file: remove instead of install
# Log:    <APP_FOLDER>-install.log at the drive root.

APP_ID=com.moonlightsync3.app
APP_NAME='Moonlight'
APP_FOLDER=Moonlight
APP_FILE=Main.qml                 # starts with a capital letter
APP_HIDE_TITLE=true               # true: the app needs its own visible exit
APP_AUTHOR='MoonlightSync3'

# ---------------------------------------------------------------------------
set -u
ROOT=${SYNC3_ROOT:-}              # PC tests only: a fake file system
PATH=$ROOT/fs/rwdata/dev:/fs/mp/bin:$PATH
export PATH
here=$(cd "$(dirname "$0")" && pwd) || exit 1     # absolute: it must die with the drive
CUSTOM=$ROOT/fs/mp/fordhmi/qml/hmicustomapps
REGISTRY=$CUSTOM/apps.json
APP_DIR=$CUSTOM/apps/$APP_FOLDER
DATA=$ROOT/fs/images/fmods_apps_data/$APP_FOLDER
BOOT=$ROOT/fs/mp/scripts/fmods/$APP_FOLDER.sh
STATUS=$ROOT/fs/tmpfs/status
LOG=$here/../$APP_FOLDER-install.log
PAUSE=${SYNC3_PAUSE:-1}           # PC tests use 0
RUN=$ROOT/fs/tmpfs/moonlight
opened=no
screen=no
stopped=no

show() { echo "$1" > "$STATUS"; echo "$1" >> "$LOG"; sleep "$PAUSE"; }
progress() { echo "PROGRESS $1" > "$STATUS"; }

close_fs() {
    [ "$opened" = yes ] || return 0
    opened=no
    rm -f "$REGISTRY.new" "$BOOT.new"
    rm -rf "$APP_DIR.new"
    sync
    remount_ro.sh || { echo 'remount_ro=failed' >> "$LOG"; return 1; }
    sync
}

# Asks the running service to end, and waits until it has.
stop_service() {
    [ -d "$DATA" ] || return 0
    stopped=yes
    : > "$DATA/disabled"
    waited=0
    while [ -f "$RUN/supervisor.pid" ] && [ "$waited" -lt 15 ]; do
        sleep 1
        waited=$((waited + 1))
    done
}

# The last step, success or not: wait for the drive to leave, restart SYNC.
finish() {                        # finish ok|error "message"
    trap '' HUP INT TERM
    # A failed update must not leave the old version switched off.
    [ "$stopped" = yes ] && [ -d "$DATA" ] && rm -f "$DATA/disabled"
    close_fs || set -- error 'The system partition could not be closed. Restart SYNC.'
    echo "result=$1" >> "$LOG"
    sync
    if [ "$1" = ok ]; then progress 100; show "$2 Remove the USB drive to restart."
    else show "ERROR $2"; fi
    if [ "$screen" = yes ]; then
        waited=0
        while [ -f "$here/autoinstall.sh" ] && [ "$waited" -lt 180 ]; do
            sleep 1
            waited=$((waited + 1))
        done
        echo REBOOT > "$STATUS"
        sleep 3
    fi
    [ "$1" = ok ] && exit 0
    exit 1
}

start_screen() {
    command -v instutility > /dev/null 2>&1 || return 0
    if ! pidin -f an 2>/dev/null | grep -q instutility; then
        # Clean child: normal signals, nothing held open on the drive.
        ( trap - TERM HUP INT; cd / && exec instutility ) < /dev/null > /dev/null 2>&1 &
        sleep 2                   # FMods: "Important!! Do not remove it"
    fi
    screen=yes
}

copy() { cp "$1" "$2" && cmp -s "$1" "$2"; }

# A pairing made on the PC replaces the car's, and leaves the drive only when the
# copy in the car is proven and on the flash. Nothing about it is logged but the result.
take_pairing() {
    [ -d "$here/pair" ] || return 0
    for f in client.pem key.pem hosts.txt; do [ -s "$here/pair/$f" ] || return 1; done
    (
        umask 077
        for f in "$here/pair/"*; do
            copy "$f" "$DATA/data/${f##*/}.new" 2>/dev/null || exit 1
        done
        for f in "$here/pair/"*; do
            chmod 600 "$DATA/data/${f##*/}.new" &&
                mv -f "$DATA/data/${f##*/}.new" "$DATA/data/${f##*/}" || exit 1
        done
    ) || { rm -f "$DATA/data/"*.new; return 1; }
    sync
}

# Written over first: FAT only forgets the name of a deleted file.
wipe_pairing() {
    for f in "$here/pair/"*; do
        [ -f "$f" ] && dd if=/dev/zero of="$f" bs=1024 count=8 conv=notrunc > /dev/null 2>&1
    done
    sync
    rm -rf "$here/pair"
    sync
    [ ! -d "$here/pair" ]
}

register() {
    jq --arg id "$APP_ID" --arg name "$APP_NAME" --arg file "$APP_FOLDER/$APP_FILE" \
       --arg icon "$APP_FOLDER/Icon" --arg version "$version" --arg hide "$APP_HIDE_TITLE" '
       {appId: $id, appName: $name, appFile: $file, appIcon: $icon,
        appVersion: $version, appHideTitle: ($hide == "true")} as $new |
       if ([.apps[] | select(.appId == $id)] | length) > 0
       then .apps |= map(if .appId == $id then $new else . end)
       else .apps += [$new] end' "$REGISTRY" > "$REGISTRY.new"
}

unregister() {
    jq --arg id "$APP_ID" '.apps |= map(select(.appId != $id))' "$REGISTRY" > "$REGISTRY.new"
}

swap_registry() {                 # never replace it with something broken
    jq -e '.apps | type == "array"' "$REGISTRY.new" > /dev/null && mv "$REGISTRY.new" "$REGISTRY"
}

main() {
    echo "install=$APP_NAME" > "$LOG" || exit 1
    case "$APP_FOLDER" in ''|*[!A-Za-z0-9]*) echo 'result=bad_folder_name' >> "$LOG"; exit 1 ;; esac
    [ "$(uname -s)" = QNX ] || { echo 'result=requires_qnx' >> "$LOG"; exit 1; }
    version=$(cat "$here/app/version.txt" 2>/dev/null); version=${version:-1.0}

    start_screen
    show "DEV $APP_NAME v$version - Developed by $APP_AUTHOR"
    progress 5
    show 'Checking...'
    grep -q CUSTOM_APPS_LOADER "$ROOT/fs/mp/etc/installed_mods.txt" 2>/dev/null ||
        finish error 'Custom Apps Loader is not installed.'
    for tool in jq cmp remount_rw.sh remount_ro.sh; do
        command -v "$tool" > /dev/null 2>&1 || finish error "FMods Tools: $tool is missing."
    done
    jq -e '.apps | type == "array"' "$REGISTRY" > /dev/null 2>&1 ||
        finish error 'The Custom Apps list cannot be read.'
    if [ ! -f "$here/uninstall" ]; then
        for f in app/"$APP_FILE" app/Btn.qml app/Letters.qml app/PadView.qml app/Icon_active.png \
                 app/Icon_activepressed.png files/moonlight files/clip.h264 files/boot.sh; do
            [ -s "$here/$f" ] || finish error "The drive is incomplete: $f"
        done
        # Free space is not asked: QNX's df prints no heading without -P, and here
        # it may answer for Ford's read-only image, which is always full (first car
        # run: "Free space unknown"). Every copy is compared instead.
    fi

    trap 'finish error "Interrupted."' HUP INT TERM
    progress 15
    show 'Stopping the old version...'
    stop_service
    if [ ! -f "$here/uninstall" ]; then
        # Big copies first: they are not on the system partition. The pairing in
        # $DATA/data stays. Never write over a program: copy, then swap.
        progress 25
        show 'Copying the program...'
        mkdir -p "$DATA/data" && copy "$here/files/moonlight" "$DATA/moonlight.new" &&
            chmod 755 "$DATA/moonlight.new" && chmod 700 "$DATA/data" &&
            mv -f "$DATA/moonlight.new" "$DATA/moonlight" &&
            copy "$here/files/clip.h264" "$DATA/clip.h264" ||
            finish error 'The program was not copied. Try another USB drive.'
        take_pairing || finish error 'The pairing on the drive could not be copied.'
    fi
    progress 45
    show 'Opening the system partition...'
    opened=yes
    remount_rw.sh || finish error 'The system partition could not be opened.'

    if [ -f "$here/uninstall" ]; then
        unregister && swap_registry || finish error 'The Custom Apps list was not changed.'
        rm -f "$BOOT"
        rm -rf "$APP_DIR" "$DATA"
        finish ok "$APP_NAME removed."
    fi

    progress 60
    show 'Copying the app...'
    df -kP >> "$LOG" 2>&1             # for the next reader only; decides nothing
    rm -rf "$APP_DIR.new"             # complete beside the old one, then swapped
    mkdir -p "$APP_DIR.new" || finish error 'The app folder was not created.'
    for f in "$here/app/"*; do
        copy "$f" "$APP_DIR.new/${f##*/}" || finish error "Not copied: ${f##*/}. Is the car's storage full?"
    done
    mkdir -p "${BOOT%/*}" && copy "$here/files/boot.sh" "$BOOT.new" && chmod 755 "$BOOT.new" &&
        mv -f "$BOOT.new" "$BOOT" || finish error 'The boot script was not copied.'
    rm -rf "$APP_DIR"
    mv "$APP_DIR.new" "$APP_DIR" || finish error 'The app was not put in place.'
    progress 70
    show 'Adding the app to Custom Apps...'
    register && swap_registry || finish error 'The Custom Apps list was not changed.'
    progress 90
    if [ -d "$here/pair" ]; then
        if wipe_pairing; then echo 'pairing=moved_to_car' >> "$LOG"
        else echo 'pairing=still_on_drive' >> "$LOG"; fi
    fi
    finish ok "$APP_NAME installed."
}

# One line, read before the drive can be pulled.
main; exit
