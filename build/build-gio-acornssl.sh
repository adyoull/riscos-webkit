#!/bin/sh -e
# gio-acornssl (GIO's TLS on RISC OS's AcornSSL module) as a static
# library in the sysroot: $P/lib/libgio-acornssl.a, $P/include/gio-acornssl.h.
#
#   build/build-gio-acornssl.sh
#
# Its test on Linux (with a stand-in for AcornSSL) is
# tests/host/gio-acornssl/run.sh.
cd "$(dirname "$0")/.."
. build/env.sh
export PKG_CONFIG=$HERE/tools/arm-riscos-gnueabihf-pkg-config
O=$WORK/gio-acornssl
rm -rf "$O" && mkdir -p "$O"
CFLAGS="$RO_CFLAGS -Wall -Wextra -Wno-unused-parameter -isystem $UL_INC $($PKG_CONFIG --cflags gio-2.0) -fmacro-prefix-map=$HERE/="
# TLS itself is Mbed TLS inside the program (tls-mbed.c; the library is
# build/build-webrtc-deps.sh mbedtls), with the AcornSSL module kept as
# the other choice (MiniBrowser$TLS acornssl).
[ -f "$P/lib/libmbedtls.a" ] || { echo "run build/build-webrtc-deps.sh mbedtls first" >&2; exit 1; }
for f in gio-acornssl acornssl-swi tls-mbed; do
  arm-riscos-gnueabihf-gcc $CFLAGS -DGIO_TLS_MBED -I$P/include -c gio-acornssl/$f.c -o "$O/$f.o"
done
rm -f "$P/lib/libgio-acornssl.a"
arm-riscos-gnueabihf-ar rcs "$P/lib/libgio-acornssl.a" "$O"/*.o
cp gio-acornssl/gio-acornssl.h "$P/include/"
echo "$P/lib/libgio-acornssl.a"
