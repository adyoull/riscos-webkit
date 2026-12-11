/* taskipc: two Wimp tasks talking the way the web browser's processes
   will (riscos-unixlib-web W7; the browser's process model, 2026-10-22).

   WebKit runs its web and network processes as separate Wimp tasks.
   Between them: a loopback socket (UnixLib's socketpair) for messages,
   and ARMEABISupport shared memory for big data.  Each task has a main
   thread in a Wimp_Poll loop (riscos-gtk's) and an IPC thread blocked on
   the socket.  This program is both tasks: the parent starts itself as
   a child with Wimp_StartTask (the TaskIPCChild Obey file).

     taskipc            the parent: runs the tests below
     taskipc -child S M the child (S = socket handle, M = shm handle)

   Tests (each prints PASS/FAIL, or INFO with a time):
     1 the socket handed over: the parent releases its end
       (__unixlib_socket_release), passes the handle on the command
       line, the child adopts it (__unixlib_socket_adopt) and says hello
     2 shared memory passed as a handle (no name): the child maps it, sees
       the parent's data at the same address, writes its own back
     3 round trips between the IPC threads, both tasks polling with
       Wimp_PollIdle every 2 cs (riscos-gtk's main loop): ms each
     4 the same, each send also setting the other task's poll word (in
       the shared memory), so the Wimp wakes it at once: ms each
     5 the parent's main thread waiting for each reply itself, calling
       Wimp_Poll while it waits (as WebKit's sync messages will): ms each
     6 1 MB through the socket: MB/s
     7 the child quits: the parent sees the socket close; its shared
       memory is still there
   Log: <Wimp$ScrapDir>.TaskIPC (the child's lines are copied in at the
   end) and an error box with the summary.  */

#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <netinet/in.h>
#ifdef TASKIPC_HOST
/* The test's own logic checked on Linux (tests/host/taskipc).  */
#include "taskipc-host.h"
#else
#include <kernel.h>
#include <swis.h>
#include <unixlib/local.h>

/* The SWIs used, as in the PRMs.  */
static unsigned now_cs (void)
{
  unsigned t = 0;
  _swix (OS_ReadMonotonicTime, _OUT(0), &t);
  return t;
}

static int wimp_init (const char *name, int *handle)
{
  static const int messages[] = { 0 };	/* only Message_Quit */
  return _swix (Wimp_Initialise, _INR(0,3) | _OUT(1), 310, 0x4B534154,
		name, messages, handle) ? -1 : 0;
}

static void wimp_closedown (int handle)
{
  _swix (Wimp_CloseDown, _INR(0,1), handle, 0x4B534154);
}

/* Wimp_PollIdle: R0 mask, R1 block, R2 earliest return time, R3 poll
   word.  Returns the reason code, or -1.  */
static int wimp_pollidle (int mask, int *block, unsigned until, int *word)
{
  int reason;
  if (_swix (Wimp_PollIdle, _INR(0,3) | _OUT(0), mask, block, until, word,
	     &reason))
    return -1;
  return reason;
}

/* Wimp_StartTask: NULL, or the error.  *child = the task, 0 if it ended.  */
static const char *start_task (const char *cmd, int *child)
{
  _kernel_oserror *e = _swix (Wimp_StartTask, _IN(0) | _OUT(0), cmd, child);
  return e ? e->errmess : NULL;
}

static void report_box (const char *text)
{
  struct { int n; char s[252]; } e = { 0, "" };
  snprintf (e.s, sizeof e.s, "%s", text);
  _swix (Wimp_ReportError, _INR(0,2), &e, 1, "TaskIPC");
}
#endif

#define SHM_SIZE   (1024 * 1024)
#define HALF       (SHM_SIZE / 2)
/* The poll words take the first page; the parent's data is the rest of
   the first half, the child's the second half.  */
#define PDATA      4096
#define PLEN       (HALF - PDATA)
#define ROUNDS     100
#define SYNC_ROUNDS 50
#define BULK       (1024 * 1024)

enum { M_HELLO = 1, M_SHMCHECK, M_SHMINFO, M_MODE, M_PING, M_PONG,
       M_BULK, M_BULKACK, M_QUIT };
struct msg { int type, a, b; };

/* At the start of the shared memory (a global dynamic area: the same
   address in every task, and readable while a task is paged out, so the
   Wimp can watch the poll words there).  */
