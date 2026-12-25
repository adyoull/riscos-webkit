/* signal/align.h: unaligned loads and stores done after the fault
   (align.c).  Copyright (c) 2026 Andrew Youll.  */
#ifndef __UNIXLIB_ALIGN_H
#define __UNIXLIB_ALIGN_H

/* R: r0-r15 (r15 the faulting instruction's address) and the CPSR at a
   data abort.  If the instruction is a load or store this does, and its
   address isn't a multiple of its size, does the access a byte at a
   time, updates R (registers, pc past it, IT state) and returns 1;
   otherwise 0 and R is unchanged.  IT_RESTORABLE: the way back can set
   the CPSR's IT bits (MWC_ResumeContext can; core 0's can't).  */
extern int __ul_align_fix (unsigned int *__r, int __it_restorable);

/* To stderr: how many were done and where.  Nothing if none.  */
extern void __ul_align_report (void);

#endif
