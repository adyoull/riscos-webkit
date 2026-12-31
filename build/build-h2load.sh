#!/bin/sh -e
# Copyright (C) 2026 Andrew Youll. BSD-2-Clause: see LICENSE.
# H2Load for RISC OS (tests/pi/h2load.c): build-h2load.sh [WHERE]
cd "$(dirname "$0")/.."
. build/env.sh
export PKG_CONFIG=$HERE/tools/arm-riscos-gnueabihf-pkg-config
O=${1:-$WORK/h2load}; mkdir -p "$O"
for f in tests/pi/h2load gio-acornssl/gio-acornssl gio-acornssl/acornssl-swi; do
  arm-riscos-gnueabihf-gcc $RO_CFLAGS -mthumb -O2 -Wall -DGIO_TLS_MBED -isystem $UL_INC -I$P/include -Igio-acornssl $($PKG_CONFIG --cflags libsoup-3.0 gio-2.0) -c $f.c -o "$O/$(basename $f).o"
done
arm-riscos-gnueabihf-g++ "$O"/*.o -o "$O/H2Load.elf" -static -L$UL_LIB -L$P/lib \
  -lmbedtls -lmbedx509 -lmbedcrypto $($PKG_CONFIG --static --libs libsoup-3.0 gio-2.0) -lm -lpthread
arm-riscos-gnueabihf-strip "$O/H2Load.elf"
"$UNIXLIB_WEB/tools/elf2aif/elf2aif" -e "$O/H2Load.elf" "$O/H2Load,ff8" > /dev/null
ls -l "$O/H2Load,ff8"
