/* thumbtest: can a RISC OS program run Thumb-2 code safely?
   (riscos-unixlib-web, 2026-10-12)

   WebKit's JavaScript JIT on 32-bit ARM generates Thumb-2 only (its ARM
   backend was removed in 2018).  RISC OS doesn't use Thumb itself, and
   the PRM says data aborts from Thumb are passed straight to the abort
   environment handler.  This finds out, part by part, what works:

     interwork  Thumb-2 code calls C (ARM) code with BLX and comes back.
     preempt    3 Thumb-2 and 2 ARM threads run register- and flag-heavy
                loops (IT blocks, VFP, stack) while UnixLib's ticker
                switches between them; every result must match.
     jit        Thumb-2 and ARM code copied into static, malloc and mmap
                memory, made runnable with OS_SynchroniseCodeAreas, run,
                changed, run again (the second run must see the change);
                also static, malloc and a plain dynamic area, for
                information (Iris's JIT is said to be off because its
                dynamic-area heap couldn't run Thumb-2).
     wimp       Thumb-2 threads keep running and stay correct while the
                program calls Wimp_Poll (other tasks paged in and out).
     stack      stacks mapped up front (riscos-unixlib-web W1:
                __unixlib_commit_stacks, __unixlib_stack_commit), then
                touched deep down from Thumb-2 and ARM, in new threads
                and on the main thread.
     stacklazy  Thumb-2 touching a never-used stack page with nothing
                committed (stopped the program on the Pi, 2026-10-21).
     fault [arm|thumb]  a load from unmapped memory: reported as a
                signal?  One mode per run; the handler exits.
     all        interwork, preempt, jit.

     thumbtest <test> [-n iterations]

   "stacklazy" and "fault" may stop the program (that is part of what they
   find out), so each has its own Obey file.  Results go to the screen
   and are appended to <Wimp$ScrapDir>.ThumbTest.

   Also builds for arm-linux-gnueabihf (qemu-arm) to check the test
   itself; "wimp" is RISC OS only there.  */
#include <pthread.h>
#include <setjmp.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#ifdef __riscos__
#include <kernel.h>
#include <swis.h>
#endif

typedef uint32_t (*cb_fn) (uint32_t);
typedef uint32_t (*spin_fn) (uint32_t, uint32_t, volatile uint32_t *);
typedef uint32_t (*jit_fn) (uint32_t, uint32_t, cb_fn);
typedef uint32_t (*probe_fn) (uint32_t, uint32_t);
typedef uint32_t (*load_fn) (const volatile uint32_t *);

extern uint32_t a_interwork (uint32_t, cb_fn), t_interwork (uint32_t, cb_fn);
extern uint32_t a_spin (uint32_t, uint32_t, volatile uint32_t *);
extern uint32_t t_spin (uint32_t, uint32_t, volatile uint32_t *);
extern uint32_t a_stack_probe (uint32_t, uint32_t);
extern uint32_t t_stack_probe (uint32_t, uint32_t);
extern uint32_t a_load (const volatile uint32_t *);
extern uint32_t t_load (const volatile uint32_t *);
extern void a_jit_tpl (void), t_jit_tpl (void);
extern const char a_jit_tpl_end[], t_jit_tpl_end[];

static FILE *logf;
static int failures;

static void say (const char *fmt, ...)
{
  va_list ap;
  va_start (ap, fmt);
  vprintf (fmt, ap);
  va_end (ap);
  fflush (stdout);
  if (logf)
    {
      va_start (ap, fmt);
      vfprintf (logf, fmt, ap);
      va_end (ap);
      fflush (logf);
    }
}

static void result (int ok, const char *what)
{
  say ("%s %s\n", ok ? "PASS" : "FAIL", what);
  if (!ok)
    failures++;
}

static double now (void)
{
  struct timespec ts;
  clock_gettime (CLOCK_MONOTONIC, &ts);
  return ts.tv_sec + ts.tv_nsec / 1e9;
}

/* ---------------------------------------------------------------- */
/* interwork */

static uint32_t cb (uint32_t x)
{
  return x * 33 + 7;
}

static uint32_t c_interwork (uint32_t n)
{
  uint32_t acc = 0x12345678;
  for (uint32_t i = 0; i < n; i++)
    {
      acc = cb (acc + i);
      if (acc & 1)
	acc ^= 0x9E3779B9;
    }
  return acc;
}

