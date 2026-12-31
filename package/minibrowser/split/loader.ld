/* Copyright (C) 2026 Andrew Youll. BSD-2-Clause: see LICENSE. */
/* Strada's split-image loader: a plain binary run at &8000 (it must end
   below &18000, where the program's data goes). */
ENTRY(_start)
SECTIONS
{
  . = 0x8000;
  .text : { *(.head) *(.text .text.*) *(.rodata .rodata.*) *(.data .data.*) }
  . = ALIGN(8);
  .bss : { bss_start = .; *(.bss .bss.*) *(COMMON) . = ALIGN(4); bss_end = .; }
  loader_end = .;
  ASSERT(loader_end < 0x18000, "the loader is too big")
  /DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) *(.comment) *(.ARM.attributes) *(.note*) }
}
