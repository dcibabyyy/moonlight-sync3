#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# usage: installer-in-container.sh SHELL
SH=$1; fails=0
ok() { if eval "$2"; then echo "  ok   $1"; else echo "  FAIL $1"; fails=$((fails+1)); fi; }
R=/tmp/r; U=$R/fs/usb0; D=$R/fs/images/fmods_apps_data/Moonlight; RUN=$R/fs/tmpfs/moonlight
REG=$R/fs/mp/fordhmi/qml/hmicustomapps/apps.json; A=${REG%/*}/apps/Moonlight; BOOT=$R/fs/mp/scripts/fmods/Moonlight.sh
B=$R/fs/rwdata/dev; L=$U/Moonlight-install.log
fake() { printf '#!/bin/sh\n%s\n' "$2" > $B/$1; chmod +x $B/$1; }
setup() {
    rm -rf $R; mkdir -p $R/fs/{rwdata/dev,tmpfs,mp/etc,mp/fordhmi/qml/hmicustomapps/apps,images/fmods_apps_data} $U/SyncMyMod/files
    cp -r /src/app $U/SyncMyMod/; cp /src/packaging/autoinstall.sh $U/SyncMyMod/; cp /src/packaging/boot.sh $U/SyncMyMod/files/
    printf '#!/bin/sh\necho "run $*" >> %s/runs\nsleep ${LIFE:-100}\nexit 3\n' $R > $U/SyncMyMod/files/moonlight
    echo clip > $U/SyncMyMod/files/clip.h264
    echo CUSTOM_APPS_LOADER > $R/fs/mp/etc/installed_mods.txt
    echo '{"apps":[{"appId":null,"appName":null},{"appId":"com.other.app","appName":"Other"}]}' > $REG
    cp /src/tests/fake-jq $B/jq; chmod +x $B/jq
    fake uname 'echo QNX'; fake remount_rw.sh "echo rw >> $R/mounts"; fake remount_ro.sh "echo ro >> $R/mounts"
    fake pidin 'case "$1" in -p) tr "\0" " " < /proc/$2/cmdline ;; esac; exit 0'
    fake srcvirtutility "echo \$1 >> $R/source"
    # As QNX 6.5: no heading without -P, and Ford's image over the folder is full.
    fake df 'case "$1" in *P*) echo "Filesystem 1024-blocks Used Available Capacity Mounted" ;; esac; echo "ifs 1 1 0 100% /fs/mp/fordhmi"'
}
inst() { SYNC3_ROOT=$R SYNC3_PAUSE=0 $SH $U/SyncMyMod/autoinstall.sh > /tmp/out 2>&1; rc=$?; }
entries() { python3 -c "import json;a=json.load(open('$REG'))['apps'];print(len(a),[x.get('appVersion') for x in a if x.get('appId')=='com.moonlightsync3.app'])"; }
alive() { kill -0 $1 2>/dev/null; }
echo "== $SH"
setup; inst
ok 'fresh install' '[ $rc = 0 ] && [ "$(entries)" = "3 ['"'$(cat /src/app/version.txt)'"']" ] && [ -f $A/Main.qml ] && [ -x $BOOT ] && [ -x $D/moonlight ] && [ ! -e $D/disabled ]'
ok 'the partition is opened once and closed' '[ "$(tr "\n" " " < $R/mounts)" = "rw ro " ]'
# the service
SYNC3_ROOT=$R $SH $BOOT now & p=$!; sleep 3
ok 'the service runs with its folders' 'grep -q "run $D/data $RUN" $R/runs && alive $p'
SYNC3_ROOT=$R $SH $BOOT now; ok 'a second one does not start' '[ $(wc -l < $R/runs) = 1 ] && alive $p'
echo key > $D/data/key.pem; echo 9.9 > $U/SyncMyMod/app/version.txt; inst; sleep 1
ok 'an update stops it, keeps the pairing' '[ $rc = 0 ] && ! alive $p && [ "$(cat $D/data/key.pem)" = key ] && [ "$(entries)" = "3 ['"'9.9'"']" ] && [ ! -e $D/disabled ] && [ ! -e $RUN/supervisor.pid ]'
LIFE=1 SYNC3_ROOT=$R $SH $BOOT now & p=$!; sleep 1; touch $RUN/source-attached; sleep 15; n=$(wc -l < $R/runs)
ok "restarted after a crash, not in a frenzy ($n)" '[ $n -ge 3 ] && [ $n -le 5 ]'
ok 'the sound source was given back' 'grep -q detach $R/source && [ ! -e $RUN/source-attached ]'
ok 'the last crash is kept' 'grep -q "exit=3" $D/data/last-crash.log'
: > $U/Moonlight-disable; for i in $(seq 40); do alive $p || break; sleep 1; done
ok 'the drive switch stops it' '! alive $p && [ ! -e $RUN/supervisor.pid ]'
n=$(wc -l < $R/runs); SYNC3_ROOT=$R $SH $BOOT now; ok 'and keeps it off' '[ $(wc -l < $R/runs) = $n ]'
rm $U/Moonlight-disable
SYNC3_ROOT=$R $SH $BOOT now & p=$!; sleep 3; kill -TERM $p; sleep 1
ok 'TERM ends both' '! alive $p && ! pgrep -f "$D/moonlight" > /dev/null'
: > $U/SyncMyMod/uninstall; inst
ok 'uninstall leaves nothing of ours, everything of others' '[ $rc = 0 ] && [ "$(entries)" = "2 []" ] && [ ! -e $BOOT ] && [ ! -e $D ] && [ ! -e $A ]'
# a pairing made on the PC
paired() { mkdir $U/SyncMyMod/pair; for f in client.pem key.pem hosts.txt pc-1-2.pem; do echo "secret $f" > $U/SyncMyMod/pair/$f; done; }
setup; paired; mkdir -p $D/data; echo old > $D/data/key.pem; echo mine > $D/data/settings.txt; inst
ok 'a pairing moves from the drive to the car' '[ $rc = 0 ] && [ ! -e $U/SyncMyMod/pair ] && [ "$(cat $D/data/key.pem)" = "secret key.pem" ] && [ "$(cat $D/data/pc-1-2.pem)" = "secret pc-1-2.pem" ] && [ "$(cat $D/data/settings.txt)" = mine ] && [ "$(stat -c %a $D/data/key.pem)" = 600 ] && [ -z "$(ls $D/data | grep new)" ]'
ok 'and is not in the log' 'grep -q pairing=moved_to_car $L && ! grep -q secret $L'
inst; ok 'the emptied drive installs again, pairing kept' '[ $rc = 0 ] && [ "$(cat $D/data/key.pem)" = "secret key.pem" ]'
setup; paired; rm $U/SyncMyMod/pair/key.pem; inst; ok 'half a pairing is refused' '[ $rc = 1 ] && [ ! -e $R/mounts ] && [ ! -e $D/data/client.pem ] && [ -e $U/SyncMyMod/pair/client.pem ]'
setup; paired; fake remount_rw.sh 'exit 1'; inst; ok 'a failed install keeps it on the drive' '[ $rc = 1 ] && [ -s $U/SyncMyMod/pair/key.pem ]'
setup; paired; fake dd 'exit 1'; inst; ok 'removed even when it cannot be written over' '[ $rc = 0 ] && [ ! -e $U/SyncMyMod/pair ]'
# what can go wrong
setup; echo broken > $REG; inst; ok 'a broken list is refused and untouched' '[ $rc = 1 ] && [ "$(cat $REG)" = broken ] && [ ! -e $R/mounts ]'
setup; fake df 'exit 1'; inst; ok 'no df at all: installs' '[ $rc = 0 ] && [ -f $A/Main.qml ]'
setup; mkdir -p $A; echo old > $A/Main.qml
fake cp 'case "$2" in */Moonlight.new/Main.qml) head -c 4096 "$1" > "$2"; exit 1 ;; esac; exec /bin/cp "$@"'
inst; ok 'storage full halfway: the old app stays, partition closed' '[ $rc = 1 ] && [ "$(cat $A/Main.qml)" = old ] && [ ! -e $A.new ] && [ "$(entries)" = "2 []" ] && [ "$(tr "\n" " " < $R/mounts)" = "rw ro " ] && grep -q "storage full" $L'
for f in files/moonlight files/clip.h264 files/boot.sh app/Letters.qml app/Icon_active.png; do
    setup; : > $U/SyncMyMod/$f; inst; ok "incomplete drive: $f" '[ $rc = 1 ] && [ ! -e $R/mounts ] && [ ! -e $D ]'; done
