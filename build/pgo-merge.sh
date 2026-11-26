#!/bin/sh -e
# build/pgo-merge.sh STREAM...: the training build's counts (each task's
# <STRADA_PGO_DIR>/pgo-<pid>, a gcov "gcfn" stream) back into .gcda files
# beside the objects, adding them up; then build with PGO=use.
#   PGO_CLEAN=1  remove the old .gcda files first
TC=${TC16:-/build/tc16/riscos-crossdev-toolchain-gcc16-1.13-test3-x86_64-linux}
B=${B:-/build/riscos-webkit/build/work16/webkit-jit-build-media-rtc-neon}
[ $# -gt 0 ] || { echo "build/pgo-merge.sh STREAM..." >&2; exit 1; }
[ "${PGO_CLEAN:-0}" = 1 ] && find "$B" -name '*.gcda' -delete
for s; do
  "$TC/bin/arm-riscos-gnueabihf-gcov-tool" merge-stream "$s"
done
echo "$(find "$B" -name '*.gcda' | wc -l) .gcda files in $B"