static void test_interwork (void)
{
  say ("-- interwork: Thumb-2 calling C (ARM) and back\n");
  int thumb = ((uintptr_t) t_interwork & 1) != 0;
  int arm = ((uintptr_t) a_interwork & 1) == 0;
  result (thumb && arm, "t_ functions are Thumb (address bit 0 set), a_ are ARM");
  uint32_t c = c_interwork (100000);
  uint32_t a = a_interwork (100000, cb);
  uint32_t t = t_interwork (100000, cb);
  say ("     C %08X  ARM %08X  Thumb-2 %08X\n", c, a, t);
  result (a == c && t == c, "100000 calls from Thumb-2 into C, same result as ARM and C");
}

/* ---------------------------------------------------------------- */
/* preempt */

#define NTHREADS 5
static const int kind[NTHREADS] = { 1, 0, 1, 0, 1 };	/* 1 = Thumb-2 */
static uint32_t iters = 40000000;

struct job
{
  int k;
  uint32_t seed, result;
  volatile uint32_t progress;
  double t0, t1;
};

static void *spin_thread (void *arg)
{
  struct job *j = arg;
  spin_fn f = kind[j->k] ? t_spin : a_spin;
  j->t0 = now ();
  j->result = f (j->seed, iters, &j->progress);
  j->t1 = now ();
  return NULL;
}

/* Expected results, worked out by the ARM copy on the main thread.  */
static uint32_t expected[NTHREADS];

static void work_out_expected (void)
{
  volatile uint32_t p;
  double t = now ();
  for (int k = 0; k < NTHREADS; k++)
    expected[k] = a_spin (0xC0DE0000 + k, iters, &p);
  say ("     expected results worked out in %.1f s (ARM, one thread)\n", now () - t);
  uint32_t t0 = t_spin (0xC0DE0000, iters, &p);
  say ("     ARM %08X  Thumb-2 %08X (seed 0, one thread)\n", expected[0], t0);
  result (t0 == expected[0], "Thumb-2 loop gives the ARM result on one thread");
}

/* Start the threads; while they run, call poll () (if any) and sample
   their progress.  Returns 1 if a sample saw every thread part way
   through, all at once (they were taking turns).  */
static int run_threads (struct job *jobs, void (*poll) (void), int *samples)
{
  pthread_t th[NTHREADS];
  pthread_attr_t attr;
  pthread_attr_init (&attr);
  pthread_attr_setstacksize (&attr, 256 * 1024);
  for (int k = 0; k < NTHREADS; k++)
    {
      jobs[k].k = k;
      jobs[k].seed = 0xC0DE0000 + k;
      jobs[k].progress = iters;
      jobs[k].t0 = jobs[k].t1 = 0;
      if (pthread_create (&th[k], &attr, spin_thread, &jobs[k]))
	{
	  say ("     pthread_create failed\n");
	  return -1;
	}
    }
  int interleaved = 0, n = 0, done = 0;
  while (!done)
    {
      if (poll)
	poll ();
      else
	usleep (20000);
      done = 1;
      int all_mid = 1;
      for (int k = 0; k < NTHREADS; k++)
	{
	  uint32_t p = jobs[k].progress;
	  if (jobs[k].t1 == 0)
	    done = 0;
	  if (p == 0 || p == iters)
	    all_mid = 0;
	}
      if (all_mid)
	interleaved = 1;
      n++;
    }
  for (int k = 0; k < NTHREADS; k++)
    pthread_join (th[k], NULL);
  *samples = n;
  return interleaved;
}

static int check_jobs (struct job *jobs)
{
  int ok = 1;
  for (int k = 0; k < NTHREADS; k++)
    {
      int good = jobs[k].result == expected[k];
      say ("     thread %d %-7s %08X %s (%.1f s)\n", k,
	   kind[k] ? "Thumb-2" : "ARM", jobs[k].result,
	   good ? "right" : "WRONG", jobs[k].t1 - jobs[k].t0);
      ok &= good;
    }
  return ok;
}

static void test_preempt (void)
{
  say ("-- preempt: %d threads (3 Thumb-2, 2 ARM), %u iterations each\n",
       NTHREADS, iters);
  work_out_expected ();
  struct job jobs[NTHREADS];
  int samples = 0;
  double t = now ();
  int il = run_threads (jobs, NULL, &samples);
  say ("     ran in %.1f s, %d samples\n", now () - t, samples);
  result (il >= 0 && check_jobs (jobs),
	  "every thread's result right after being switched in and out");
  if (il > 0)
    result (1, "threads took turns (all part way through at one sample)");
  else
    say ("WARN threads never seen all part way through at once: switching not shown\n");
}

/* ---------------------------------------------------------------- */
/* wimp */

#ifdef __riscos__
static int polls;