setup; rm $R/fs/mp/etc/installed_mods.txt; inst; ok 'no Custom Apps Loader' '[ $rc = 1 ] && [ ! -e $R/mounts ]'
setup; fake remount_rw.sh 'exit 1'; inst; ok 'cannot open: still closed' '[ $rc = 1 ] && [ "$(cat $R/mounts)" = ro ] && [ ! -e $D/disabled ]'
setup; fake remount_ro.sh 'exit 1'; inst; ok 'cannot close: said' '[ $rc = 1 ] && grep -q "result=error" $L'
setup; fake remount_rw.sh "echo rw >> $R/mounts; sleep 3"
SYNC3_ROOT=$R SYNC3_PAUSE=0 $SH $U/SyncMyMod/autoinstall.sh > /tmp/out 2>&1 & p=$!; sleep 2; kill -TERM $p; wait $p; rc=$?
ok 'interrupted: closed, and the old one not left off' '[ $rc = 1 ] && [ "$(tail -1 $R/mounts)" = ro ] && [ ! -e $D/disabled ]'
fake remount_rw.sh "echo rw >> $R/mounts"; inst; ok 'the same drive repairs it' '[ $rc = 0 ] && [ -x $BOOT ]'
setup; fake instutility "trap 'echo term > $R/sig' TERM; pwd > $R/cwd; sleep 30 & wait"
( sleep 6; mv $U $R/pulled ) &
inst; ok 'the screen restarts SYNC once the drive has left' '[ $rc = 0 ] && [ "$(cat $R/fs/tmpfs/status)" = REBOOT ] && [ "$(cat $R/cwd)" = / ]'
pkill -f instutility
setup; fake uname 'echo Linux'; inst; ok 'refuses anything but QNX' '[ $rc = 1 ] && [ ! -e $D ]'
echo "fails=$fails"; [ $fails = 0 ]
