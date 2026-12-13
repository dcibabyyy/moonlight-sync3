#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# The car binary on a real QNX 6.5.0 kernel (QEMU, Cortex-A15). The car's own
# libraries are stand-ins; the kernel, libc, network stack and threads are real.
# Needs the qnx65-armv7-toolchain repository in $TC.
set -euo pipefail
cd "$(dirname "$0")/../.."
TC=${TC:-/work/tc} DL=${DL:-/work/dl} OUT=${OUT:-/work/build/qnx}
Q=$TC/tests/qemu
W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT
cp "$Q/startup-virt" "$Q/libstartup.a" "$Q/devc-serdebug" "$W/"
cat > "$W/test.build" <<'B'
[linker="(40;1;)qcc -bootstrap -nostdlib -Wl,--no-keep-memory -Vgcc_ntoarmv7%(m!=3,%(m!=6,%(e==0, -EL%)%(e==1, -EB%)%)%)%(h!=0, -Wl,-Ttext -Wl,0x%t%)%(d!=0, -Wl,-Tdata -Wl,0x%d%) -o%o %i %[M -L%^i -Wl,-uinit_%n -lmod_%n%] /w/libstartup.a -L/opt/qnx650/target/qnx6/armle-v7/lib -L/opt/qnx650/target/qnx6/armle-v7/usr/lib -llzo -lucl -ldrvr"]
[linker="(40;2;)cp %i %o"]
[image=0x40200000]
[virtual=armle-v7,raw] .bootstrap = {
    startup-virt -v -S
    PATH=:/proc/boot LD_LIBRARY_PATH=:/proc/boot procnto-smp -vvv
}
[+script] .script = {
    procmgr_symlink ../../proc/boot/libc.so.3 /usr/lib/ldqnx.so.2
    procmgr_symlink ../../proc/boot/ksh /bin/sh
    devc-serdebug -e -F -S
    waitfor /dev/ser1 4
    reopen /dev/ser1
    snoop
    random -t
    slogger
    io-pkt-v4 -ptcpip
    waitfor /dev/socket 10
    sloginfo
    pidin ar
    ifconfig lo0 127.0.0.1
    display_msg "GO-NET"
    unit
    ML_CLIP=/proc/boot/clip.h264 ML_DRIVE=/dev/shmem moonlight /dev/shmem /dev/shmem &
    probe 2 /state?front=1 /add?home=127.0.0.1 2 /pair?i=0 2 /check?what=sound 6 /state?front=1 /check?what=video 3 /state?front=1 3 /state?front=1 4 /state?front=1 /report 1 /state?front=1
    display_msg "GO-END"
}
[type=link] /usr/lib/ldqnx.so.2=/proc/boot/libc.so.3
[perms=+r,+x]
libc.so.3
libm.so.2
libsocket.so.3
libz.so.2
libdce.so.1
libmemmgr.so.1
libscreen.so.1
libasound.so.2
procnto-smp
devc-serdebug
io-pkt-v4
slogger
sloginfo
pidin
ifconfig
random
ksh
unit
snoop
probe
moonlight
clip.h264
B
docker run --rm --network none -v "$PWD:/src:ro" -v "$DL:/dl:ro" -v "$OUT:/o:ro" -v "$W:/w" -w /src \
    "${ML_QNX_IMAGE:-qnx65-armv7-toolchain:8.5}" sh tests/qnx/build-in-container.sh > "$W/build.log" 2>&1 ||
    { tail -20 "$W/build.log"; exit 1; }
mkdir "$W/fat"
mv "$W/ifs.bin" "$W/fat/"
LOG=${LOG:-$W/qemu.log}
(   printf '\n'; sleep 4
    printf 'virtio scan\n'; sleep 2
    printf 'fatload virtio 0:1 0x40200000 ifs.bin\n'; sleep 4
    printf 'go 0x40200000\n'
    for _ in $(seq 120); do sleep 1; grep -q 'GO-END' "$LOG" && break; done ) |
    timeout 180 qemu-system-arm -M virt -m 512 -smp 2 -cpu cortex-a15 -bios "$Q/u-boot.bin" \
    -drive file=fat:rw:"$W/fat",format=raw,media=disk -display none -serial stdio > "$LOG" 2>&1 || true
sed -n '/fatload/,$p' "$LOG" | tr -d '\r' | tail -${TAIL:-90}
grep -q GO-END "$LOG" && grep -q 'unit: ok' "$LOG" && ! grep -q 'ABUSE\|terminated SIG' "$LOG" &&
    grep -q '24[01] of 24[01] pictures' "$LOG" && echo "qnx: ok" || { echo "qnx: FAILED"; exit 1; }
