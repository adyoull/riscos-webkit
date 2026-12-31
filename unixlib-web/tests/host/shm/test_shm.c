/* Two programs at once in UnixLib's shared memory area (sys/shm-own.c), as
   with MWC: one task on core 0, another task's thread on a worker core.
   The area is real shared memory at a low address; the calls are fakes that
   note a page claimed twice.  */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <sched.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <ucontext.h>
#include <unistd.h>
#include "swis.h"
#include "../../../libunixlib/sys/shm-own.h"

#define BASE 0x30000000ul
#define PAGES (128 * 256)
#define PAGE 4096u
struct sys { int exists, removed; char name[64]; unsigned char claimed[PAGES]; int twice, unowned; };
static struct sys *sys;
void __pthread_disable_ints (void) {}
void __pthread_enable_ints (void) {}
void __unixlib_exit_trace (const char *a, int b) { }

void *
_swix (int swi, unsigned flags, ...)
{
  unsigned long r[10] = { 0 };
  va_list ap;
  va_start (ap, flags);
  for (int i = 0; i < 10; i++)
    if (flags & (1u << i))
      r[i] = (unsigned) va_arg (ap, unsigned long);
  if (swi == OS_ReadMonotonicTime)
    {
      struct timespec t;
      clock_gettime (CLOCK_MONOTONIC, &t);
      r[0] = t.tv_sec * 100 + t.tv_nsec / 10000000;
    }
  else if (swi == OS_Module)
    r[2] = r[0] == 6 ? (unsigned long) (unsigned) (unsigned long)
      mmap (0, 4096, 3, MAP_PRIVATE | MAP_ANONYMOUS | MAP_32BIT, -1, 0) : 0;
  else if (swi == OS_DynamicArea)
    switch (r[0])
      {
      case 0:
	strcpy (sys->name, (char *) r[8]);
	sys->exists++;
	r[1] = 7; r[3] = BASE;
	break;
      case 1: sys->exists = 0; sys->removed++; break;
      case 3: r[1] = (unsigned) r[1] == ~0u && sys->exists ? 7 : ~0u; break;
      case 21:
	for (unsigned *e = (unsigned *) r[2]; r[3]; e += 3, r[3]--)
	  {
	    if (e[1] == -2u && __atomic_exchange_n (&sys->claimed[e[0]], 1, __ATOMIC_SEQ_CST))
	      __atomic_add_fetch (&sys->twice, 1, __ATOMIC_SEQ_CST);
	    if (e[1] == -1u && !__atomic_exchange_n (&sys->claimed[e[0]], 0, __ATOMIC_SEQ_CST))
	      __atomic_add_fetch (&sys->unowned, 1, __ATOMIC_SEQ_CST);
	  }
	break;
      case 22: r[3] = 0; break;
      case 23: r[2] = r[2]; break;
      case 24: r[2] = 0; r[3] = BASE; r[8] = (unsigned long) sys->name; break;
      }
  for (int i = 0; i < 10; i++)
    if (flags & (1u << (31 - i)))
      *va_arg (ap, unsigned *) = r[i];
  va_end (ap);
  return 0;
}

#define HELD 6
static int rounds, who, bad;
static void
worker (void)
{
  struct { int fd; unsigned *p; unsigned words, tag; size_t len; } h[HELD];
  memset (h, 0, sizeof h);
  unsigned seed = 1 + who;
  int opens = 0, sizes = 0, maps = 0, spoilt = 0;
  for (int n = 0; n < rounds; n++)
    {
      int i = n % HELD;
      if (h[i].p)
	{
	  for (unsigned k = 0; k < h[i].words; k += 64)
	    if (h[i].p[k] != h[i].tag) { spoilt++; break; }

	  int res;
	  __unixlib_shm_own_munmap (h[i].p, h[i].len, &res);
	  __unixlib_shm_own_close (h[i].fd);
	  h[i].p = 0;
	}
      /* One object both use, by name: opened, copied, mapped, let go.  */
      int k1 = __unixlib_shm_own_open ("/keep", O_RDWR, 0600), res1;
      int k2 = __unixlib_shm_own_dup (k1);
      void *k = __unixlib_shm_own_mmap (PAGE, k2, 0);
      if (k1 < 0 || k2 < 0 || k == (void *) -1)
	opens++;
      __unixlib_shm_own_close (k1);
      __unixlib_shm_own_munmap (k, PAGE, &res1);
      __unixlib_shm_own_close (k2);
      char name[40];
      snprintf (name, sizeof name, "/WK2SharedMemory.%d.%d", who, n);
      int fd = __unixlib_shm_own_open (name, O_RDWR | O_CREAT | O_EXCL, 0600);
      if (fd < 0) { opens++; continue; }
      size_t len = (1 + rand_r (&seed) % 12) * PAGE;
      if (__unixlib_shm_own_ftruncate (fd, len)) { sizes++; __unixlib_shm_own_close (fd); continue; }
      void *p = __unixlib_shm_own_mmap (len, fd, 0);
      if (p == (void *) -1) { maps++; __unixlib_shm_own_close (fd); continue; }
      h[i].fd = fd; h[i].p = p; h[i].len = len; h[i].words = len / 4;
      h[i].tag = who << 28 | n;
      for (unsigned k = 0; k < h[i].words; k += 64) h[i].p[k] = h[i].tag;
    }
  __unixlib_shm_own_exit ();
  bad = opens + sizes + maps + spoilt;
  printf ("program %d: %d rounds: not opened %d, no size %d, not mapped %d, contents spoilt %d\n", who, rounds, opens, sizes, maps, spoilt);
  fflush (stdout);
}