struct ctl { volatile int pollword[2]; };
#define PARENT 0
#define CHILD  1

enum { MODE_IDLE, MODE_POLLWORD };

static int me, sock = -1, shm_fd = -1;
static unsigned char *shm;
static struct ctl *ctl;
static volatile int mode = MODE_IDLE, quit, eof_seen;
static pthread_mutex_t wlock = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cond = PTHREAD_COND_INITIALIZER;
static struct msg last;
static volatile int have_last;
static FILE *logf;
static int passes, fails;

static void logline (const char *fmt, ...)
{
  va_list ap;
  va_start (ap, fmt);
  vfprintf (logf, fmt, ap);
  va_end (ap);
  fputc ('\n', logf);
  fflush (logf);
}

static void result (int ok, const char *fmt, ...)
{
  va_list ap;
  fprintf (logf, "%s: ", ok ? "PASS" : "FAIL");
  va_start (ap, fmt);
  vfprintf (logf, fmt, ap);
  va_end (ap);
  fputc ('\n', logf);
  fflush (logf);
  if (ok) passes++; else fails++;
}

static int write_all (const void *p, size_t n)
{
  const char *c = p;
  while (n)
    {
      ssize_t w = write (sock, c, n);
      if (w < 0)
	{
	  if (errno == EINTR || errno == EAGAIN)
	    continue;
	  return -1;
	}
      c += w;
      n -= w;
    }
  return 0;
}

static int read_all (void *p, size_t n)
{
  char *c = p;
  while (n)
    {
      ssize_t r = read (sock, c, n);
      if (r == 0)
	return 0;
      if (r < 0)
	{
	  if (errno == EINTR || errno == EAGAIN)
	    continue;
	  return -1;
	}
      c += r;
      n -= r;
    }
  return 1;
}

/* Send a message; in poll-word mode also wake the other task.  */
static int send_msg (int type, int a, int b)
{
  struct msg m = { type, a, b };
  pthread_mutex_lock (&wlock);
  int r = write_all (&m, sizeof m);
  pthread_mutex_unlock (&wlock);
  if (mode == MODE_POLLWORD && ctl)
    ctl->pollword[1 - me] = 1;
  return r;
}

/* One Wimp_PollIdle as the main loop does it: null events, back by
   now + until_cs; in poll-word mode, the poll word (high priority) too.  */
static int poll_wimp (unsigned until_cs)
{
  static int block[64];
  int reason = 0, mask = 0;
  int *word = ctl ? (int *) &ctl->pollword[me] : NULL;

  /* PRM (Wimp_Poll, PollWord_NonZero): bit 22 = watch the poll word at
     R3; bit 23 = high priority (before redraws); bit 13 masks reason 13. */
  if (mode == MODE_POLLWORD && word)
    mask = (1 << 22) | (1 << 23);
  else
    mask = 1 << 13;
  mask |= (1 << 1) | (1 << 2) | (1 << 3);	/* no window events: none */
  if ((reason = wimp_pollidle (mask, block, now_cs () + until_cs, word)) < 0)
    return -1;
  if (reason == 13 && word)
    *word = 0;
  if ((reason == 17 || reason == 18) && block[4] == 0)	/* Message_Quit */
    quit = 1;
  return reason;
}

/* ---- the IPC thread (both tasks) ---------------------------------------- */

static unsigned shm_sum (const unsigned char *p, size_t n)
{
  unsigned s = 0;
  for (size_t i = 0; i < n; i++)
    s = s * 31 + p[i];
  return s;
}

static void fill (unsigned char *p, size_t n, unsigned seed)
{
  for (size_t i = 0; i < n; i++)
    p[i] = (unsigned char) ((i * 7 + seed) ^ (i >> 9));
}

static void deliver (const struct msg *m)
{
  pthread_mutex_lock (&lock);
  last = *m;
  have_last = 1;
  pthread_cond_broadcast (&cond);
  pthread_mutex_unlock (&lock);
}

