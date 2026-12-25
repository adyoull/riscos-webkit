/* aligntest: unaligned loads and stores (web58, signal/align.c).

   Where the machine traps them (RISC OS on the ARMX6) each one below
   faults, UnixLib does it a byte at a time and the program carries on;
   where it doesn't (the Pi) they just run.  Either way the results must
   be right.  ARM and Thumb code, on core 0 and (with MWC) on another
   core.  The list of places UnixLib fixed comes at exit.

   Copyright (c) 2026 Andrew Youll.  */

#define _GNU_SOURCE
#include <pthread.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <time.h>

static unsigned char buf[64] __attribute__ ((aligned (8)));
static int fails;

#define CHECK(c, ...) do { if (!(c)) { fails++; printf ("FAIL %s: ", where); \
  printf (__VA_ARGS__); putchar ('\n'); } } while (0)

static unsigned int
get32 (const unsigned char *p)
{
  return p[0] | (p[1] << 8) | (p[2] << 16) | ((unsigned int) p[3] << 24);
}

#define BODY								\
  {									\
    for (int i = 0; i < 64; i++)					\
      buf[i] = (unsigned char) (i * 29 + 7);				\
    unsigned char *p = buf + 1;					\
    unsigned int v, w;							\
    /* LDR at an odd address */						\
    __asm__ volatile ("ldr %0, [%1]" : "=r" (v) : "r" (p) : "memory");	\
    CHECK (v == get32 (p), "ldr %08x want %08x", v, get32 (p));	\
    /* LDR with writeback, post-indexed */				\
    unsigned char *q = buf + 5;					\
    __asm__ volatile ("ldr %0, [%1], #6" : "=r" (v), "+r" (q) : : "memory"); \
    CHECK (v == get32 (buf + 5) && q == buf + 11, "ldr post");	\
    /* STR at buf+3 */							\
    __asm__ volatile ("str %0, [%1]" : : "r" (0xA1B2C3D4u), "r" (buf + 3) \
		      : "memory");					\
    CHECK (get32 (buf + 3) == 0xA1B2C3D4u, "str %08x", get32 (buf + 3)); \
    /* STRH at an odd address (WebKit's case), LDRH, LDRSH */		\
    __asm__ volatile ("strh %0, [%1]" : : "r" (0x8765u), "r" (buf + 9)	\
		      : "memory");					\
    CHECK (buf[9] == 0x65 && buf[10] == 0x87, "strh");		\
    __asm__ volatile ("ldrh %0, [%1]" : "=r" (w) : "r" (buf + 9) : "memory"); \
    CHECK (w == 0x8765, "ldrh %x", w);					\
    __asm__ volatile ("ldrsh %0, [%1]" : "=r" (w) : "r" (buf + 9) : "memory"); \
    CHECK (w == 0xFFFF8765u, "ldrsh %x", w);				\
    /* neighbours untouched */						\
    CHECK (buf[8] == (unsigned char) (8 * 29 + 7)			\
	   && buf[11] == (unsigned char) (11 * 29 + 7), "neighbours");	\
  }

static void __attribute__ ((target ("arm"), noinline))
test_arm (const char *where)
BODY

static void __attribute__ ((target ("thumb"), noinline))
test_thumb (const char *where)
BODY

static double
per_access (void)
{
  clock_t t0 = clock ();
  unsigned int v = 0, s = 0;
  int n = 0;
  while (clock () - t0 < CLOCKS_PER_SEC / 2)
    {
      for (int i = 0; i < 100; i++)
	{
	  __asm__ volatile ("ldr %0, [%1]" : "=r" (v) : "r" (buf + 1) : "memory");
	  s += v;
	}
      n += 100;
    }
  return (double) (clock () - t0) / CLOCKS_PER_SEC / n * 1e6 + 0 * s;
}

static void *
worker (void *arg)
{
  (void) arg;
  test_arm ("ARM, thread");
  test_thumb ("Thumb, thread");
  printf ("thread: %.2f us per unaligned LDR\n", per_access ());
  return NULL;
}

int
main (void)
{
  test_arm ("ARM, core 0");
  test_thumb ("Thumb, core 0");
  printf ("core 0: %.2f us per unaligned LDR\n", per_access ());
  pthread_attr_t a;
  pthread_attr_init (&a);
  pthread_attr_setmwc_np (&a, 1);	/* another core, if MWC is there */
  pthread_t t;
  if (pthread_create (&t, &a, worker, NULL) == 0)
    pthread_join (t, NULL);
  else
    puts ("no thread");
  printf ("aligntest: %s (%d failed)\n", fails ? "FAIL" : "PASS", fails);
  return fails != 0;
}
