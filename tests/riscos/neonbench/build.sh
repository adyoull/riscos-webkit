#!/bin/sh
# Copyright (C) 2026 Andrew Youll. BSD-2-Clause: see LICENSE.
# build.sh OUTDIR: NEONBench,ff8 and NEONBenchOld,ff8 (see neonbench.cpp).
# Uses the GCC 16 tree's flags and headers; needs build/env.sh (TC).
set -e
here=$(cd "$(dirname "$0")" && pwd)
R=$(cd "$here/../../.." && pwd)
W=${WORK16:-$R/build/work16}
S=$W/webkit/webkitgtk-2.52.6/Source
B=${BUILDDIR:-$W/webkit-jit-build-media-rtc-neon}
OUT=${1:-$here/out}
mkdir -p "$OUT"
CXX=$R/tools/arm-riscos-gnueabihf-g++
FLAGS="-DBUILDING_GTK__=1 -DBUILDING_WEBKIT=1 -DBUILDING_WITH_CMAKE=1 -DBUILDING_WTF -DHAVE_CONFIG_H=1 -DPAS_BMALLOC=1
 -I$B -I$B/WTF/DerivedSources -I$S/WTF -I$S/WTF/wtf -I$S/WTF/wtf/text -I$S/WTF/wtf/unicode
 -isystem $R/build/sysroot16/riscos-gtk/include -isystem $R/build/sysroot16/riscos-gtk/include/glib-2.0
 -isystem $R/build/sysroot16/riscos-gtk/lib/glib-2.0/include
 -mthumb -mrestrict-it -mfpu=neon -mtune=cortex-a72 -mcpu=generic-armv7-a
 -ffunction-sections -fdata-sections -fno-strict-aliasing -fno-exceptions -fno-rtti -O3 -DNDEBUG -std=c++23 -w"
for v in new old; do
  D=; [ $v = old ] && D=-DRISCOS_NO_ARMV7_NEON_PATHS
  $CXX $FLAGS $D -c "$here/neonbench.cpp" -o "$OUT/neonbench-$v.o"
  $CXX $FLAGS $D -c "$S/WTF/wtf/text/StringCommon.cpp" -o "$OUT/StringCommon-$v.o"
done
# RISC OS runs AIF images, not ELF (an ELF ,ff8 aborts at &80AC).
ELF2AIF=${ELF2AIF:-/build/riscos-unixlib-web/tools/elf2aif/elf2aif}
for v in new old; do
  n=NEONBench; [ $v = old ] && n=NEONBenchOld
  $CXX -o "$OUT/$n.elf" "$OUT/neonbench-$v.o" "$OUT/StringCommon-$v.o" -static -Wl,--gc-sections -L/build/riscos-unixlib-web/build/work/build/.libs
  "$ELF2AIF" -e "$OUT/$n.elf" "$OUT/$n,ff8" >/dev/null
done
ls -l "$OUT"/NEONBench*,ff8
