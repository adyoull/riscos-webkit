/* alignthr: unaligned loads while other threads run (web69).
   Each repaired load (signal/align.c, where the machine traps them: the
   ARMX6) carries on after a fault.  The way back let another thread of
   this core run on the signal handler stack, over the registers this one
   carried on with (P168's fault).  Two threads load with every register
   holding a known value, and look at them all afterwards; a third is busy.
   Where unaligned loads are allowed (the Pi) nothing is repaired, and it
   passes at once.

   Copyright (c) 2026 Andrew Youll.  */

#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <kernel.h>
#include <swis.h>

/* int probe (const void *p, unsigned int seed): the word at P, with r2-r12
   and lr = SEED + n round it; returns how many registers changed, or 100 if
   the word is wrong (it must be SEED).  */
int probe (const void *p, unsigned int seed);
__asm__ (".text\n .align 2\n .arm\n .global probe\n .type probe, %function\n"
	 "probe:\n"
	 " push {r1, r4-r11, lr}\n"
	 " add r2, r1, #2\n add r3, r1, #3\n add r4, r1, #4\n"
	 " add r5, r1, #5\n add r6, r1, #6\n add r7, r1, #7\n"
	 " add r8, r1, #8\n add r9, r1, #9\n add r10, r1, #10\n"
	 " add r11, r1, #11\n add r12, r1, #12\n add lr, r1, #14\n"
	 " ldr r1, [r0]\n"
	 " mov r0, #0\n"
	 " sub r2, r2, #2\n sub r3, r3, #3\n sub r4, r4, #4\n"
	 " sub r5, r5, #5\n sub r6, r6, #6\n sub r7, r7, #7\n"
	 " sub r8, r8, #8\n sub r9, r9, #9\n sub r10, r10, #10\n"
	 " sub r11, r11, #11\n sub r12, r12, #12\n sub lr, lr, #14\n"
	 " cmp r2, r3\n addne r0, r0, #1\n cmp r2, r4\n addne r0, r0, #1\n"
	 " cmp r2, r5\n addne r0, r0, #1\n cmp r2, r6\n addne r0, r0, #1\n"
	 " cmp r2, r7\n addne r0, r0, #1\n cmp r2, r8\n addne r0, r0, #1\n"
	 " cmp r2, r9\n addne r0, r0, #1\n cmp r2, r10\n addne r0, r0, #1\n"
	 " cmp r2, r11\n addne r0, r0, #1\n cmp r2, r12\n addne r0, r0, #1\n"
	 " cmp r2, lr\n addne r0, r0, #1\n"
	 " ldr r3, [sp]\n cmp r1, r3\n addne r0, r0, #100\n"
	 " cmp r2, r3\n addne r0, r0, #1\n"
	 " pop {r1, r4-r11, pc}\n");

#define LOADS 50000
static volatile int stop;
static volatile unsigned int busy_count;

static void *
busy (void *arg)
{
  while (!stop)
    busy_count++;
  return NULL;
}

struct job { unsigned int seed; int bad, first; };

static void *
loads (void *arg)
{
  struct job *j = arg;
  unsigned char b[16];
  for (int i = 0; i < LOADS; i++)
    {
      unsigned int s = j->seed + i * 64;
      memcpy (b + 1, &s, 4);
      int r = probe (b + 1, s);
      if (r != 0 && j->bad++ == 0)
	j->first = r;
    }
  return NULL;
}

int
main (void)
{
  pthread_t a, c;
  struct job j1 = { 0x10000000, 0, 0 }, j2 = { 0x20000000, 0, 0 };
  setvbuf (stdout, NULL, _IONBF, 0);
  _kernel_swi_regs r = { { 13, 0, 0, 0 } };
  _kernel_swi (OS_ChangeEnvironment, &r, &r);
  printf ("alignthr: exception registers go to &%08X (%s)\n", r.r[1],
	  (unsigned int) r.r[1] < 0x20000000u ? "this program's own"
	  : "RISC OS's, shared");
  clock_t t = clock ();
  pthread_create (&c, NULL, busy, NULL);
  pthread_create (&a, NULL, loads, &j2);
  loads (&j1);
  pthread_join (a, NULL);
  stop = 1;
  pthread_join (c, NULL);
  printf ("alignthr: %s: %d and %d of %d loads came back wrong (first %d, %d);"
	  " %.1f s, the busy thread counted %u\n",
	  j1.bad || j2.bad || busy_count == 0 ? "FAIL" : "PASS", j1.bad, j2.bad,
	  LOADS, j1.first, j2.first, (double) (clock () - t) / CLOCKS_PER_SEC,
	  busy_count);
  return j1.bad || j2.bad;
}
