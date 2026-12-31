#!/bin/sh -e
# Copyright (C) 2026 Andrew Youll. BSD-2-Clause: see LICENSE.
# WebRTC's libraries for RISC OS, static, into the merged sysroot:
# Mbed TLS (the DTLS and the certificates; no OpenSSL), and libdatachannel
# with its own copies of libjuice (ICE), usrsctp (data channels) and
# libSRTP (media encryption, on Mbed TLS's crypto).
#
#   build/build-webrtc-deps.sh [mbedtls|datachannel ...]   (default: all)
#
# Sources: git checkouts at the tags in build/sources.conf, fetched by
# build/fetch-sources.sh into $DL/git.
cd "$(dirname "$0")/.."
. build/env.sh
J=${JOBS:-$(nproc)}
D=$WORK/rtc
mkdir -p "$D"
export PKG_CONFIG=$HERE/tools/arm-riscos-gnueabihf-pkg-config
CPPFLAGS_RO="-isystem $UL_INC -I$P/include -fmacro-prefix-map=$D=rtc"
LDFLAGS_RO="-static -L$UL_LIB -L$P/lib"
GC="-ffunction-sections -fdata-sections"

# A clean copy of checkout $1 in $D, with patches/$1-riscos.diff applied
copy () {
  rm -rf "$D/$1"
  cp -a "$DL/git/$1" "$D/$1"
  rm -rf "$D/$1/.git"
  if [ -f "patches/$1-riscos.diff" ]; then patch -d "$D/$1" -p1 < "patches/$1-riscos.diff" >&2; fi
  echo "$D/$1"
}

cmake_build () {   # dir, cmake options...
  dir=$1; shift
  (cd "$dir" &&
   cmake -G Ninja -S . -B _build \
     -DCMAKE_TOOLCHAIN_FILE="$HERE/tools/riscos-webkit.cmake" -DRCD_DIR="$RCD_DIR" -DRISCOS_TOOLCHAIN="$TC" \
     -DRISCOS_DEVKIT="$P" -DCMAKE_FIND_ROOT_PATH="$SYSROOT;$P" \
     -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=$PREFIX \
     -DCMAKE_C_FLAGS="$RO_CFLAGS $GC $CPPFLAGS_RO" -DCMAKE_CXX_FLAGS="$RO_CFLAGS $GC $CPPFLAGS_RO" \
     -DCMAKE_EXE_LINKER_FLAGS="$LDFLAGS_RO" "$@" > cmake.out 2>&1 || { tail -40 cmake.out; exit 1; }
   ninja -C _build -j$J > ninja.out 2>&1 || { grep -E -A5 "error|FAILED" ninja.out | head -60; exit 1; }
   DESTDIR="$SYSROOT" ninja -C _build install > install.out 2>&1 || { tail -20 install.out; exit 1; })
}

b_mbedtls () {
  d=$(copy mbedtls)
  c="python3 $d/scripts/config.py -f $d/include/mbedtls/mbedtls_config.h"
  # DTLS-SRTP for WebRTC's media keys; threads (libdatachannel's are
  # UnixLib pthreads); no platform entropy, sockets or timing for RISC OS:
  # entropy is CryptRandom (build/rtc/mbedtls-riscos.c), sockets
  # and timers are libdatachannel's own.
  # GCM with 8-bit tables: the browser's TLS is Mbed TLS too
  # (gio-acornssl/tls-mbed.c), a Pi 4 has no AES or polynomial-multiply
  # instructions in 32-bit mode worth the name, and servers that prefer
  # AES-GCM (the BBC's) made decrypting the largest cost of a download.
  $c set MBEDTLS_GCM_LARGE_TABLE
  $c set MBEDTLS_SSL_DTLS_SRTP
  $c set MBEDTLS_THREADING_C
  $c set MBEDTLS_THREADING_PTHREAD
  $c set MBEDTLS_NO_PLATFORM_ENTROPY
  $c set MBEDTLS_ENTROPY_HARDWARE_ALT
  $c set MBEDTLS_PLATFORM_MS_TIME_ALT
  # (the self-tests' counters are shared: handshakes on several cores
  # would pass one memory line to and fro for every multiplication)
  $c unset MBEDTLS_SELF_TEST
  $c unset MBEDTLS_NET_C
  $c unset MBEDTLS_TIMING_C
  $c unset MBEDTLS_PSA_ITS_FILE_C
  $c unset MBEDTLS_PSA_CRYPTO_STORAGE_C
  cmake_build "$d" -DENABLE_PROGRAMS=OFF -DENABLE_TESTING=OFF -DUSE_SHARED_MBEDTLS_LIBRARY=OFF \
    -DUSE_STATIC_MBEDTLS_LIBRARY=ON -DMBEDTLS_FATAL_WARNINGS=OFF
  arm-riscos-gnueabihf-gcc $RO_CFLAGS $GC $CPPFLAGS_RO -c build/rtc/mbedtls-riscos.c -o "$D/mbedtls-riscos.o"
  arm-riscos-gnueabihf-ar rs "$P/lib/libmbedcrypto.a" "$D/mbedtls-riscos.o"
}

b_datachannel () {
  d=$(copy libdatachannel)
  # Only the static libraries (the shared ones don't link on RISC OS),
  # installed by hand: libdatachannel's install rule wants both.
  # -DHAVE_SCONN_LEN: usrsctp finds sa_len in UnixLib's sockaddr and builds
  # its sockaddr_conn with sconn_len; libdatachannel must see the same
  # struct (or binding the SCTP socket fails, EAFNOSUPPORT).
  # installed by hand: libdatachannel's install rule wants both.
  (cd "$d" &&
   cmake -G Ninja -S . -B _build \
     -DCMAKE_TOOLCHAIN_FILE="$HERE/tools/riscos-webkit.cmake" -DRCD_DIR="$RCD_DIR" -DRISCOS_TOOLCHAIN="$TC" \
     -DRISCOS_DEVKIT="$P" -DCMAKE_FIND_ROOT_PATH="$SYSROOT;$P" \
     -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=$PREFIX \
     -DCMAKE_C_FLAGS="$RO_CFLAGS $GC $CPPFLAGS_RO" -DCMAKE_CXX_FLAGS="$RO_CFLAGS $GC $CPPFLAGS_RO -DHAVE_SCONN_LEN" \
     -DUSE_MBEDTLS=ON -DBUILD_SHARED_LIBS=OFF -DNO_WEBSOCKET=ON -DNO_EXAMPLES=ON -DNO_TESTS=ON \
     -Dhave_sys_queue_h=0 -DMbedTLS_ROOT="$P" > cmake.out 2>&1 || { tail -40 cmake.out; exit 1; }
   ninja -C _build -j$J datachannel-static > ninja.out 2>&1 || { grep -E -A5 "error|FAILED" ninja.out | head -60; exit 1; })
  cp "$d/_build/libdatachannel-static.a" "$P/lib/libdatachannel.a"
  cp "$d/_build/deps/libjuice/libjuice-static.a" "$P/lib/libjuice.a"
  cp "$d/_build/deps/usrsctp/usrsctplib/libusrsctp.a" "$d/_build/deps/libsrtp/libsrtp2.a" "$P/lib/"
  # Headers in a folder of their own (WebKit adds only this one)
  rm -rf "$P/include/rtc" "$P/include/libdatachannel"; mkdir -p "$P/include/libdatachannel"
  cp -a "$d/include/rtc" "$P/include/libdatachannel/rtc"
}

for n in ${@:-mbedtls datachannel}; do echo "== $n"; b_$n; done
