#!/bin/sh -e
# JavaScriptCore alone (WebKit's JSCOnly port), interpreter only (CLoop,
# no JIT, no WebAssembly), static, with the system malloc: the jsc shell
# as an ELF in $WORK/jsc-build/bin/jsc and an AIF in $WORK/jsc,ff8.
# Needs build/build-icu.sh first.
cd "$(dirname "$0")/.."
. build/env.sh
S=$WORK/webkit
B=$WORK/jsc-build
[ -f "$SYSROOT/lib/libicuuc.a" ] || { echo "run build/build-icu.sh first" >&2; exit 1; }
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
  -DCMAKE_TOOLCHAIN_FILE="$RCD_DIR/cmake/riscos.cmake" -DRISCOS_TOOLCHAIN="$TC" -DRISCOS_DEVKIT="$SYSROOT" \
  -DCMAKE_BUILD_TYPE=Release -DPORT=JSCOnly -DENABLE_STATIC_JSC=ON \
  -DENABLE_JIT=OFF -DENABLE_C_LOOP=ON -DENABLE_DFG_JIT=OFF -DENABLE_FTL_JIT=OFF \
  -DENABLE_WEBASSEMBLY=OFF -DENABLE_SAMPLING_PROFILER=OFF -DUSE_SYSTEM_MALLOC=ON \
  -DENABLE_API_TESTS=OFF -DDEVELOPER_MODE=OFF -DENABLE_REMOTE_INSPECTOR=OFF \
  -DENABLE_RESOURCE_USAGE=OFF -DENABLE_DISASSEMBLER=OFF \
  -DCMAKE_C_FLAGS="-isystem $UL_INC $MAP" -DCMAKE_CXX_FLAGS="-isystem $UL_INC $MAP" \
  -DCMAKE_EXE_LINKER_FLAGS="-L$UL_LIB -L$SYSROOT/lib" \
  -DCMAKE_CXX_STANDARD_LIBRARIES="$SYSROOT/lib/libicudata.a" >/dev/null
ninja -C "$B" jsc
# Linked with riscos-unixlib-web's library, not the toolchain's.
arm-riscos-gnueabihf-nm "$B/bin/jsc" | grep -q " T __unixlib_commit_range" || \
arm-riscos-gnueabihf-nm "$B/bin/jsc" | grep -q " T mkdtemp" || { echo "jsc isn't linked with riscos-unixlib-web" >&2; exit 1; }
arm-riscos-gnueabihf-strip -o "$WORK/jsc.elf" "$B/bin/jsc"
if strings -a "$WORK/jsc.elf" | grep -F -q -e "$SRC" -e "$B" -e "$HERE"; then
  echo "jsc contains build paths:" >&2
  strings -a "$WORK/jsc.elf" | grep -F -e "$SRC" -e "$B" -e "$HERE" | sort -u | head >&2
  exit 1
fi
# riscos-unixlib's elf2aif has the large-image fix (jsc is over 40 MB).
ELF2AIF=${ELF2AIF:-$UNIXLIB_WEB/tools/elf2aif/elf2aif}
[ -x "$ELF2AIF" ] || make -C "$UNIXLIB_WEB/tools/elf2aif" >/dev/null
"$ELF2AIF" -e "$WORK/jsc.elf" "$WORK/jsc,ff8" >/dev/null
ls -l "$WORK/jsc,ff8"