static void wimp_poll (void)
{
  int block[64], reason;
  /* Mask 0: null events wanted, so this returns at once if nothing else
     wants the machine, and other tasks get turns in between.  */
  _swix (Wimp_Poll, _INR(0,1) | _OUT(0), 0, block, &reason);
  polls++;
}

static void test_wimp (void)
{
  say ("-- wimp: Thumb-2 threads while the program calls Wimp_Poll\n");
  work_out_expected ();
  int handle;
  static const int msgs[] = { 0 };
  if (_swix (Wimp_Initialise, _INR(0,3) | _OUT(1), 310, 0x4B534154,
	     "ThumbTest", msgs, &handle))
    {
      result (0, "Wimp_Initialise");
      return;
    }
  struct job jobs[NTHREADS];
  int samples = 0;
  double t = now ();
  int il = run_threads (jobs, wimp_poll, &samples);
  double el = now () - t;
  _swix (Wimp_CloseDown, _INR(0,1), handle, 0x4B534154);
  say ("     ran in %.1f s, %d calls to Wimp_Poll\n", el, polls);
  result (il >= 0 && check_jobs (jobs),
	  "every thread's result right with Wimp_Poll in between");
  if (il <= 0)
    say ("WARN threads never seen all part way through at once\n");
}
#endif

/* ---------------------------------------------------------------- */
/* Catching faults (jit and fault) */

static sigjmp_buf jb;
static volatile int caught;

static void on_fault (int sig)
{
  caught = sig;
  siglongjmp (jb, 1);
}

static void catch_faults (int on)
{
  signal (SIGSEGV, on ? on_fault : SIG_DFL);
  signal (SIGILL, on ? on_fault : SIG_DFL);
  signal (SIGBUS, on ? on_fault : SIG_DFL);
}

/* ---------------------------------------------------------------- */
/* jit */

static uint32_t helper (uint32_t x)
{
  return x ^ 0x5A5A5A5A;
}

static void sync_code (void *p, size_t len)
{
#ifdef __riscos__
  uintptr_t lo = (uintptr_t) p & ~3u;
  uintptr_t hi = ((uintptr_t) p + len - 1) & ~3u;
  _swix (OS_SynchroniseCodeAreas, _INR(0,2), 1, lo, hi);
#else
  __builtin___clear_cache ((char *) p, (char *) p + len);
#endif
}

/* Copy the ARM or Thumb-2 template into buf, set K, run it.  */
static int jit_one (unsigned char *buf, int thumb, const char *where, int counts)
{
  const char *volatile start = (const char *) ((uintptr_t) (thumb ? (void *) t_jit_tpl
						   : (void *) a_jit_tpl) & ~1u);
  const char *end = thumb ? t_jit_tpl_end : a_jit_tpl_end;
  size_t len = end - start;
  volatile int ok = 1;
  for (volatile int round = 0; round < 2; round++)
    {
      uint32_t k = round ? 0x0BADC0DE : 0x00012345;
      memcpy (buf, start, len);
      memcpy (buf + len - 4, &k, 4);
      sync_code (buf, len);
      jit_fn f = (jit_fn) ((uintptr_t) buf | (thumb ? 1 : 0));
      volatile uint32_t got = 0;
      caught = 0;
      catch_faults (1);
      if (sigsetjmp (jb, 1) == 0)
	got = f (1234, 5678, helper);
      catch_faults (0);
      if (caught)
	{
	  say ("     %s %s: signal %d when run (memory not executable?)\n",
	       thumb ? "Thumb-2" : "ARM", where, caught);
	  ok = 0;
	  break;
	}
      uint32_t want = helper (1234u * 5678u + k) + k;
      if (got != want)
	{
	  say ("     %s %s round %d: got %08X, wanted %08X\n", thumb ? "Thumb-2" : "ARM",
	       where, round + 1, got, want);
	  ok = 0;
	}
    }
  char what[96];
  snprintf (what, sizeof what, "%s code made at run time in %s memory, run, changed, run again",
	    thumb ? "Thumb-2" : "ARM", where);
  if (counts)
    result (ok, what);
  else
    say ("INFO %s: %s\n", what, ok ? "works" : "doesn't work");
  return ok;
}

static unsigned char static_buf[256] __attribute__ ((aligned (64)));

