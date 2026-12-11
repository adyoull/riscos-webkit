/* Host test for pthread/stackcommit.c, __unixlib_commit_range
   (riscos-unixlib-web W1).  The range is mapped PROT_NONE; every touch
   faults, and the handler records the page and makes it accessible, as
   ARMEABISupport maps a stack page.  The commit must fault each page of
   [base, top) exactly once (page-aligned inwards), none outside, and
   keep the contents.  */
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#include <unixlib/local.h>

#define PG 4096
#define NPAGES 16
static unsigned char *region;
static int faults[NPAGES + 2];
static int stray, checks, failed;

static void on_segv (int sig, siginfo_t *si, void *ctx)
{
  (void) sig; (void) ctx;
  uintptr_t a = (uintptr_t) si->si_addr & ~(uintptr_t) (PG - 1);
  long i = ((long) a - (long) region) / PG;
  if (i < 0 || i >= NPAGES + 2)
    {
      stray++;
      _exit (2);
    }
  faults[i]++;
  mprotect ((void *) a, PG, PROT_READ | PROT_WRITE);
}

static void check (int ok, const char *what)
{
  checks++;
  if (!ok)
    {
      failed++;
      printf ("FAIL %s\n", what);
    }
}

/* Region: page 0 and page NPAGES+1 are outside guards; pages 1..NPAGES
   are the stack.  */
static void run (size_t lo_off, size_t hi_off, int first, int last, const char *what)
{
  memset (faults, 0, sizeof faults);
  for (int i = 0; i < NPAGES + 2; i++)
    {
      mprotect (region + i * PG, PG, PROT_READ | PROT_WRITE);
      memset (region + i * PG, 0x40 + i, PG);
    }
  mprotect (region, (NPAGES + 2) * PG, PROT_NONE);
  __unixlib_commit_range (region + lo_off, region + hi_off);
  int ok = 1;
  for (int i = 0; i < NPAGES + 2; i++)
    {
      int want = i >= first && i <= last;
      if (faults[i] != want)
	ok = 0;
    }
  char buf[160];
  snprintf (buf, sizeof buf, "%s: pages %d-%d each touched once, none outside", what, first, last);
  check (ok, buf);
  mprotect (region, (NPAGES + 2) * PG, PROT_READ | PROT_WRITE);
  ok = 1;
  for (int i = 0; i < NPAGES + 2; i++)
    for (int b = 0; b < PG; b++)
      if (region[i * PG + b] != 0x40 + i)
	ok = 0;
  snprintf (buf, sizeof buf, "%s: contents kept", what);
  check (ok, buf);
}

int main (void)
{
  struct sigaction sa;
  memset (&sa, 0, sizeof sa);
  sa.sa_sigaction = on_segv;
  sa.sa_flags = SA_SIGINFO;
  sigaction (SIGSEGV, &sa, NULL);
  sigaction (SIGBUS, &sa, NULL);
  region = mmap (NULL, (NPAGES + 2) * PG, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  if (region == MAP_FAILED)
    return 1;
  /* Whole pages 1..NPAGES.  */
  run (PG, (NPAGES + 1) * PG, 1, NPAGES, "aligned range");
  /* Unaligned ends: base rounds up, top rounds down (pages only partly
     in the range are left alone).  */
  run (PG + 100, (NPAGES + 1) * PG - 100, 2, NPAGES - 1, "unaligned ends");
  /* Empty and one-page ranges.  */
  run (5 * PG, 5 * PG, 1, 0, "empty range");
  run (5 * PG, 6 * PG, 5, 5, "one page");
  check (stray == 0, "no faults outside the region");
  printf ("stackcommit: %d checks, %d failed\n", checks, failed);
  return failed != 0;
}