/* Filled with large objects, there is still room for small ones.  */
static void
filler (void)
{
  int large = 0, small = 0;
  for (int i = 0; i < 200; i++)
    {
      char name[40];
      snprintf (name, sizeof name, "/fill.%d", i);
      int fd = __unixlib_shm_own_open (name, O_RDWR | O_CREAT, 0600);
      int full = large < i;
      if (__unixlib_shm_own_ftruncate (fd, full ? 100000 : 5701632) == 0)
	*(full ? &small : &large) += 1;
    }
  __unixlib_shm_own_exit ();
  printf ("filled: %d large objects, then %d small ones\n", large, small);
  fflush (stdout);
  bad = large < 18 || small < 60;
}

static void
on_low_stack (void (*work) (void))
{
  static ucontext_t back, c;
  getcontext (&c);
  c.uc_stack.ss_sp = mmap (0, 1 << 20, 3, MAP_PRIVATE | MAP_ANONYMOUS | MAP_32BIT, -1, 0);
  c.uc_stack.ss_size = 1 << 20;
  c.uc_link = &back;
  makecontext (&c, work, 0);
  swapcontext (&back, &c);
}

static volatile int *ready;
static void
browser (void)
{
  int fd = __unixlib_shm_own_open ("/keep", O_RDWR | O_CREAT, 0600);
  __unixlib_shm_own_ftruncate (fd, PAGE);
  ready[0] = 1;
  while (!ready[1])
    usleep (1000);
  __unixlib_shm_own_exit ();
}

int
main (int argc, char **argv)
{
  rounds = argc > 1 ? atoi (argv[1]) : 200000;
  sys = mmap (0, sizeof *sys, 3, MAP_SHARED | MAP_ANONYMOUS | MAP_32BIT, -1, 0);
  if (mmap ((void *) BASE, (size_t) PAGES * PAGE, 3, MAP_SHARED | MAP_ANONYMOUS | MAP_FIXED, -1, 0) != (void *) BASE)
    return 2;
  /* The browser's task: it makes the area, and is the last to go.  */
  ready = mmap (0, 4096, 3, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
  pid_t first = fork ();
  if (!first)
    {
      on_low_stack (browser);
      _exit (0);
    }
  while (!ready[0])
    usleep (1000);
  pid_t pid[2];
  for (int i = 0; i < 2; i++)
    if (!(pid[i] = fork ()))
      {
	who = i + 1;
	on_low_stack (worker);
	_exit (bad != 0);
      }
  int fails = 0;
  for (int i = 0; i < 2; i++)
    {
      int st;
      waitpid (pid[i], &st, 0);
      fails += st != 0;
    }
  pid_t f = fork ();
  if (!f)
    {
      on_low_stack (filler);
      _exit (bad != 0);
    }
  int fst;
  waitpid (f, &fst, 0);
  fails += fst != 0;
  ready[1] = 1;
  waitpid (first, 0, 0);
  int left = 0;
  for (unsigned i = 0; i < PAGES; i++)
    left += sys->claimed[i];
  printf ("area removed %d time(s), %d pages left claimed\n", sys->removed, left);
  fails += sys->removed != 1 || left;
  printf ("pages claimed twice %d, given back unclaimed %d\n", sys->twice, sys->unowned);
  fails += sys->twice || sys->unowned;
  puts (fails ? "FAILED" : "ok");
  return fails != 0;
}
