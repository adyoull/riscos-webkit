#!/bin/sh -e
# Copyright (C) 2026 Andrew Youll. BSD-2-Clause: see LICENSE.
# tests/wimp/*.c for RISC OS: build/work/wimp/{wloop,ptime,shmtime},ff8
cd "$(dirname "$0")/.."
. build/env.sh
mkdir -p "$WORK/wimp"
for n in wloop ptime shmtime; do arm-riscos-gnueabihf-gcc $RO_CFLAGS -isystem $UL_INC -static -L$UL_LIB tests/wimp/$n.c -o "$WORK/wimp/$n,e1f"; done
ELF2AIF=$UNIXLIB_WEB/tools/elf2aif/elf2aif
for n in wloop ptime shmtime; do "$ELF2AIF" -e "$WORK/wimp/$n,e1f" "$WORK/wimp/$n,ff8"; done
ls -l "$WORK/wimp"
# !SwitchTest (tests/wimp/SwitchTest) with wloop: build/out/SwitchTest.zip
rm -rf "$WORK/wimp/app" && mkdir -p "$WORK/wimp/app" "$HERE/build/out"
cp -r tests/wimp/SwitchTest/'!SwitchTest' "$WORK/wimp/app/"
cp "$WORK/wimp/wloop,ff8" "$WORK/wimp/app/!SwitchTest/"
rm -f "$HERE/build/out/SwitchTest.zip"
python3 "$RCD_DIR/package/rozip.py" "$HERE/build/out/SwitchTest.zip" -C "$WORK/wimp/app" '!SwitchTest'
ls -l "$HERE/build/out/SwitchTest.zip"
