#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Inside the toolchain container: the checks and the stand-ins for QNX, then a
# bootable image with the real car binary in it.
set -eu
CC=arm-unknown-nto-qnx6.5.0eabi-gcc
T=/opt/qnx650/target/qnx6/armle-v7
F="-std=gnu11 -O1 -march=armv7-a -mfpu=neon -mfloat-abi=softfp -D_QNX_SOURCE -fno-strict-aliasing -include tools/qnx/compat.h -w"
I="-Isrc -Ithird_party/ti-xdais -I/dl/moonlight-common-c/src -I/dl/moonlight-common-c/nanors -I/dl/moonlight-common-c/nanors/deps/obl -I/dl/mbedtls-3.6.8/include"
$CC $F $I -DROUNDS=3000 -DUSE_MBEDTLS -DML_VERSION='"test"' tests/unit.c src/pad.c src/host.c src/httpc.c \
    src/identity.c src/pair_crypto.c src/copy_neon.c src/util.c -o /w/unit /o/libml.a /o/libmbed.a \
    /o/libexpat.a -lsocket -lm
$CC $F tests/qnx/snoop.c -o /w/snoop
$CC $F tests/qnx/probe.c -o /w/probe -lsocket
$CC $F $I -fPIC -shared -DFAKE_PATTERN tests/fake/dce.c -o /w/libdce.so.1
$CC $F $I -fPIC -shared -DFAKE_PATTERN tests/fake/screen.c -o /w/libscreen.so.1
$CC $F $I -fPIC -shared tests/fake/asound.c -o /w/libasound.so.2
cp /w/libdce.so.1 /w/libmemmgr.so.1
cp /o/moonlight tests/fixtures/clip.h264 /w/
cp $T/lib/libc.so.3 $T/lib/libm.so.2 $T/boot/sys/procnto-smp $T/sbin/io-pkt-v4 $T/sbin/ifconfig $T/bin/pidin $T/bin/sloginfo \
   $T/usr/sbin/random $T/bin/ksh $T/lib/libsocket.so.3 /w/
find $T -name 'libz.so.2' -exec cp {} /w/ \;
cd /w
find $T -name slogger -exec cp {} /w/ \;
arm-unknown-nto-qnx6.5.0eabi-readelf -d io-pkt-v4 | grep NEEDED >&2
MKIFS_PATH=/w:$T/boot/sys:$T/bin:$T/lib:$T/usr/lib mkifs test.build ifs.bin
