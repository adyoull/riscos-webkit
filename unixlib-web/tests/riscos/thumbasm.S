@ thumbasm.S: Thumb-2 and ARM routines for thumbtest (riscos-unixlib-web,
@ 2026-10-12).  Each routine is assembled twice from one macro, once as
@ ARM (a_...) and once as Thumb-2 (t_...), so the ARM copy is the
@ reference for the Thumb one.  Unified syntax: an IT instruction in ARM
@ state assembles to nothing.

	.syntax	unified
	.arch	armv7-a
	.fpu	vfpv3
	.text

@ ---------------------------------------------------------------------
@ uint32_t x_interwork (uint32_t n, uint32_t (*cb) (uint32_t))
@ acc = 0x12345678; n times: acc = cb (acc + i); if acc odd, acc ^= K.
@ Calls C (ARM) code with BLX and comes back.
	.macro	INTERWORK
	push	{r4-r6, lr}
	mov	r4, r0			@ n
	mov	r5, r1			@ cb
	movw	r6, #0x5678
	movt	r6, #0x1234		@ acc
	mov	r0, #0
	str	r0, [sp, #-8]!		@ i (8-byte aligned slot)
1:	ldr	r1, [sp]
	cmp	r1, r4
	bhs	2f
	add	r0, r6, r1
	blx	r5
	mov	r6, r0
	tst	r6, #1
	itt	ne
	movwne	r12, #0x79B9
	movtne	r12, #0x9E37
	it	ne
	eorne	r6, r6, r12
	ldr	r1, [sp]
	add	r1, r1, #1
	str	r1, [sp]
	b	1b
2:	add	sp, sp, #8
	mov	r0, r6
	pop	{r4-r6, pc}
	.endm

@ ---------------------------------------------------------------------
@ uint32_t x_spin (uint32_t seed, uint32_t iters, volatile uint32_t *progress)
@ Mixes r4-r12 and lr every iteration, with flag-setting instructions and
@ IT blocks, uses the stack (STRD/LDRD) and VFP (d8, d9): if the context
@ is not saved and restored exactly when a thread is switched (registers,
@ flags, IT state, VFP, Thumb bit), the result changes or it crashes.
@ Every 4096 iterations it stores the count left in *progress.
	.macro	SPIN
	push	{r4-r11, lr}
	vpush	{d8-d9}
	movw	r12, #0x7F4A
	movt	r12, #0x9E37
	mov	r4, r0
	eor	r5, r0, r12
	add	r6, r0, r12, ror #11
	eor	r7, r6, r5, lsl #3
	sub	r8, r7, r4
	eor	r9, r8, r12
	add	r10, r9, r5
	eor	r11, r10, r6, lsr #2
	mov	lr, r12
	mov	r3, #0
	vmov	d8, r3, r3		@ 0.0
	vmov.f64 d9, #1.0
	cmp	r1, #0
	beq	2f
1:	eor	r4, r4, r5, lsl #7
	add	r5, r5, r6, ror #13
	eors	r6, r6, r7
	it	mi
	addmi	r7, r7, #0x55
	adds	r8, r8, r4
	ite	cs
	eorcs	r9, r9, r8, lsr #3
	subcc	r9, r9, r8
	ror	r12, r10, #5
	add	r10, r12, r11
	eor	r11, r11, r1
	add	lr, lr, r9
	eor	r4, r4, lr
	strd	r4, r5, [sp, #-8]!
	pop	{r3, r12}		@ r3 = r4, r12 = r5
	add	r6, r6, r12
	eor	r7, r7, r3, ror #3
	lsls	r3, r1, #20		@ Z set every 4096 iterations
	itt	eq
	streq	r1, [r2]
	vaddeq.f64 d8, d8, d9
	subs	r1, r1, #1
	bne	1b
2:	str	r1, [r2]
	eor	r0, r4, r5
	eor	r0, r0, r6
	eor	r0, r0, r7
	eor	r0, r0, r8
	eor	r0, r0, r9
	eor	r0, r0, r10
	eor	r0, r0, r11
	eor	r0, r0, lr
	vcvt.u32.f64 s0, d8
	vmov	r3, s0
	add	r0, r0, r3, lsl #16
	vpop	{d8-d9}
	pop	{r4-r11, pc}
	.endm

@ ---------------------------------------------------------------------
@ Code to copy ("JIT"): uint32_t f (uint32_t a, uint32_t b,
@ uint32_t (*helper) (uint32_t)) = helper (a * b + K) + K, K the word at
@ the end (patched in the copy).  PC-relative literal, BLX to C, so the
@ copy must keep the template's word alignment.
	.macro	JITTPL
	push	{r4, lr}
	ldr	r4, 3f
	mla	r0, r0, r1, r4
	blx	r2
	add	r0, r0, r4
	pop	{r4, pc}
	.align	2
3:	.word	0
	.endm

@ ---------------------------------------------------------------------
@ uint32_t x_stack_probe (uint32_t depth, uint32_t value)
@ Stores value at sp - depth and reads it back: touches a stack page
@ that hasn't been used yet (mapped on demand by ARMEABISupport).
	.macro	STACKPROBE
	sub	sp, sp, r0
	str	r1, [sp]
	ldr	r1, [sp]
	add	sp, sp, r0
	mov	r0, r1
	bx	lr
	.endm

@ uint32_t x_load (const uint32_t *p): one load (used to fault).
	.macro	LOAD
	ldr	r0, [r0]
	bx	lr
	.endm

	.macro	FUNC name
	.global	\name
	.type	\name, %function
	.align	2
\name:
	.endm

@ ARM copies --------------------------------------------------------
	.arm
FUNC a_interwork
	INTERWORK
	.size	a_interwork, . - a_interwork
FUNC a_spin
	SPIN
	.size	a_spin, . - a_spin
FUNC a_jit_tpl
	JITTPL
	.global	a_jit_tpl_end
a_jit_tpl_end:
	.size	a_jit_tpl, . - a_jit_tpl
FUNC a_stack_probe
	STACKPROBE
	.size	a_stack_probe, . - a_stack_probe
FUNC a_load
	LOAD
	.size	a_load, . - a_load

@ Thumb-2 copies ----------------------------------------------------
	.thumb
	.macro	TFUNC name
	.global	\name
	.type	\name, %function
	.align	2
	.thumb_func
\name:
	.endm

TFUNC t_interwork
	INTERWORK
	.size	t_interwork, . - t_interwork
TFUNC t_spin
	SPIN
	.size	t_spin, . - t_spin
TFUNC t_jit_tpl
	JITTPL
	.global	t_jit_tpl_end
t_jit_tpl_end:
	.size	t_jit_tpl, . - t_jit_tpl
TFUNC t_stack_probe
	STACKPROBE
	.size	t_stack_probe, . - t_stack_probe
TFUNC t_load
	LOAD
	.size	t_load, . - t_load

	.section .note.GNU-stack,"",%progbits
