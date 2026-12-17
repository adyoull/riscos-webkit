@ header.s - StradaIPC's module header, entry veneers, and the routines that
@ run outside the C code: the vsync event handler (EventV), which asks for a
@ callback, and the callback, which shows the frames queued for the vsync.
@
@ Position independent: everything is an offset from module_base; build.sh
@ refuses absolute relocations (TestAgent's pattern).
@
@ SWI chunk &5B100 (prefix StradaIPC) and error block &824300 were
@ allocated by ROOL on 17 Dec 2026, with the names Strada (AppName) and
@ StradaIPC (ModName, StarComm). Before that it used &5E6C0 (provisional).
@ Programs find the SWIs by name (OS_SWINumberFromString). The module won't
@ start if another module already has the chunk.
@
@ Copyright (c) 2026 Andrew Youll. BSD-2-Clause, as WebKit.

        .syntax unified
        .arm
        .section .text.header, "ax"
        .global module_base
module_base:
        .word   0                               @ start
        .word   init_veneer - module_base       @ initialisation
        .word   final_veneer - module_base      @ finalisation
        .word   service_veneer - module_base    @ service calls
        .word   title - module_base
        .word   help - module_base
        .word   cmd_table - module_base
        .word   0x5B100                         @ SWI chunk (ROOL, 17 Dec 2026)
        .word   swi_veneer - module_base        @ SWI handler
        .word   swi_names - module_base         @ SWI decoding table
        .word   0                               @ SWI decoding code
        .word   0                               @ messages
        .word   flags - module_base

title:  .asciz  "StradaIPC"
help:   .asciz  "StradaIPC\t0.02 (17 Dec 2026) Strada's tasks: video frames and waking"
        .balign 4
flags:  .word   1                               @ 32-bit compatible

swi_names:
        .ascii  "StradaIPC\0"
        .ascii  "OverlayRegister\0"
        .ascii  "OverlayFind\0"
        .ascii  "OverlayState\0"
        .ascii  "OverlayBuffer\0"
        .ascii  "OverlayQueue\0"
        .ascii  "OverlayUnregister\0"
        .ascii  "PollWord\0"
        .ascii  "Wake\0"
        .ascii  "Info\0"
        .byte   0
        .balign 4

@ *commands: name, code, info (min | max << 16), syntax, help
cmd_table:
        .asciz  "StradaIPC"
        .balign 4
        .word   cmd_veneer0 - module_base, 0x00000000, syn_status - module_base, hlp_status - module_base
        .word   0

syn_status: .asciz "Syntax: *StradaIPC"
hlp_status: .asciz "*StradaIPC lists the video channels (frames shown, dropped, late) and the tasks with poll words.\r"
        .balign 4

@ Errors: C returns 0 or a pointer to an error block; V set for one.
        .macro  ret_err
        cmp     r0, #0
        ldmfdeq sp!, {r4-r11, pc}               @ (cmp #0 leaves V clear)
        cmp     r0, #0x80000000
        cmnvc   r0, #0x80000000                 @ V set, whatever r0 is
        ldmfd   sp!, {r4-r11, pc}
        .endm

init_veneer:                                    @ r10 environment, r11 instance, r12 -> private word
        stmfd   sp!, {r4-r11, lr}
        mov     r0, r12
        bl      sipc_init
        ret_err

final_veneer:                                   @ r10 fatal, r11 instance, r12 -> private word
        stmfd   sp!, {r4-r11, lr}
        bl      sipc_final
        ret_err

@ Service calls: &53 Service_WimpCloseDown (r0 0: a task is closing, r2 its
@ handle), &46 Service_ModeChange. Neither is claimed.
service_veneer:
        teq     r1, #0x53
        teqne   r1, #0x46
        movne   pc, lr
        stmfd   sp!, {r0-r11, lr}
        mov     r3, r2
        mov     r2, r0
        mov     r0, r1
        mov     r1, r3                          @ sipc_service(service, task, r0)
        bl      sipc_service
        ldmfd   sp!, {r0-r11, pc}

cmd_veneer0:                                    @ r0 tail, r1 parameter count
        stmfd   sp!, {r4-r11, lr}
        bl      sipc_command
        ret_err

@ SWIs: r11 the SWI's number within the chunk, r0-r9 the caller's (r0-r7
@ in and out here), r12 -> private word. SVC mode, interrupts as called.
swi_veneer:
        stmfd   sp!, {r0-r7}                    @ the registers, as an array
        stmfd   sp!, {r4-r11, lr}
        mov     r0, r11
        add     r1, sp, #36                     @ -> r0-r7 on the stack
        bl      sipc_swi
        cmp     r0, #0                          @ 0: V clear, and the loads keep it so
        bne     1f
        ldmfd   sp!, {r4-r11, lr}
        ldmfd   sp!, {r0-r7}                    @ results back
        mov     pc, lr
1:      ldmfd   sp!, {r4-r11, lr}
        add     sp, sp, #4                      @ r0 is the error block
        ldmfd   sp!, {r1-r7}
        cmp     r0, #0x80000000
        cmnvc   r0, #0x80000000                 @ V set
        mov     pc, lr

@ EventV: r0 the event (4 = vsync), any mode with interrupts off, all
@ registers preserved, pass on by MOV PC,LR. On a vsync, sipc_vsync_due
@ says whether a frame is waiting; if so one callback is asked for (from
@ SVC mode, so R14_svc is stacked: the event may come in IRQ mode).
        .global sipc_event
sipc_event:
        teq     r0, #4
        movne   pc, lr
        stmfd   sp!, {r0-r5, r12, lr}
        bl      sipc_vsync_due                  @ (C: only touches the counter and a flag)
        cmp     r0, #0
        beq     2f
        mrs     r3, cpsr
        orr     r1, r3, #3                      @ SVC mode, interrupts still off
        msr     cpsr_c, r1
        stmfd   sp!, {lr}
        adr     r0, sipc_callback
        mov     r1, #0
        svc     0x20054                         @ XOS_AddCallBack
        ldmfd   sp!, {lr}
        msr     cpsr_c, r3
2:      ldmfd   sp!, {r0-r5, r12, lr}
        mov     pc, lr

@ The callback (OS_AddCallBack): SVC mode, interrupts on, all registers
@ preserved, return by MOV PC,R14.
sipc_callback:
        stmfd   sp!, {r0-r12, lr}
        mrs     r4, cpsr
        bl      sipc_vsync_callback
        msr     cpsr_c, r4
        ldmfd   sp!, {r0-r12, pc}

@ int sipc_swi_call(int swi, uint32_t *r): r[0..9] in and out; returns 0,
@ or the error block's address (the X form, through OS_CallASWIR12).
        .global sipc_swi_call
sipc_swi_call:
        stmfd   sp!, {r4-r11, lr}
        mov     r12, r0
        orr     r12, r12, #0x20000              @ X bit
        mov     r11, r1
        ldmia   r11, {r0-r9}
        svc     0x20071                         @ XOS_CallASWIR12
        stmia   r11, {r0-r9}
        movvc   r0, #0
        ldmfd   sp!, {r4-r11, pc}

@ Addresses the C code hands to RISC OS (PC-relative: no relocation).
        .global sipc_event_addr, sipc_callback_addr
sipc_event_addr:
        adr     r0, sipc_event
        mov     pc, lr
sipc_callback_addr:
        adr     r0, sipc_callback
        mov     pc, lr

        .section .note.GNU-stack, "", %progbits
