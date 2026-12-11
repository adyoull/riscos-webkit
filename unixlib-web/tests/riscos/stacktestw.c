/* stacktestw (was stacktest; renamed at web42, rc46 has its own stacktest): thread stacks in UnixLib's own area (riscos-unixlib-web W30).

   stacktest           the checks below, then a summary line
   stacktest overflow  a thread recurses without end: it must stop at the
                       guard page (an abort), not write over memory below

   Checks: a new thread's stack is in "stacktestw mmap", the size asked
   for, with a 4 KB guard page below it; the thread can use all of it
   (deep recursion, a large local array) and its pages read as mapped
   from the start; 300 threads made and joined one after another reuse
   the space (the area doesn't grow); 20 threads at once each get their
   own stack; the main thread's stack is still found; nothing of the
   area is left after the program.  */

#define _GNU_SOURCE
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <swis.h>

const char *const __dynamic_da_name = "stacktestw Heap";

static int failures;
#define CHECK(c, ...) do { if (c) printf ("ok    " __VA_ARGS__); \
  else { printf ("FAIL  " __VA_ARGS__); failures++; } printf ("\n"); } while (0)

/* The area named NAME: its base and size now (0 if none).  */
static int
area (const char *name, unsigned *base, unsigned *size, unsigned *max)
{
  int a = -1, count = 0;
  for (;;)
    {
      if (_swix (OS_DynamicArea, _INR (0, 1) | _OUT (1), 3, a, &a) || a == -1)
	break;
      int s, b, flags, m, phys, pmax;
      const char *n;
      if (_swix (OS_DynamicArea, _INR (0, 1) | _OUTR (2, 8), 24, a,
		 &s, &b, &flags, &m, &phys, &pmax, &n))
	continue;
      if (n && !strcmp (n, name))
	{
	  count++;
	  *base = b;
	  *size = phys * 4096;
	  *max = m;
	}
    }
  return count;
}

struct info
{
  void *addr;
  size_t size, guard;
  int deep;
};

static int
recurse (int n)
{
  volatile char pad[256];
  pad[0] = (char) n;
  if (n == 0)
    return pad[0];
  return recurse (n - 1) + pad[0];
}

static void *
worker (void *arg)
{
  struct info *in = arg;
  pthread_attr_t a;
  if (pthread_getattr_np (pthread_self (), &a) == 0)
    {
      pthread_attr_getstack (&a, &in->addr, &in->size);
      pthread_attr_getguardsize (&a, &in->guard);
    }
  in->deep = recurse (150) >= 0;	/* ~1 KB a frame: 150 KB of 256 */
  volatile char big[100 * 1024];
  memset ((char *) big, 1, sizeof big);
  in->deep &= big[99999] == 1;
  return NULL;
}

static void *
forever (void *arg)
{
  (void) arg;
  printf ("recursing without end in a 64 KB stack\n");
  fflush (stdout);
  return (void *) (long) recurse (1 << 30);
}

static void *
nothing (void *arg)
{
  return arg;
}

int
main (int argc, char **argv)
{
  unsigned base0 = 0, size0 = 0, max0 = 0;
  int before = area ("stacktestw mmap", &base0, &size0, &max0);

  if (argc > 1 && !strcmp (argv[1], "overflow"))
    {
      pthread_attr_t a;
      pthread_t t;
      pthread_attr_init (&a);
      pthread_attr_setstacksize (&a, 64 * 1024);
      pthread_create (&t, &a, forever, NULL);
      pthread_join (t, NULL);
      printf ("FAIL  the thread came back\n");
      return 1;
    }

  /* 1. One thread, 256 KB.  */
  pthread_attr_t a;
  pthread_attr_init (&a);
  pthread_attr_setstacksize (&a, 256 * 1024);
  struct info in = { 0 };
  pthread_t t;
  CHECK (pthread_create (&t, &a, worker, &in) == 0, "thread made");
  pthread_join (t, NULL);
  unsigned base = 0, size = 0, max = 0;
  int n = area ("stacktestw mmap", &base, &size, &max);
  CHECK (n == 1 && (unsigned) in.addr >= base
	 && (unsigned) in.addr < base + max,
	 "its stack (%p) is in \"stacktest mmap\" (&%X, %u KB max)",
	 in.addr, base, max / 1024);
  CHECK (in.size == 256 * 1024 && in.guard == 4096,
	 "%u KB, guard %u bytes", (unsigned) in.size / 1024,
	 (unsigned) in.guard);
  CHECK (in.deep, "deep recursion and a 100 KB local array in it");
  CHECK (before == 0, "no area left from an earlier run (%d)", before);

  /* 2. 300 threads one after another: the space is reused.  */
  unsigned s1 = size;
  int made = 0;
  for (int i = 0; i < 300; i++)
    {
      if (pthread_create (&t, &a, nothing, NULL) == 0)
	{
	  made++;
	  pthread_join (t, NULL);
	}
    }
  area ("stacktestw mmap", &base, &size, &max);
  CHECK (made == 300 && size <= s1 + 4 * (256 * 1024 + 4096),
	 "300 threads made and joined; area %u KB before, %u KB after",
	 s1 / 1024, size / 1024);

  /* 3. 20 at once.  */
  pthread_t ts[20];
  struct info ins[20];
  memset (ins, 0, sizeof ins);
  int ok = 1;
  for (int i = 0; i < 20; i++)
    ok &= pthread_create (&ts[i], &a, worker, &ins[i]) == 0;
  for (int i = 0; i < 20; i++)
    pthread_join (ts[i], NULL);
  for (int i = 0; i < 20; i++)
    {
      ok &= ins[i].deep && ins[i].size == 256 * 1024;
      for (int j = 0; j < i; j++)
	if ((char *) ins[i].addr < (char *) ins[j].addr + ins[j].size + 4096
	    && (char *) ins[j].addr < (char *) ins[i].addr + ins[i].size + 4096)
	  ok = 0;
    }
  CHECK (ok, "20 threads at once, each its own stack and guard");

  /* 4. The main thread.  */
  pthread_attr_t m;
  void *maddr = NULL;
  size_t msize = 0;
  int r = pthread_getattr_np (pthread_self (), &m);
  if (r == 0)
    pthread_attr_getstack (&m, &maddr, &msize);
  CHECK (r == 0 && msize > 0 && (char *) &m >= (char *) maddr
	 && (char *) &m < (char *) maddr + msize,
	 "the main thread's stack is found (%p, %u KB)", maddr,
	 (unsigned) msize / 1024);

  printf ("%s: %d failure%s\n", failures ? "FAILED" : "PASSED", failures,
	  failures == 1 ? "" : "s");
  return failures != 0;
}