static void *ipc_thread (void *arg)
{
  (void) arg;
  static char bulk[65536];
  struct msg m;

  for (;;)
    {
      int r = read_all (&m, sizeof m);
      if (r <= 0)
	{
	  eof_seen = 1;
	  deliver (&(struct msg) { 0, r, errno });
	  return NULL;
	}
      if (me == CHILD)
	switch (m.type)
	  {
	  case M_SHMCHECK:
	    {
	      /* The handle number, from the command line: no name.  */
	      void *p = mmap (NULL, SHM_SIZE, PROT_READ | PROT_WRITE,
			      MAP_SHARED, shm_fd, 0);
	      int ok = p != MAP_FAILED
		       && shm_sum ((unsigned char *) p + PDATA, PLEN) == (unsigned) m.a;
	      if (p != MAP_FAILED)
		{
		  shm = p;
		  ctl = (struct ctl *) shm;
		  fill (shm + HALF, HALF, 99);
		}
	      logline ("child: shared memory mapped at %p, parent's data %s",
		       p, ok ? "right" : "WRONG");
	      send_msg (M_SHMINFO, (int) p, ok);
	    }
	    break;
	  case M_MODE:
	    mode = m.a;
	    send_msg (M_MODE, m.a, 0);
	    break;
	  case M_PING:
	    send_msg (M_PONG, m.a, 0);
	    break;
	  case M_BULK:
	    {
	      int left = m.a, got = 0;
	      while (left > 0)
		{
		  int n = left > (int) sizeof bulk ? (int) sizeof bulk : left;
		  if (read_all (bulk, n) <= 0)
		    break;
		  for (int i = 0; i < n; i++)
		    got += bulk[i];
		  left -= n;
		}
	      send_msg (M_BULKACK, m.a - left, got);
	    }
	    break;
	  case M_QUIT:
	    quit = 1;
	    return NULL;
	  }
      else
	deliver (&m);
    }
}

/* Wait (any thread but the main one) for the next message from the
   child; 0 on time-out.  */
static int wait_msg (int type, int secs, struct msg *out)
{
  int ok = 0;
  unsigned end = now_cs () + secs * 100;
  pthread_mutex_lock (&lock);
  for (;;)
    {
      if (have_last)
	{
	  have_last = 0;
	  if (last.type == type || last.type == 0)
	    {
	      *out = last;
	      ok = last.type == type;
	      break;
	    }
	}
      if ((int) (now_cs () - end) >= 0)
	break;
      struct timespec ts;
      clock_gettime (CLOCK_REALTIME, &ts);
      ts.tv_nsec += 20 * 1000000;
      if (ts.tv_nsec >= 1000000000) { ts.tv_sec++; ts.tv_nsec -= 1000000000; }
      pthread_cond_timedwait (&cond, &lock, &ts);
    }
  pthread_mutex_unlock (&lock);
  return ok;
}

/* ---- the parent's tests --------------------------------------------------- */

static volatile int main_sync_wanted, main_sync_done, done;
static volatile unsigned main_sync_cs;
static volatile int main_sync_ok;

static int set_mode (int m)
{
  struct msg r;
  mode = m;
  send_msg (M_MODE, m, 0);
  return wait_msg (M_MODE, 10, &r) && r.a == m;
}

static void round_trips (const char *what, int n)
{
  struct msg r;
  unsigned t0 = now_cs ();
  int i;
  for (i = 0; i < n; i++)
    {
      send_msg (M_PING, i, 0);
      if (!wait_msg (M_PONG, 10, &r) || r.a != i)
	break;
    }
  unsigned t = now_cs () - t0;
  if (i == n)
    logline ("INFO: %s: %d round trips in %u cs: %.1f ms each", what, n, t,
	     t * 10.0 / n);
  result (i == n, "%s: %d of %d round trips", what, i, n);
}

