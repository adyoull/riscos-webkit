#!/bin/sh -e
# Copyright (C) 2026 Andrew Youll. BSD-2-Clause: see LICENSE.
# NetTest for the Pi (tests/pi/nettest.c): a plain RISC OS program
cd "$(dirname "$0")/.."
. build/env.sh
O=$WORK/pi-tests; mkdir -p "$O"
arm-riscos-gnueabihf-gcc $RO_CFLAGS -mthumb -Wall -isystem $UL_INC -I$P/include -Igio-acornssl \
  tests/pi/nettest.c gio-acornssl/acornssl-swi.c gio-acornssl/tls-mbed.c -o "$O/NetTest" -static \
  -L$UL_LIB -L$P/lib -lmbedtls -lmbedx509 -lmbedcrypto -lsqlite3 -lm -lpthread
# TLSSpeed: Mbed TLS's calculations alone (tests/pi/tlsspeed.c)
arm-riscos-gnueabihf-gcc $RO_CFLAGS -mthumb -O2 -Wall -isystem $UL_INC -I$P/include tests/pi/tlsspeed.c -o "$O/TLSSpeed.elf" -static \
  -L$UL_LIB -L$P/lib -lmbedtls -lmbedx509 -lmbedcrypto -lpthread
arm-riscos-gnueabihf-strip "$O/TLSSpeed.elf"
"$UNIXLIB_WEB/tools/elf2aif/elf2aif" -e "$O/TLSSpeed.elf" "$O/TLSSpeed,ff8" > /dev/null
# The application: the program stripped, as an Absolute (AIF)
ELF2AIF=$UNIXLIB_WEB/tools/elf2aif/elf2aif
[ -x "$ELF2AIF" ] || make -C "$UNIXLIB_WEB/tools/elf2aif" >/dev/null
A="$O/!NetTest"; rm -rf "$A"; mkdir -p "$A"
cp tests/pi/app/* "$A/"
arm-riscos-gnueabihf-strip -o "$O/NetTest.stripped" "$O/NetTest"
"$ELF2AIF" -e "$O/NetTest.stripped" "$A/NetTest,ff8" > /dev/null
rm -f "$O/NetTest.zip"
python3 "$RCD_DIR/package/rozip.py" "$O/NetTest.zip" -C "$O" "!NetTest"
ls -l "$O/NetTest.zip"
