#!/bin/bash
# Copyright (C) 2026 Andrew Youll. BSD-2-Clause: see LICENSE.
# module/stradaipc/build.sh [OUTDIR] - builds StradaIPC,ffa: freestanding C
# and the header in assembler, linked at 0 with the header first, made into
# a flat binary. A module is loaded anywhere in the RMA, so the build
# refuses anything that would need relocating (absolute relocations, a GOT).
# Needs the Linux ARM compiler (Ubuntu: gcc-arm-linux-gnueabihf).
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
OUT=${1:-$HERE/out}
CROSS=${MODULE_CROSS:-arm-linux-gnueabihf-}
mkdir -p "$OUT"
CFLAGS="-O2 -marm -march=armv7-a -mfloat-abi=hard -mfpu=vfpv3 -mgeneral-regs-only
  -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -fPIE -fvisibility=hidden
  -fno-stack-protector -fno-common -fno-unwind-tables -fno-asynchronous-unwind-tables
  -fno-plt -mno-unaligned-access -Wall -Wextra -Werror"
${CROSS}gcc $CFLAGS -c -o "$OUT/stradaipc.o" "$HERE/stradaipc.c"
${CROSS}gcc -march=armv7-a -mfloat-abi=hard -c -o "$OUT/header.o" "$HERE/header.s"
cat > "$OUT/module.ld" <<'EOF'
ENTRY(module_base)
SECTIONS
{
  . = 0;
  .text : { *(.text.header) *(.text .text.*) *(.rodata .rodata.*) *(.data .data.*) *(.bss .bss.* COMMON) . = ALIGN(4); }
  /DISCARD/ : { *(.comment) *(.ARM.attributes) *(.note*) *(.ARM.exidx*) }
}
EOF
${CROSS}ld -nostdlib --emit-relocs -T "$OUT/module.ld" -o "$OUT/stradaipc.elf" "$OUT/header.o" "$OUT/stradaipc.o"
BAD=$(${CROSS}readelf -rW "$OUT/stradaipc.elf" | grep -E 'R_ARM_(ABS|GOT|BASE|TARGET1|GLOB|JUMP|RELATIVE|MOVW_ABS|MOVT_ABS)' || true)
if [ -n "$BAD" ]; then
  echo "StradaIPC: relocations a module can't have:"; echo "$BAD"; exit 1
fi
SECS=$(${CROSS}readelf -SW "$OUT/stradaipc.elf" | grep -oE '\] \.[a-z.]+' | sed 's/] //' | grep -vE '^\.(text|symtab|strtab|shstrtab|rel\.text)$' || true)
if [ -n "$SECS" ]; then
  echo "StradaIPC: unexpected sections: $SECS"; exit 1
fi
UNDEF=$(${CROSS}nm -u "$OUT/stradaipc.elf" || true)
if [ -n "$UNDEF" ]; then
  echo "StradaIPC: undefined symbols: $UNDEF"; exit 1
fi
${CROSS}objcopy -O binary "$OUT/stradaipc.elf" "$OUT/StradaIPC,ffa"
FIRST=$(od -An -tx4 -N4 "$OUT/StradaIPC,ffa" | tr -d ' ')
[ "$FIRST" = 00000000 ] || { echo "StradaIPC: the header isn't first"; exit 1; }
echo "StradaIPC: $OUT/StradaIPC,ffa ($(stat -c %s "$OUT/StradaIPC,ffa") bytes)"