static void *driver (void *arg)
{
  (void) arg;
  struct msg r = { 0, 0, 0 };

  /* 1 */
  int got = wait_msg (M_HELLO, 20, &r);
  result (got, "1 the child adopted the socket and said hello (child task %#x)", r.a);
  if (r.type != M_HELLO)
    goto out;

  /* 2 */
  send_msg (M_SHMCHECK, shm_sum (shm + PDATA, PLEN), 0);
  got = wait_msg (M_SHMINFO, 10, &r);
#ifdef TASKIPC_DIFFERENT_ADDRESSES
  r.a = (int) shm;		/* the host check: separate address spaces */
#endif
  result (got && r.b && r.a == (int) shm,
	  "2 shared memory by handle: child mapped it at %p (ours %p), "
	  "our data %s", (void *) r.a, shm, got && r.b ? "right there" : "NOT right");
  result (got && shm_sum (shm + HALF, HALF) == ({ static unsigned char t[HALF];
						  fill (t, HALF, 99); shm_sum (t, HALF); }),
	  "2 the child's data seen here");

  /* 3, 4 */
  result (set_mode (MODE_IDLE), "3 both tasks polling every 2 cs");
  round_trips ("3 IPC threads, idle polling", ROUNDS);
  result (set_mode (MODE_POLLWORD), "4 poll words on");
  round_trips ("4 IPC threads, poll words", ROUNDS);

  /* 5: done by the main thread (see main) */
  main_sync_wanted = 1;
  while (!main_sync_done)
    usleep (10000);
  if (main_sync_ok)
    logline ("INFO: 5 main thread waiting with Wimp_Poll: %d round trips in %u cs:"
	     " %.1f ms each", SYNC_ROUNDS, main_sync_cs, main_sync_cs * 10.0 / SYNC_ROUNDS);
  result (main_sync_ok, "5 main thread waiting for replies with Wimp_Poll");

  /* 6 */
  {
    static char buf[65536];
    int sum = 0;
    for (int i = 0; i < (int) sizeof buf; i++)
      buf[i] = (char) (i * 13), sum += buf[i];
    unsigned t0 = now_cs ();
    send_msg (M_BULK, BULK, 0);
    pthread_mutex_lock (&wlock);
    for (int left = BULK; left > 0; left -= sizeof buf)
      write_all (buf, sizeof buf);
    pthread_mutex_unlock (&wlock);
    if (mode == MODE_POLLWORD)
      ctl->pollword[CHILD] = 1;
    got = wait_msg (M_BULKACK, 30, &r);
    unsigned t = now_cs () - t0;
    int want = sum * (BULK / (int) sizeof buf);
    if (got)
      logline ("INFO: 6 1 MB in %u cs: %.2f MB/s", t, t ? 100.0 / t : 0.0);
    result (got && r.a == BULK && r.b == want, "6 1 MB through the socket arrived intact");
  }

  /* 7 */
  send_msg (M_QUIT, 0, 0);
  unsigned end = now_cs () + 1000;
  while (!eof_seen && (int) (now_cs () - end) < 0)
    usleep (10000);
  result (eof_seen, "7 the child quit: socket closed seen");
  {
    static unsigned char t[PLEN];
    fill (t, PLEN, 1);
    result (shm_sum (shm + PDATA, PLEN) == shm_sum (t, PLEN),
	    "7 our shared memory still there after the child quit");
  }

out:
  done = 1;
  return NULL;
}

/* Test 5, on the main thread: send, then wait for the reply calling
   Wimp_Poll in between (as WebKit's sync messages will).  */
static void main_sync (void)
{
  unsigned t0 = now_cs ();
  int i;
  for (i = 0; i < SYNC_ROUNDS; i++)
    {
      send_msg (M_PING, 1000 + i, 0);
      unsigned end = now_cs () + 1000;
      int ok = 0;
      while ((int) (now_cs () - end) < 0)
	{
	  pthread_mutex_lock (&lock);
	  if (have_last)
	    {
	      have_last = 0;
	      ok = last.type == M_PONG && last.a == 1000 + i;
	      pthread_mutex_unlock (&lock);
	      break;
	    }
	  pthread_mutex_unlock (&lock);
	  poll_wimp (0);		/* let the other task run */
	}
      if (!ok)
	break;
    }
  main_sync_cs = now_cs () - t0;
  main_sync_ok = i == SYNC_ROUNDS;
}

static void report (const char *text, int handle)
{
  report_box (text);
  if (handle)
    wimp_closedown (handle);
}

