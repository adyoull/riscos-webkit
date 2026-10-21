#!/bin/sh -e
# ICU for RISC OS: a host build (for ICU's own tools), then the cross
# build: static libraries, data linked in, into $SYSROOT.
cd "$(dirname "$0")/.."
. build/env.sh
J=${JOBS:-$(nproc)}
S=$WORK/icu
rm -rf "$S"; mkdir -p "$S"
tar xzf "$DL/$ICU_TARBALL" -C "$S"
patch -d "$S/icu" -p1 < patches/icu-$ICU_VERSION-riscos.diff
mkdir -p "$S/host" "$S/riscos"
(cd "$S/host" && ../icu/source/configure --disable-tests --disable-samples --disable-extras >/dev/null && make -j$J >/dev/null)
cd "$S/riscos"
CC=arm-riscos-gnueabihf-gcc CXX=arm-riscos-gnueabihf-g++ \
AR=arm-riscos-gnueabihf-ar RANLIB=arm-riscos-gnueabihf-ranlib \
CFLAGS="$RO_CFLAGS" CXXFLAGS="$RO_CFLAGS" CPPFLAGS="-isystem $UL_INC" \
LDFLAGS="-static -L$UL_LIB" \
../icu/source/configure --host=arm-riscos-gnueabihf --build=x86_64-pc-linux-gnu \
  --prefix="$SYSROOT" --with-cross-build="$S/host" \
  --enable-static --disable-shared --disable-dyload --disable-tools \
  --disable-tests --disable-samples --disable-extras --disable-layoutex \
  --with-data-packaging=static >/dev/null
make -j$J >/dev/null
# 'make install' stops at the end on a LICENSE file missing from the
# orig tarball, after the libraries, headers and .pc files are in place.
make install >/dev/null 2>&1 || true
for l in icudata icui18n icuuc; do [ -f "$SYSROOT/lib/lib$l.a" ] || { echo "ICU: no lib$l.a" >&2; exit 1; }; done
# Static programs have no dynamic loader: an empty libdl.a satisfies -ldl.
arm-riscos-gnueabihf-ar rcs "$SYSROOT/lib/libdl.a"
echo "ICU $ICU_VERSION installed in $SYSROOT"
