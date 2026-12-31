/* Copyright (C) 2026 Andrew Youll. BSD-2-Clause: see LICENSE. */
/* What does shared memory cost?  One screen update's worth (1.8 MB) is
   made, filled, mapped a second time (as the receiving task would), and
   let go, 20 times; the average time of each step goes to the file.
     shmtime OUTPUT-FILE  */
#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#include <swis.h>

#define SIZE (1800 * 1024)
#define STEPS 9

static double now_ms (void)
{
  /* HAL counter through UnixLib's clock would do; centiseconds are too
     coarse, so count how often the monotonic clock can be read instead:
     not available here, so use OS_ReadMonotonicTime over 20 rounds */
  unsigned t;
  _swix (OS_ReadMonotonicTime, _OUT (0), &t);
  return t * 10.0;
}

int main (int argc, char **argv)
{
  static const char *const names[STEPS] = { "shm_open", "ftruncate", "mmap", "fill (first touch)", "fill again",
    "second mmap", "munmap (second)", "munmap (first)", "close and unlink" };
  double total[STEPS] = { 0 };
  int rounds = 40, r, s;
  FILE *out = fopen (argc > 1 ? argv[1] : "shmtime-out", "w");

  if (!out)
    return 1;
  /* each step is done for all the rounds' objects in turn, so that a
     step's 40 goes take long enough for a centisecond clock */
  {
    static int fd[40];
    static char *a[40], *b[40];
    char name[40][32];
    double t;

#define STEP(n, code) t = now_ms (); for (r = 0; r < rounds; r++) { code; } total[n] = now_ms () - t;
    STEP (0, (sprintf (name[r], "/shmtime-%d-%d", (int) getpid (), r), fd[r] = shm_open (name[r], O_CREAT | O_RDWR, 0600)));
    STEP (1, ftruncate (fd[r], SIZE));
    STEP (2, a[r] = mmap (NULL, SIZE, PROT_READ | PROT_WRITE, MAP_SHARED, fd[r], 0));
    for (r = 0; r < rounds; r++)
      if (fd[r] < 0 || a[r] == MAP_FAILED)
        {
          fprintf (out, "round %d failed (fd %d)\n", r, fd[r]);
          rounds = r;
        }
    STEP (3, memset (a[r], 1, SIZE));
    STEP (4, memset (a[r], 2, SIZE));
    STEP (5, b[r] = mmap (NULL, SIZE, PROT_READ, MAP_SHARED, fd[r], 0));
    STEP (6, if (b[r] != MAP_FAILED) munmap (b[r], SIZE));
    STEP (7, munmap (a[r], SIZE));
    STEP (8, (close (fd[r]), shm_unlink (name[r])));
  }
  fprintf (out, "%d objects of %d KB, ms each:\n", rounds, SIZE / 1024);
  for (s = 0; s < STEPS; s++)
    fprintf (out, "%-22s %7.2f\n", names[s], rounds ? total[s] / rounds : 0);
  fclose (out);
  return 0;
}