int main (int argc, char **argv)
{
  int handle = 0;

  if (argc >= 4 && strcmp (argv[1], "-child") == 0)
    {
      /* ---- the child ---- */
      me = CHILD;
      logf = fopen ("/<Wimp$ScrapDir>/TaskIPCc", "w");
      if (!logf)
	logf = stderr;
      if (wimp_init ("TaskIPC child", &handle))
	return 1;
      int sd = atoi (argv[2]);
      shm_fd = (int) strtoul (argv[3], NULL, 0);
      sock = __unixlib_socket_adopt (sd);
      logline ("child: task %#x, socket handle %d adopted as fd %d%s%s",
	       handle, sd, sock, sock < 0 ? ": " : "",
	       sock < 0 ? strerror (errno) : "");
      if (sock < 0)
	{
	  wimp_closedown (handle);
	  return 1;
	}
      pthread_t t;
      pthread_create (&t, NULL, ipc_thread, NULL);
      send_msg (M_HELLO, handle, 0);
      while (!quit)
	poll_wimp (2);
      pthread_join (t, NULL);
      close (sock);
      if (shm)
	munmap (shm, SHM_SIZE);
      close (shm_fd);
      logline ("child: quitting");
      fclose (logf);
      wimp_closedown (handle);
      return 0;
    }

  /* ---- the parent ---- */
  me = PARENT;
  logf = fopen ("/<Wimp$ScrapDir>/TaskIPC", "a");
  if (!logf)
    logf = stderr;
  logline ("TaskIPC (riscos-unixlib-web %s)",
#ifdef TASKIPC_VERSION
	   TASKIPC_VERSION
#else
	   "?"
#endif
	   );
  if (wimp_init ("TaskIPC", &handle))
    {
      logline ("Wimp_Initialise failed");
      return 1;
    }

  /* Local checks of the two new calls.  */
  errno = 0;
  result (__unixlib_socket_adopt (31999) == -1 && errno == EBADF,
	  "0 adopting a handle that isn't a socket fails (EBADF)");
  errno = 0;
  result (__unixlib_socket_release (fileno (logf)) == -1 && errno == ENOTSOCK,
	  "0 releasing a descriptor that isn't a socket fails (ENOTSOCK)");

  shm_fd = shm_open ("/TaskIPC", O_CREAT | O_RDWR, 0600);
  void *p = shm_fd == -1 ? MAP_FAILED
    : mmap (NULL, SHM_SIZE, PROT_READ | PROT_WRITE, MAP_SHARED, shm_fd, 0);
  int sv[2];
  if (p == MAP_FAILED || socketpair (AF_INET, SOCK_STREAM, 0, sv) != 0)
    {
      logline ("FAIL: setting up (shared memory %d, %s)", shm_fd, strerror (errno));
      report ("TaskIPC couldn't set up: see the log.", handle);
      return 1;
    }
  shm = p;
  ctl = (struct ctl *) shm;
  fill (shm + PDATA, PLEN, 1);
  ctl->pollword[0] = ctl->pollword[1] = 0;
  shm_unlink ("/TaskIPC");	/* by handle from now on, as WebKit does */
  int child_shm = fcntl (shm_fd, F_DUPFD, 0);	/* the child's reference */
  sock = sv[0];
  int sd = __unixlib_socket_release (sv[1]);
  logline ("parent: task %#x, shared memory %p (handle %#x), child's socket handle %d",
	   handle, shm, child_shm, sd);
  result (sd >= 0, "0 our end for the child released as handle %d", sd);

  char cmd[128];
  snprintf (cmd, sizeof cmd, "Run <TaskIPC$Dir>.TaskIPCChild %d %#x", sd, child_shm);
  int child = 0;
  const char *e = start_task (cmd, &child);
  result (!e && child, "0 child task started (%s)", e ? e : "running");
  if (e || !child)
    {
      report ("TaskIPC couldn't start its child: see the log.", handle);
      return 1;
    }

  pthread_t t1, t2;
  pthread_create (&t1, NULL, ipc_thread, NULL);
  pthread_create (&t2, NULL, driver, NULL);
  while (!done && !quit)
    {
      if (main_sync_wanted && !main_sync_done)
	{
	  main_sync ();
	  main_sync_done = 1;
	}
      poll_wimp (2);
    }
  pthread_join (t2, NULL);

  /* The child's own lines */
  FILE *c = fopen ("/<Wimp$ScrapDir>/TaskIPCc", "r");
  if (c)
    {
      char line[256];
      while (fgets (line, sizeof line, c))
	fputs (line, logf);
      fclose (c);
    }
  char sum[200];
  snprintf (sum, sizeof sum, "TaskIPC: %d PASS, %d FAIL. Times and details are in "
	    "<Wimp$ScrapDir>.TaskIPC.", passes, fails);
  logline ("%s\n", sum);
  fclose (logf);
  munmap (shm, SHM_SIZE);
  close (shm_fd);
  report (sum, handle);
  return fails != 0;
}
