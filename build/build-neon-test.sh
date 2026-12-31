#!/bin/sh -e
# Copyright (C) 2026 Andrew Youll. BSD-2-Clause: see LICENSE.
# tests/neon/pixcheck.c for RISC OS, twice: with the merged sysroot's
# pixman (NEON: build/build-deps.sh pixman) and with the riscos-gtk SDK's
# own (kept as libpixman-1.a.sdk): build/work/neon/test/{pixcheck,pixsdk},ff8 (run them on RISC OS)
cd "$(dirname "$0")/.."
. build/env.sh
mkdir -p "$WORK/neon/test"
CC="arm-riscos-gnueabihf-gcc $RO_CFLAGS -isystem $UL_INC -I$P/include/pixman-1 -static -L$UL_LIB"
$CC tests/neon/pixcheck.c -o "$WORK/neon/test/pixcheck,e1f" "$P/lib/libpixman-1.a" -lm
$CC tests/neon/pixcheck.c -o "$WORK/neon/test/pixsdk,e1f" "$P/lib/libpixman-1.a.sdk" -lm
ELF2AIF=$UNIXLIB_WEB/tools/elf2aif/elf2aif
[ -x "$ELF2AIF" ] || make -C "$UNIXLIB_WEB/tools/elf2aif" >/dev/null
for n in pixcheck pixsdk; do "$ELF2AIF" -e "$WORK/neon/test/$n,e1f" "$WORK/neon/test/$n,ff8"; done
ls -l "$WORK/neon/test"