static void test_jit (void)
{
  say ("-- jit: code written at run time\n");
  void *mm = mmap (NULL, 65536, PROT_READ | PROT_WRITE | PROT_EXEC,
		   MAP_PRIVATE | MAP_ANON, -1, 0);
  if (mm == MAP_FAILED)
    say ("WARN mmap with PROT_EXEC refused: not tried\n");
  else
    {
      say ("     mmap memory at %p\n", mm);
      jit_one (mm, 0, "mmap PROT_EXEC", 1);
      jit_one (mm, 1, "mmap PROT_EXEC", 1);
      munmap (mm, 65536);
    }
  /* JavaScriptCore uses mmap, so only that counts.  Static and malloc
     memory are for information (on Linux they aren't executable).  */
  jit_one (static_buf, 0, "static (application space)", 0);
  jit_one (static_buf, 1, "static (application space)", 0);
  unsigned char *m = malloc (256 + 63);
  unsigned char *ma = (unsigned char *) (((uintptr_t) m + 63) & ~63u);
  say ("     malloc memory at %p\n", (void *) ma);
  jit_one (ma, 0, "malloc", 0);
  jit_one (ma, 1, "malloc", 0);
  free (m);
#ifdef __riscos__
  /* A plain dynamic area of our own (Iris is said to have turned its JIT
     off because Thumb-2 code wouldn't run from its dynamic-area heap).  */
  int num, base;
  if (_swix (OS_DynamicArea, _INR(0,8) | _OUT(1) | _OUT(3), 0, -1, 65536, -1,
	     0x80, 65536, 0, -1, "ThumbTest JIT", &num, &base))
    say ("WARN couldn't make a dynamic area: not tried\n");
  else
    {
      say ("     dynamic area %d at &%08X\n", num, (unsigned) base);
      jit_one ((unsigned char *) base, 0, "a plain dynamic area", 0);
      jit_one ((unsigned char *) base, 1, "a plain dynamic area", 0);
      _swix (OS_DynamicArea, _INR(0,1), 1, num);
    }
#endif
}

/* ---------------------------------------------------------------- */
/* stack */

static const uint32_t depths[] = { 16384, 65536, 262144, 524288, 1048576, 1572864 };
#define NDEPTHS (sizeof depths / sizeof depths[0])

static void *probe_thread (void *arg)
{
  probe_fn f = (probe_fn) arg;
  int thumb = ((uintptr_t) f & 1) != 0;
  for (unsigned i = 0; i < NDEPTHS; i++)
    {
      say ("     %s touching %u KB below the stack pointer ... ",
	   thumb ? "Thumb-2" : "ARM", depths[i] / 1024);
      uint32_t v = 0xA5000000 + i;
      uint32_t got = f (depths[i], v);
      say ("%s\n", got == v ? "ok" : "WRONG VALUE");
      if (got != v)
	return (void *) 1;
    }
  return NULL;
}

static void probe_in_new_thread (probe_fn f, const char *what)
{
  pthread_t th;
  pthread_attr_t attr;
  void *ret = (void *) 1;
  pthread_attr_init (&attr);
  pthread_attr_setstacksize (&attr, 2 * 1024 * 1024);
  if (pthread_create (&th, &attr, probe_thread, (void *) f) == 0)
    pthread_join (th, &ret);
  result (ret == NULL, what);
}

#ifdef __riscos__
#include <unixlib/local.h>
#endif
/* riscos-unixlib-web W1: when non-zero, every new thread's stack is
   mapped in full when it's made.  Read at pthread_create.  */
int __unixlib_commit_stacks = 0;

/* Touch the main thread's stack from Thumb-2, as deep as it goes.  */
static void probe_main (void)
{
#ifdef __riscos__
  int here, handle = 0, base = 0, top = 0;
  if (_swix (0x59D02 /* ARMEABISupport_StackOp */, _INR(0,1) | _OUT(1), 2, &here, &handle)
      || !handle
      || _swix (0x59D02, _INR(0,1) | _OUTR(1,2), 3, handle, &base, &top))
    {
      say ("WARN main stack bounds unknown: not tried\n");
      return;
    }
  uint32_t room = (uint32_t) ((uintptr_t) &here - (uintptr_t) base);
  say ("     main stack &%08X-&%08X, %u KB below here\n", base, top, room / 1024);
  int ok = 1;
  for (uint32_t d = 16384; d + 16384 < room; d *= 2)
    {
      say ("     Thumb-2 touching %u KB below the main stack pointer ... ", d / 1024);
      uint32_t got = t_stack_probe (d, 0x5A000000 + d);
      say ("%s\n", got == 0x5A000000 + d ? "ok" : "WRONG VALUE");
      ok &= got == 0x5A000000 + d;
    }
  result (ok, "Thumb-2 touches the main stack after __unixlib_stack_commit");
#endif
}

