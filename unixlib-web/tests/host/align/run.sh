#!/bin/sh
# tests/host/align/run.sh: signal/align.c against the CPU, under QEMU
# (unaligned accesses allowed there): each encoding run for real and
# through __ul_align_fix, registers and memory compared.  Needs
# arm-linux-gnueabihf-gcc and qemu-arm (or crossdev's qemu-arm-aligntrap).
set -e
H=$(cd "$(dirname "$0")" && pwd); O=${TMPDIR:-/tmp}/ul-align-test; mkdir -p "$O"
S=$H/../../../libunixlib/signal
cd "$O"
python3 "$H/gen.py"
sed 's|#include <internal/unix.h>||' "$S/align.c" > align_host.c
cp "$S/align.h" .
CC="arm-linux-gnueabihf-gcc -O2 -march=armv7-a -mfpu=vfpv3 -mno-unaligned-access -static -I."
$CC -o h "$H/harness.c" align_host.c tests.S 2>/dev/null
$CC -o it "$H/it.c" align_host.c tests.S 2>/dev/null
Q=${QEMU:-$(command -v qemu-arm || command -v qemu-arm-aligntrap)}
$Q ./h | tail -1
$Q ./it
