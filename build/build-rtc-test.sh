#!/bin/sh -e
# Copyright (C) 2026 Andrew Youll. BSD-2-Clause: see LICENSE.
# tests/rtc/dctest.cpp for RISC OS (after build/build-webrtc-deps.sh):
# build/work/rtc/test/dctest,e1f
cd "$(dirname "$0")/.."
. build/env.sh
mkdir -p "$WORK/rtc/test"
arm-riscos-gnueabihf-g++ -std=gnu++17 $RO_CFLAGS -isystem $UL_INC -I$P/include/libdatachannel -DRTC_STATIC \
  tests/rtc/dctest.cpp -o "$WORK/rtc/test/dctest,e1f" -static -L$UL_LIB -L$P/lib \
  -ldatachannel -ljuice -lusrsctp -lsrtp2 -lmbedtls -lmbedx509 -lmbedcrypto