static void test_stack (void)
{
  say ("-- stack: stacks mapped up front (__unixlib_commit_stacks,\n"
       "   __unixlib_stack_commit), then touched from Thumb-2\n");
  __unixlib_commit_stacks = 1;
#ifdef __riscos__
  result (__unixlib_stack_commit () == 0, "__unixlib_stack_commit on the main thread");
#endif
  probe_in_new_thread (t_stack_probe, "Thumb-2 touches deep pages of a committed 2 MB thread stack");
  probe_in_new_thread (a_stack_probe, "ARM touches deep pages of a committed 2 MB thread stack");
  probe_main ();
}

/* The case the commit avoids: Thumb-2 touching a stack page that was
   never used.  Stopped the program on the Pi (2026-10-21).  */
static void test_stack_lazy (void)
{
  say ("-- stacklazy: never-used stack pages touched from Thumb-2 (not committed)\n");
  say ("   (stopped the program on the Pi 4, 2026-10-21; if it stops, that's the known gap)\n");
  __unixlib_commit_stacks = 0;
  probe_in_new_thread (t_stack_probe, "Thumb-2 touches never-used pages of a 2 MB thread stack");
}

/* ---------------------------------------------------------------- */
/* fault */

static const volatile uint32_t *unmapped_address (void)
{
#ifdef __riscos__
  /* A dynamic area made and removed again: its address is unmapped.  */
  int num, base;
  if (_swix (OS_DynamicArea, _INR(0,8) | _OUT(1) | _OUT(3), 0, -1, 4096, -1,
	     0x80, 4096, 0, -1, "ThumbTest fault", &num, &base))
    return NULL;
  _swix (OS_DynamicArea, _INR(0,1), 1, num);
  return (const volatile uint32_t *) base;
#else
  void *p = mmap (NULL, 4096, PROT_READ, MAP_PRIVATE | MAP_ANON, -1, 0);
  munmap (p, 4096);
  return p;
#endif
}

/* UnixLib's data abort path doesn't expect a signal handler to return
   or jump back out (signal/_signal.s), so this records the signal and
   exits; each mode is its own run.  */
static const char *fault_mode;

static void on_fault_exit (int sig)
{
  say ("PASS load from unmapped memory in %s reported as signal %d%s\n",
       fault_mode, sig, sig == SIGSEGV ? " (SIGSEGV)" : "");
  say ("thumbtest fault %s: done\n\n", fault_mode);
  if (logf)
    fclose (logf);
  _exit (0);
}

static void test_fault (const char *mode)
{
  int thumb = mode && !strcmp (mode, "thumb");
  load_fn f = thumb ? t_load : a_load;
  fault_mode = thumb ? "Thumb-2" : "ARM";
  say ("-- fault %s: a load from unmapped memory\n", fault_mode);
  say ("   (if this stops without a PASS line, send the screen)\n");
  const volatile uint32_t *p = unmapped_address ();
  if (!p)
    {
      say ("WARN couldn't find an unmapped address\n");
      return;
    }
  say ("     %s loading from &%08X (unmapped) ...\n", fault_mode, (unsigned) (uintptr_t) p);
  signal (SIGSEGV, on_fault_exit);
  signal (SIGBUS, on_fault_exit);
  signal (SIGILL, on_fault_exit);
  uint32_t v = f (p);
  result (0, "load from unmapped memory reported (it read without a fault)");
  say ("     read %08X\n", v);
}

/* ---------------------------------------------------------------- */

int main (int argc, char **argv)
{
  const char *test = argc > 1 ? argv[1] : "all";
  for (int i = 2; i + 1 < argc; i++)
    if (strcmp (argv[i], "-n") == 0)
      iters = strtoul (argv[++i], NULL, 0);
#ifdef __riscos__
  logf = fopen ("<Wimp$ScrapDir>.ThumbTest", "a");
#endif
  say ("thumbtest %s (riscos-unixlib-web %s)\n", test, THUMBTEST_VERSION);
  if (!strcmp (test, "interwork") || !strcmp (test, "all"))
    test_interwork ();
  if (!strcmp (test, "preempt") || !strcmp (test, "all"))
    test_preempt ();
  if (!strcmp (test, "jit") || !strcmp (test, "all"))
    test_jit ();
#ifdef __riscos__
  if (!strcmp (test, "wimp"))
    test_wimp ();
#endif
  if (!strcmp (test, "stack"))
    test_stack ();
  if (!strcmp (test, "stacklazy"))
    test_stack_lazy ();
  if (!strcmp (test, "fault"))
    test_fault (argc > 2 ? argv[2] : "arm");
  say ("thumbtest %s: %s\n\n", test, failures ? "FAILED" : "all passed");
  if (logf)
    fclose (logf);
  return failures ? 1 : 0;
}
