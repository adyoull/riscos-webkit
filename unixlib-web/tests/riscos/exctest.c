/* exctest: do LDREX/STREX succeed on the memory a program can have?
   (Strada 20 Dec 2026: wasm i32.atomic.rmw.add never finished, on the Pi 4
   and on the ARMX6.) For malloc'd memory and anonymous mmap memory (where
   JSC's wasm memory comes from), on the main thread and on a pthread
   (an MWC worker core when MWC is loaded): an LDREX / ADD / STREX loop
   that gives up after a million failed STREXes and says how many failed.
   Also LDREXD/STREXD. Prints one line each and a summary.  */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <sys/mman.h>
#include <pthread.h>

#define LIMIT 1000000u

/* returns the number of failed STREXes before one succeeded (LIMIT: never) */
static unsigned
add32 (volatile uint32_t *p, uint32_t v)
{
  unsigned fails = 0;
  for (;;)
    {
      uint32_t old, status;
      __asm__ volatile ("ldrex %0, [%2]\n\t"
			"add %0, %0, %3\n\t"
			"strex %1, %0, [%2]"
			: "=&r" (old), "=&r" (status)
			: "r" (p), "r" (v)
			: "memory");
      if (!status)
	return fails;
      if (++fails >= LIMIT)
	return fails;
    }
}

static unsigned
add64 (volatile uint64_t *p, uint32_t v)
{
  unsigned fails = 0;
  for (;;)
    {
      uint32_t lo, hi, status;
      __asm__ volatile ("ldrexd %0, %1, [%3]\n\t"
			"adds %0, %0, %4\n\t"
			"adc %1, %1, #0\n\t"
			"strexd %2, %0, %1, [%3]"
			: "=&r" (lo), "=&r" (hi), "=&r" (status)
			: "r" (p), "r" (v)
			: "memory", "cc");
      if (!status)
	return fails;
      if (++fails >= LIMIT)
	return fails;
    }
}

static int bad;

static void
run (const char *where, const char *kind, void *mem)
{
  volatile uint32_t *w = mem;
  volatile uint64_t *d = (volatile uint64_t *) ((char *) mem + 8);
  *w = 5;
  *d = 0xFFFFFFFFull;
  unsigned f32 = 0, f64 = 0;
  for (int k = 0; k < 1000; k++)
    {
      unsigned f = add32 (w, 1);
      if (f > f32) f32 = f;
      f = add64 (d, 1);
      if (f > f64) f64 = f;
      if (f32 >= LIMIT || f64 >= LIMIT)
	break;
    }
  int ok = *w == 1005 && *d == 0xFFFFFFFFull + 1000 && f32 < LIMIT && f64 < LIMIT;
  if (!ok)
    bad++;
  printf ("%-11s %-24s %p: 32-bit %s (most fails in a row %u), 64-bit %s (%u); value %u, %llu: %s\n",
	  where, kind, mem, f32 >= LIMIT ? "NEVER succeeded" : "ok", f32,
	  f64 >= LIMIT ? "NEVER succeeded" : "ok", f64,
	  (unsigned) *w, (unsigned long long) *d, ok ? "PASS" : "FAIL");
  fflush (stdout);
}

static void *mem_malloc, *mem_mmap, *mem_mmap_shared;

static void
all (const char *where)
{
  run (where, "malloc", mem_malloc);
  run (where, "mmap anonymous private", mem_mmap);
  run (where, "mmap anonymous shared", mem_mmap_shared);
}

static void *
thread (void *arg)
{
  (void) arg;
  all ("pthread");
  return NULL;
}

int
main (void)
{
  mem_malloc = malloc (4096 + 64); mem_malloc = (void *) (((uintptr_t) mem_malloc + 63) & ~(uintptr_t) 63);
  mem_mmap = mmap (NULL, 65536, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
  mem_mmap_shared = mmap (NULL, 65536, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANON, -1, 0);
  if (!mem_malloc || mem_mmap == MAP_FAILED || mem_mmap_shared == MAP_FAILED)
    {
      printf ("exctest: memory: malloc %p mmap %p shared %p\n", mem_malloc, mem_mmap, mem_mmap_shared);
      return 1;
    }
  memset (mem_malloc, 0, 4096);
  all ("main thread");
  pthread_t t;
  if (pthread_create (&t, NULL, thread, NULL) == 0)
    pthread_join (t, NULL);
  else
    printf ("exctest: no pthread\n");
  printf ("exctest: %s\n", bad ? "FAIL" : "PASS");
  return bad != 0;
}
