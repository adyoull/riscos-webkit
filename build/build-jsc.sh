#!/bin/sh -e
# Copyright (C) 2026 Andrew Youll. BSD-2-Clause: see LICENSE.
# JavaScriptCore alone (WebKit's JSCOnly port), static, with the system
# malloc, no WebAssembly: the jsc shell as an ELF in $WORK/jsc-build/bin/jsc
# and an AIF in $WORK/jsc,ff8. Interpreter only (CLoop) by default; JIT=1
# builds it as Thumb-2 with the JIT (baseline and DFG) instead, in
# $WORK/jsc-jit-build, giving $WORK/jsc-jit,ff8.
# Needs build/build-icu.sh first.
cd "$(dirname "$0")/.."
. build/env.sh
S=$WORK/webkit
if [ "${JIT:-0}" = 1 ]; then
  B=$WORK/jsc-jit-build OUT=jsc-jit
  ENGINE="-DENABLE_JIT=ON -DENABLE_C_LOOP=OFF -DENABLE_DFG_JIT=ON -DENABLE_FTL_JIT=OFF"
  THUMB="-mthumb -mrestrict-it"   # Thumb-2 only; one-instruction IT blocks (see build-webkit.sh)
else
  B=$WORK/jsc-build OUT=jsc
  ENGINE="-DENABLE_JIT=OFF -DENABLE_C_LOOP=ON -DENABLE_DFG_JIT=OFF -DENABLE_FTL_JIT=OFF"
  THUMB=
fi
[ -f "$P/lib/libicuuc.a" ] || { echo "run build/build-icu.sh first" >&2; exit 1; }
if [ ! -d "$S/webkitgtk-$WEBKIT_VERSION" ]; then
  mkdir -p "$S"
  tar xJf "$DL/$WEBKIT_TARBALL" -C "$S"
  patch -d "$S/webkitgtk-$WEBKIT_VERSION" -p1 < patches/webkitgtk-$WEBKIT_VERSION-riscos.diff
fi
SRC=$S/webkitgtk-$WEBKIT_VERSION
# No build-machine paths in the program (assertion messages use __FILE__).
MAP="-fmacro-prefix-map=$SRC=webkit-$WEBKIT_VERSION -fmacro-prefix-map=$B=build -ffile-prefix-map=$SRC=webkit-$WEBKIT_VERSION -ffile-prefix-map=$B=build"
mkdir -p "$B"
cmake -G Ninja -S "$SRC" -B "$B" \
  -DCMAKE_TOOLCHAIN_FILE="$RCD_DIR/cmake/riscos.cmake" -DRISCOS_TOOLCHAIN="$TC" -DRISCOS_DEVKIT="$P" \
  -DCMAKE_BUILD_TYPE=Release -DPORT=JSCOnly -DENABLE_STATIC_JSC=ON \
  $ENGINE \
  -DENABLE_WEBASSEMBLY=OFF -DENABLE_SAMPLING_PROFILER=OFF -DUSE_SYSTEM_MALLOC=ON \
  -DENABLE_API_TESTS=OFF -DDEVELOPER_MODE=OFF -DENABLE_REMOTE_INSPECTOR=OFF \
  -DENABLE_RESOURCE_USAGE=OFF -DENABLE_DISASSEMBLER=OFF \
  -DCMAKE_C_FLAGS="$THUMB -isystem $UL_INC $MAP" -DCMAKE_CXX_FLAGS="$THUMB -isystem $UL_INC $MAP" \
  -DCMAKE_EXE_LINKER_FLAGS="-L$UL_LIB -L$P/lib" \
  -DCMAKE_CXX_STANDARD_LIBRARIES="$P/lib/libicudata.a" >/dev/null
ninja -C "$B" jsc
# Linked with riscos-unixlib-web's library, not the toolchain's.
arm-riscos-gnueabihf-nm "$B/bin/jsc" | grep -q " T __unixlib_commit_range" || \
arm-riscos-gnueabihf-nm "$B/bin/jsc" | grep -q " T mkdtemp" || { echo "jsc isn't linked with riscos-unixlib-web" >&2; exit 1; }
arm-riscos-gnueabihf-strip -o "$WORK/$OUT.elf" "$B/bin/jsc"
if strings -a "$WORK/$OUT.elf" | grep -F -q -e "$SRC" -e "$B" -e "$HERE"; then
  echo "jsc contains build paths:" >&2
  strings -a "$WORK/$OUT.elf" | grep -F -e "$SRC" -e "$B" -e "$HERE" | sort -u | head >&2
  exit 1
fi
# riscos-unixlib's elf2aif has the large-image fix (jsc is over 40 MB).
ELF2AIF=${ELF2AIF:-$UNIXLIB_WEB/tools/elf2aif/elf2aif}
[ -x "$ELF2AIF" ] || make -C "$UNIXLIB_WEB/tools/elf2aif" >/dev/null
"$ELF2AIF" -e "$WORK/$OUT.elf" "$WORK/$OUT,ff8" >/dev/null
ls -l "$WORK/$OUT,ff8"
# jscload: on RISC OS on Linux, NativeSupport patches a program FileSwitch
# starts as if it were ARM code, which corrupts Thumb-2 code (4,672 sites
# in jsc 2.52 under NativeSupport 0.49: scattered crashes). jscload reads
# the image named by <JSC$Image> and enters it, as Strada's loader does:
#   *Set JSC$Image <path>.jsc-jit   then   *<path>.jscload <jsc arguments>
L=tests/riscos/octane/loader
arm-riscos-gnueabihf-as -o "$WORK/jscload.o" "$L/jscload.s"
arm-riscos-gnueabihf-ld -Ttext=0x8000 -o "$WORK/jscload.elf" "$WORK/jscload.o"
arm-riscos-gnueabihf-objcopy -O binary -j .text "$WORK/jscload.elf" "$WORK/jscload,ff8"
ls -l "$WORK/jscload,ff8"
