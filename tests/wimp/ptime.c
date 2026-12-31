/* Copyright (C) 2026 Andrew Youll. BSD-2-Clause: see LICENSE. */
/* How long does one poll() with no wait take?  (riscos-gtk's main loop
   calls it on GLib's descriptors around every Wimp poll.)
     ptime OUTPUT-FILE  */
#include <stdio.h>
#include <poll.h>
#include <unistd.h>
#include <pthread.h>
#include <sys/eventfd.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <swis.h>

static unsigned now (void)
{
  unsigned t;
  _swix (OS_ReadMonotonicTime, _OUT (0), &t);
  return t;
}

static FILE *out;

static void timeit (const char *what, struct pollfd *fds, int n)
{
  unsigned t = now (), count = 0;
  while (now () - t < 200)
    {
      poll (fds, n, 0);
      count++;
    }
  fprintf (out, "%-34s %8.3f ms each (%u in 2 s)\n", what, 2000.0 / count, count);
}

static void *idle (void *arg)
{
  for (;;)
    sleep (1000);
  return arg;
}

int main (int argc, char **argv)
{
  struct pollfd fds[8];
  int sv[2], pp[2], i, block[10];
  unsigned t, count;
  pthread_t th;

  out = fopen (argc > 1 ? argv[1] : "ptime-out", "w");
  if (!out)
    return 1;
  fds[0].fd = eventfd (0, 0);
  socketpair (AF_UNIX, SOCK_STREAM, 0, sv);
  pipe (pp);
  fds[1].fd = sv[0];
  fds[2].fd = sv[1];
  fds[3].fd = pp[0];
  for (i = 0; i < 4; i++)
    fds[i].events = POLLIN;
  for (i = 0; i < 2; i++)
    {
      fprintf (out, i ? "With a second thread:\n" : "One thread:\n");
      t = now (); count = 0;
      while (now () - t < 200)
        count++;
      fprintf (out, "%-34s %8.3f ms each\n", "reading the clock", 2000.0 / count);
      timeit ("poll: eventfd", fds, 1);
      timeit ("poll: one socket", fds + 1, 1);
      timeit ("poll: two sockets", fds + 1, 2);
      timeit ("poll: pipe", fds + 3, 1);
      timeit ("poll: eventfd, 2 sockets, pipe", fds, 4);
      t = now (); count = 0;
      while (now () - t < 200)
        {
          _swix (Wimp_GetPointerInfo, _IN (1), block);
          count++;
        }
      fprintf (out, "%-34s %8.3f ms each\n", "Wimp_GetPointerInfo", 2000.0 / count);
      t = now (); count = 0;
      while (now () - t < 200)
        {
          sched_yield ();
          count++;
        }
      fprintf (out, "%-34s %8.3f ms each\n", "sched_yield", 2000.0 / count);
      pthread_create (&th, NULL, idle, NULL);
    }
  fclose (out);
  return 0;
}
