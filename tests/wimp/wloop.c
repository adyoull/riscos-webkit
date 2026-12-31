/* Copyright (C) 2026 Andrew Youll. BSD-2-Clause: see LICENSE. */
/* What makes a Wimp task slow to switch to?  Three of these run at once
   and each counts the null events it gets in 10 s (Wimp_Poll), or the
   wake-ups from a 2 cs Wimp_PollIdle.
     wloop MODE
   MODE is a sum of: 1 floating point (VFP) in every pass; 2 a second
   thread, waiting on a condition; 4 a third thread, in select() on a
   socket; 16 sleep 2 cs in the Wimp (Wimp_PollIdle) instead of polling;
   32 touch 100 MB of heap first; 64 read 1000 pages spread over 64 MB
   of the program's own memory (its slot) in every pass, as a big program
   does just by running; 128 the same in memory from mmap (a dynamic
   area, which stays put when the Wimp changes task).
   Round$Start (centiseconds, OS_ReadMonotonicTime) says when to start
   counting; each task adds a line to <Round$Dir>.Results.  */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <unistd.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/mman.h>
#include <swis.h>

static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cond = PTHREAD_COND_INITIALIZER;
static int sockets[2];
#define SPREAD (64 << 20)
static char own[SPREAD];
static volatile unsigned selects;

static void *waiter (void *arg)
{
  pthread_mutex_lock (&mutex);
  for (;;)
    pthread_cond_wait (&cond, &mutex);
  return arg;
}

static void *selector (void *arg)
{
  for (;;)
    {
      fd_set r;
      struct timeval tv = { 1, 0 };
      FD_ZERO (&r);
      FD_SET (sockets[0], &r);
      select (sockets[0] + 1, &r, NULL, NULL, &tv);
      selects++;
    }
  return arg;
}

static unsigned now (void)
{
  unsigned t;
  _swix (OS_ReadMonotonicTime, _OUT (0), &t);
  return t;
}

int main (int argc, char **argv)
{
  int mode = argc > 1 ? atoi (argv[1]) : 0;
  int block[64], messages[1] = { 0 }, task, reason;
  unsigned start = strtoul (getenv ("Round$Start") ? getenv ("Round$Start") : "0", NULL, 10);
  unsigned n = 0;
  volatile double d = 1.0;
  pthread_t t;
  char name[256];
  FILE *f;

  _swix (Wimp_Initialise, _INR (0, 3) | _OUT (1), 310, 0x4B534154, "WLoop", messages, &task);
  if (mode & 32)
    {
      char *p = malloc (100 << 20);
      if (p)
        memset (p, 1, 100 << 20);
    }
  char *spread = NULL;
  volatile unsigned sum = 0;
  if (mode & 64)
    spread = own;
  if (mode & 128)
    spread = mmap (NULL, SPREAD, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
  if (spread == MAP_FAILED)
    spread = NULL;
  if (spread)
    memset (spread, 1, SPREAD);
  if (mode & 2)
    pthread_create (&t, NULL, waiter, NULL);
  if (mode & 4)
    {
      socketpair (AF_UNIX, SOCK_STREAM, 0, sockets);
      pthread_create (&t, NULL, selector, NULL);
    }
  for (;;)
    {
      unsigned c = now ();
      if ((int) (c - (start + 1000)) >= 0)
        break;
      if (mode & 1)
        d = d * 1.0000001 + 0.5;
      if (spread)
        for (unsigned i = 0; i < 1000; i++)
          sum += spread[i * (SPREAD / 1000)];
      if (mode & (2 | 4))
        sched_yield ();
      if (mode & 16)
        _swix (Wimp_PollIdle, _INR (0, 2) | _OUT (0), 0, block, c + 2, &reason);
      else
        _swix (Wimp_Poll, _INR (0, 1) | _OUT (0), 0, block, &reason);
      if (reason == 0 && (int) (now () - start) >= 0)
        n++;
    }
  /* One line per task, added to <Round$Dir>.Results (tasks don't poll
     the Wimp between opening and closing it, so lines don't mix).  */
  snprintf (name, sizeof name, "/<Round$Dir>/Results");
  f = fopen (name, "a");
  if (f)
    {
      fprintf (f, "%-4s %s%s%s%s%s: %u passes in 10 s, %.1f ms each\n",
               getenv ("Round$Phase") ? getenv ("Round$Phase") : "",
               (mode & 16) ? "sleeping 2 cs in the Wimp" : "polling the Wimp",
               (mode & 64) ? ", reading 1000 pages of its own slot" : "",
               (mode & 128) ? ", reading 1000 pages of a dynamic area" : "",
               (mode & 1) ? ", floating point" : "",
               (mode & 6) ? ", threads" : "",
               n, n ? 10000.0 / n : 0.0);
      fclose (f);
    }
  _swix (Wimp_CloseDown, _INR (0, 1), task, 0x4B534154);
  return 0;
}
