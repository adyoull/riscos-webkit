@ Strada's split-image loader: the start of the program at &8000, and its
@ SWI calls (the rest is loader.c).
@
@ The first &40 bytes are laid out as an AIF header that describes only
@ itself. RISC OS on Linux's NativeSupport takes "the program" from the
@ sizes at +&14 and +&18 here whenever code areas are synchronised, and
@ patches what it finds there as ARM code: it must not find the data.
@ &8038 is where GCCSDK -fPIC code (some of the libraries linked in)
@ looks for the table of GOTs: one entry here, the program's own.
@ &8034-&8047 is SOManager's runtime workspace for this task (somlink,
@ which loads !MesaLibs, registers each task as SOManager's client): the
@ object index, the table of GOTs, the runtime array, the client. The
@ words are SOManager's from then on; somlink keeps the program's own GOT
@ first in the table it puts at &8038.
@
@ Copyright (c) 2026 Andrew Youll. MIT licence.

	.syntax	unified
	.arm
	.section .head, "ax"
	.global	_start
_start:
	b	start			@ +&00
	b	split_exit		@ +&04 the program exits through here (below)
	nop				@ +&08
	nop				@ +&0C
	swi	0x11			@ +&10 OS_Exit
	.word	0x40			@ +&14 read-only size: this header
	.word	0			@ +&18 read-write size
	.word	0			@ +&1C
	.word	0			@ +&20 zero-initialised size
	.word	0			@ +&24
	.word	0x8000			@ +&28 image base
	.word	0			@ +&2C
	.word	0x20			@ +&30 32-bit
	.word	0			@ +&34
	.global	gott_base
gott_base:
	.word	0			@ +&38 GOTT_BASE: -> got_address
	.global	got_address
got_address:
	.word	0			@ +&3C the program's .got (SOManager: runtime array)
	.word	0			@ +&40 SOManager: this task's client
	.word	0			@ +&44 (SOManager's workspace is 20 bytes)
start:
	ldr	sp, =stack_top
	bl	loader_main		@ returns the entry point in r0
	mov	r4, r0
	mov	r0, #2			@ ARMEABISupport_AbortOp 2: install its abort handler,
	swi	0x59D01			@ as elf2aif's entry code does
	mov	lr, #0x8000
	add	lr, lr, #0x10		@ OS_Exit, should the program return
	bx	r4

@ +&04: the program's last act. UnixLib (riscos-unixlib-web W23) comes
@ here instead of calling SharedUnixLibrary's exit routine itself:
@   r0, r1  that routine's arguments (the process and its exit status)
@   r2      that routine, which doesn't return
@ The program's code may be gone when loader_exit returns (the last task
@ removes the area), so this must be in the slot.
split_exit:
	mov	r4, r0
	mov	r5, r1
	mov	r6, r2
	ldr	sp, =stack_top
	bl	loader_exit
	mov	r0, r4
	mov	r1, r5
	bx	r6

@ unsigned os_getenv (void): the end of the application slot
	.global	os_getenv
os_getenv:
	swi	0x10
	mov	r0, r1
	bx	lr

@ int os_open (const char *name): handle, or 0
	.global	os_open
os_open:
	mov	r1, r0
	mov	r0, #0x4F		@ read; error if absent or a directory; no path
	swi	0x2000D			@ XOS_Find
	movvs	r0, #0
	bx	lr

@ void os_close (int handle)
	.global	os_close
os_close:
	mov	r1, r0
	mov	r0, #0
	swi	0x2000D
	bx	lr

@ unsigned os_extent (int handle)
	.global	os_extent
os_extent:
	mov	r1, r0
	mov	r0, #2
	swi	0x20009			@ XOS_Args 2
	mov	r0, r2
	bx	lr

@ const void *os_read (int handle, void *to, unsigned bytes, unsigned offset):
@ 0, or the error
	.global	os_read
os_read:
	push	{r4, lr}
	mov	r4, r3
	mov	r3, r2
	mov	r2, r1
	mov	r1, r0
	mov	r0, #3
	swi	0x2000C			@ XOS_GBPB 3
	movvc	r0, #0
	cmp	r3, #0			@ bytes not read: the file is short
	adrne	r0, short_file
	pop	{r4, pc}
short_file:
	.word	0
	.asciz	"Strada's program files are damaged (too short)"
	.align	2

@ const void *os_dynamic_area (unsigned regs[9]): r0-r8 in and out; 0, or
@ the error
	.global	os_dynamic_area
os_dynamic_area:
	push	{r4-r9, lr}
	mov	r9, r0
	ldmia	r9, {r0-r8}
	swi	0x20066			@ XOS_DynamicArea
	movvs	r12, r0
	movvc	r12, #0
	stmia	r9, {r0-r8}
	mov	r0, r12
	pop	{r4-r9, pc}

@ void os_synchronise (void *start, void *end)
	.global	os_synchronise
os_synchronise:
	mov	r2, r1
	mov	r1, r0
	mov	r0, #1
	swi	0x2006E			@ XOS_SynchroniseCodeAreas
	bx	lr

@ void os_error (const void *block): doesn't return
	.global	os_error
os_error:
	swi	0x2B			@ OS_GenerateError

	.bss
	.align	3
	.space	4096
stack_top:
