/* tests/riscos/taskipc.c on Linux: the test's own logic (messages,
   threads, waits, the order of the steps) checked before it goes to the
   Pi.  Wimp_StartTask is fork + exec, a task's "poll" sleeps until its
   time or its poll word, socket release/adopt keep the descriptor (the
   child inherits it), and shared memory gets its size from ftruncate.
   Two processes don't share addresses here, so test 2's "same address"
   is RISC OS only.  */
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>

#define TASKIPC_DIFFERENT_ADDRESSES 1

static unsigned now_cs (void)
{
  struct timespec ts;
  clock_gettime (CLOCK_MONOTONIC, &ts);
  return (unsigned) (ts.tv_sec * 100 + ts.tv_nsec / 10000000);
}

static int wimp_init (const char *name, int *handle)
{
  (void) name;
  *handle = getpid ();
  return 0;
}

static void wimp_closedown (int handle)
{
  (void) handle;
}

static int wimp_pollidle (int mask, int *block, unsigned until, int *word)
{
  (void) block;
  for (;;)
    {
      if (!(mask & (1 << 13)) && word && *(volatile int *) word)
	return 13;
      if ((int) (now_cs () - until) >= 0)
	return 0;
      usleep (1000);
    }
}

static int released[8], n_released;

int __unixlib_socket_release (int fd)
{
  int type;
  socklen_t len = sizeof type;
  if (getsockopt (fd, SOL_SOCKET, SO_TYPE, &type, &len) < 0)
    return -1;			/* ENOTSOCK or EBADF, as UnixLib */
  released[n_released++] = fd;
  return fd;
}

int __unixlib_socket_adopt (int sd)
{
  int type;
  socklen_t len = sizeof type;
  if (sd < 0 || getsockopt (sd, SOL_SOCKET, SO_TYPE, &type, &len) < 0)
    {
      errno = EBADF;
      return -1;
    }
  return sd;
}

static const char *start_task (const char *cmd, int *child)
{
  int sd;
  unsigned shmh;
  if (sscanf (cmd, "Run <TaskIPC$Dir>.TaskIPCChild %d %x", &sd, &shmh) != 2)
    return "bad command";
  pid_t pid = fork ();
  if (pid < 0)
    return "fork failed";
  if (pid == 0)
    {
      char a[16], b[16];
      snprintf (a, sizeof a, "%d", sd);
      snprintf (b, sizeof b, "%#x", shmh);
      execl ("/proc/self/exe", "taskipc", "-child", a, b, (char *) NULL);
      _exit (127);
    }
  /* Released descriptors now belong to the child only.  */
  for (int i = 0; i < n_released; i++)
    close (released[i]);
  *child = pid;
  return NULL;
}

static void report_box (const char *text)
{
  fprintf (stderr, "[box] %s\n", text);
}

/* RISC OS: the first mmap sets the size (ftruncate does nothing).  */
static int host_shm_open (const char *name, int flags, mode_t m)
{
  int fd = shm_open (name, flags, m);
  if (fd >= 0 && ftruncate (fd, 1024 * 1024) < 0)
    return -1;
  return fd;
}
#define shm_open host_shm_open

/* Linux makes socket pairs only as AF_UNIX; UnixLib only as AF_INET.  */
#define socketpair(af, type, proto, sv) socketpair (AF_UNIX, type, proto, sv)
