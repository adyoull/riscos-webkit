#!/bin/sh -e
# Copyright (C) 2026 Andrew Youll. BSD-2-Clause: see LICENSE.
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
  --prefix="$PREFIX" --with-cross-build="$S/host" \
  --enable-static --disable-shared --disable-dyload --disable-tools \
  --disable-tests --disable-samples --disable-extras --disable-layoutex \
  --with-data-packaging=static >/dev/null
make -j$J >/dev/null
# 'make install' stops at the end on a LICENSE file missing from the
# orig tarball, after the libraries, headers and .pc files are in place.
make install DESTDIR="$SYSROOT" >/dev/null 2>&1 || true
for l in icudata icui18n icuuc; do [ -f "$P/lib/lib$l.a" ] || { echo "ICU: no lib$l.a" >&2; exit 1; }; done
# The browser loads ICU's data from a file into a dynamic area its tasks
# share (Tools/MiniBrowser/gtk/main.c), so it links ICU's stub data
# instead of the 30 MB libicudata.a, and ships the data file.
cp stubdata/stubdata.ao "$P/lib/icudata-stub.o"
cp data/out/tmp/icudt${ICU_VERSION%%.*}l.dat "$P/share/icudt${ICU_VERSION%%.*}l.dat"
# Static programs have no dynamic loader: an empty libdl.a satisfies -ldl
# (the GTK SDK has one too).
[ -f "$P/lib/libdl.a" ] || arm-riscos-gnueabihf-ar rcs "$P/lib/libdl.a"
# ICU is C++: a C program linking it statically needs the C++ runtime
# too, which ICU's .pc files don't say.
sed -i '/^Libs.private:/ s/$/ -lstdc++/' "$P/lib/pkgconfig/icu-uc.pc"
grep -q '^Libs.private:' "$P/lib/pkgconfig/icu-uc.pc" || echo 'Libs.private: -lstdc++' >> "$P/lib/pkgconfig/icu-uc.pc"
echo "ICU $ICU_VERSION installed in $P"
