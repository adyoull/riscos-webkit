@ MiniBrowser's loader: an Absolute program (run at &8000) that loads
@ the real program, <MiniBrowser$Dir>.Image, to &8000 and enters it.
@
@ Why: on RISC OS on Linux, NativeSupport 0.21 and later scan a program
@ FileSwitch runs or loads at &8000 and patch every word in it that looks
@ like a privileged ARM instruction, read-only data included. MiniBrowser
@ is 71 MB, mostly data, and its tables got rewritten (it ran out of
@ memory or crashed at start-up). Read with OS_GBPB instead, the image is
@ never synchronised as a program; one whole-cache OS_SynchroniseCodeAreas
@ makes it safe to run. Its privileged instructions (UnixLib's, few, and
@ behind O1's HAL checks on RISC OS on Linux) then trap and are done as
@ they were with NativeSupport 0.20. On other machines this is just a
@ slower start by a fraction of a second.
@
@ The command line (OS_GetEnv) is the loader's, so the program sees the
@ same arguments it would have if run directly.
@
@ Copyright (c) 2026 Andrew Youll. MIT licence.

	.syntax	unified
	.arm
	.text
	.global	_start
_start:
	swi	0x10			@ OS_GetEnv: r1 = end of application space
	mov	r11, r1
	@ The second stage runs from the RMA: NativeSupport goes by who makes
	@ a synchronisation, and a whole-cache one made from application
	@ space is taken as a program start (the image is then patched); made
	@ from the RMA, only the RMA is looked at. The block (about 200
	@ bytes) is never freed: the program would be running from it.
	mov	r0, #6			@ OS_Module 6: claim
	mov	r3, #(loader_end - stage2)
	swi	0x1E
	mov	r10, r2
	adr	r0, stage2
	adr	r1, loader_end
1:	ldr	r3, [r0], #4
	str	r3, [r2], #4
	cmp	r0, r1
	blo	1b
	mov	r0, #1			@ OS_SynchroniseCodeAreas, a range
	mov	r1, r10
	sub	r2, r2, #4
	swi	0x6E
	mov	pc, r10

stage2:
	mov	r0, #0x4F		@ OS_Find: read; error if absent or a directory; no path
	adr	r1, image_name
	swi	0x0D
	mov	r9, r0
	mov	r0, #2			@ OS_Args 2: its extent
	mov	r1, r9
	swi	0x09
	mov	r4, r2
	add	r3, r4, #0x8000
	cmp	r3, r11
	bhi	too_big
	mov	r0, #3			@ OS_GBPB 3: read r3 bytes to r2 from offset r4
	mov	r1, r9
	mov	r2, #0x8000
	mov	r3, r4
	mov	r4, #0
	swi	0x0C
	mov	r0, #0			@ OS_Find 0: close
	mov	r1, r9
	swi	0x0D
	@ NativeSupport takes the image a synchronisation covers from the AIF
	@ header at &8000 (read-only and read-write sizes, at +&14 and +&18)
	@ and patches it as a program, whoever makes the synchronisation and
	@ whenever: a debugger putting breakpoints in, or anything else that
	@ synchronises the whole cache later while MiniBrowser is the current
	@ application, would have its 71 MB patched as ARM code (its code is
	@ Thumb-2, so it would crash). So the header describes only itself (&40
	@ bytes) from here on. Its own start-up code needs the real sizes once,
	@ to zero the zero-initialised data: so the header is run with them,
	@ and comes back here (r9) instead of entering the program; then the
	@ sizes are made &40 and 0 for good, and the program is entered.
	mov	r7, #0x8000
	ldr	r5, [r7, #0x14]
	ldr	r6, [r7, #0x18]
	ldr	r8, [r7, #0x0C]		@ BL entry
	mov	r0, #0x40
	str	r0, [r7, #0x14]
	mov	r0, #0
	str	r0, [r7, #0x18]
	ldr	r0, mov_pc_r9
	str	r0, [r7, #0x0C]
	mov	r0, #0			@ OS_SynchroniseCodeAreas, the whole cache
	swi	0x6E
	str	r5, [r7, #0x14]
	str	r6, [r7, #0x18]
	adr	r9, header_done		@ the header keeps r5-r11
	mov	pc, #0x8000
header_done:
	mov	r7, #0x8000
	mov	r0, #0x40
	str	r0, [r7, #0x14]
	mov	r0, #0
	str	r0, [r7, #0x18]
	str	r8, [r7, #0x0C]		@ as it was (data now: never run again)
	@ Enter the program as the header's BL at +&0C would have
	bic	r0, r8, #0xFF000000
	lsl	r0, r0, #8
	asr	r0, r0, #6
	add	r0, r0, #0x8000
	add	r0, r0, #0x14		@ +&0C + 8
	mov	lr, #0x8010		@ OS_Exit at +&10
	mov	pc, r0

mov_pc_r9:
	mov	pc, r9

too_big:
	mov	r0, #0
	mov	r1, r9
	swi	0x0D
	adr	r0, err_too_big
	swi	0x2B			@ OS_GenerateError

image_name:
	.asciz	"<MiniBrowser$Dir>.Image"
	.align	2
err_too_big:
	.word	0
	.asciz	"MiniBrowser's WimpSlot is too small for its program (Image)"
	.align	2
loader_end:
