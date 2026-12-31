#!/bin/sh
# Copyright (C) 2026 Andrew Youll. BSD-2-Clause: see LICENSE.
# build/pgo-merge.sh STREAM...: the training build's counts (each task's
# <STRADA_PGO_DIR>/pgo-<pid>[abx], a gcov "gcfn" stream) back into .gcda
# files beside the objects, adding them up; then build with PGO=use.
# Streams go in one at a time: gcov-tool can crash on a stream that was cut
# off part-way and leave .gcda files half written, so the .gcda files are
# saved after each good stream and put back if the next one fails.
# Streams from a training build with different code are skipped the same way.
#   PGO_CLEAN=1  remove the old .gcda files first
TC=${TC16:-/build/tc16/riscos-crossdev-toolchain-gcc16-1.13-test3-x86_64-linux}
B=${B:-/build/riscos-webkit/build/work16/webkit-jit-build-media-rtc-neon}
[ $# -gt 0 ] || { echo "build/pgo-merge.sh STREAM..." >&2; exit 1; }
[ "${PGO_CLEAN:-0}" = 1 ] && find "$B" -name '*.gcda' -delete
SAVE=$(mktemp) LOG=$(mktemp)
save() { (cd "$B" && find . -name '*.gcda' -print0 | tar --null -cf "$SAVE" -T -); }
save
for s; do
  case $s in /*) ;; *) s=$PWD/$s ;; esac
  if "$TC/bin/arm-riscos-gnueabihf-gcov-tool" merge-stream "$s" >"$LOG" 2>&1 &&
     ! grep -qiE "fault|error|not a gcov|mismatch" "$LOG"; then
    save; echo "merged $s"
  else
    find "$B" -name '*.gcda' -delete; (cd "$B" && tar -xf "$SAVE")
    echo "SKIPPED $s: $(grep -iE 'fault|error|not a gcov|mismatch' "$LOG" | head -1)"
  fi
done
rm -f "$SAVE" "$LOG"
echo "$(find "$B" -name '*.gcda' | wc -l) .gcda files in $B"
