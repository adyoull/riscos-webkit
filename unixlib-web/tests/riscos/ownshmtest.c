/* ownshmtest: shared memory in UnixLib's own area (riscos-unixlib-web W31).

   Checks: shm_open makes an object in the area "UnixLib shared memory";
   ftruncate gives it pages, fstat its size; mmap is in the area, zeroed,
   writable; the same name opened again maps to the same address with the
   same contents; dup, fcntl F_DUPFD, close; __unixlib_shm_name; O_EXCL
   on an existing name fails EEXIST, a missing name without O_CREAT
   ENOENT; when every descriptor and mapping is gone the pages go back and
   the name with them; 200 objects made and dropped one after another
   leave the area as it was; and the area goes when the program ends (the
   next run checks: "no area left").  */

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include <swis.h>

extern const char *__unixlib_shm_name (int fd);

static int failures;
#define CHECK(c, ...) do { if (c) printf ("ok    " __VA_ARGS__); \
  else { printf ("FAIL  " __VA_ARGS__); failures++; } printf ("\n"); } while (0)

/* The area "UnixLib shared memory": base, max and memory in it.  */
static int
area (unsigned *base, unsigned *max, unsigned *phys_kb)
{
  int a = -1, n = 0;
  for (;;)
    {
      if (_swix (OS_DynamicArea, _INR (0, 1) | _OUT (1), 3, a, &a) || a == -1)
	break;
      int s, b, flags, m, phys, pmax;
      const char *name;
      if (_swix (OS_DynamicArea, _INR (0, 1) | _OUTR (2, 8), 24, a,
		 &s, &b, &flags, &m, &phys, &pmax, &name))
	continue;
      if (name && !strcmp (name, "UnixLib shared memory"))
	{
	  n++;
	  *base = b;
	  *max = m;
	  *phys_kb = phys * 4;
	}
    }
  return n;
}

int
main (void)
{
  unsigned base = 0, max = 0, phys = 0;
  int before = area (&base, &max, &phys);
  CHECK (before == 0, "no area left from an earlier program (%d)", before);

  int fd = shm_open ("/shmtest.a", O_CREAT | O_RDWR, 0600);
  CHECK (fd >= 0, "shm_open made /shmtest.a (fd %d, errno %d)", fd, fd < 0 ? errno : 0);
  if (fd < 0)
    return 1;
  int n = area (&base, &max, &phys);
  CHECK (n == 1, "area \"UnixLib shared memory\" at &%X, %u KB of address space", base, max / 1024);
  unsigned phys0 = phys;

  CHECK (!ftruncate (fd, 100000), "ftruncate 100000");
  struct stat st;
  CHECK (!fstat (fd, &st) && st.st_size == 100000, "fstat: size %ld", (long) st.st_size);
  area (&base, &max, &phys);
  CHECK (phys >= phys0 + 100, "the area grew by its pages (%u KB to %u KB)", phys0, phys);

  char *p = mmap (NULL, 100000, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
  CHECK (p != MAP_FAILED && (unsigned) p >= base && (unsigned) p < base + max,
	 "mmap at %p, in the area", p);
  if (p == MAP_FAILED)
    return 1;
  int zero = 1;
  for (int i = 0; i < 100000; i++)
    if (p[i])
      zero = 0;
  CHECK (zero, "zeroed");
  memset (p, 0x5A, 100000);

  int fd2 = shm_open ("/shmtest.a", O_RDWR, 0);
  char *q = fd2 >= 0 ? mmap (NULL, 100000, PROT_READ, MAP_SHARED, fd2, 0) : MAP_FAILED;
  CHECK (q == p && q[99999] == 0x5A, "opened again by name: same address (%p), same contents", q);

  const char *name = __unixlib_shm_name (fd2);
  CHECK (name && !strcmp (name, "/shmtest.a"), "__unixlib_shm_name: %s", name ? name : "(none)");

  int fd3 = dup (fd);
  int fd4 = fcntl (fd, F_DUPFD, 0);
  CHECK (fd3 >= 0 && fd4 >= 0 && fd3 != fd && fd4 != fd3, "dup %d, F_DUPFD %d", fd3, fd4);

  errno = 0;
  int e1 = shm_open ("/shmtest.a", O_CREAT | O_EXCL | O_RDWR, 0600);
  int err1 = errno;
  errno = 0;
  int e2 = shm_open ("/shmtest.none", O_RDWR, 0);
  int err2 = errno;
  CHECK (e1 == -1 && err1 == EEXIST && e2 == -1 && err2 == ENOENT,
	 "O_EXCL on an existing name: EEXIST (%d); a missing name: ENOENT (%d)", err1, err2);

  /* Drop everything: descriptors and mappings.  */
  close (fd);
  close (fd2);
  close (fd3);
  munmap (q, 100000);
  area (&base, &max, &phys);
  CHECK (phys >= phys0 + 100, "still there while a descriptor and a mapping are (%u KB)", phys);
  close (fd4);
  munmap (p, 100000);
  area (&base, &max, &phys);
  CHECK (phys == phys0, "pages given back when the last went (%u KB, was %u KB)", phys, phys0);
  errno = 0;
  int gone = shm_open ("/shmtest.a", O_RDWR, 0);
  CHECK (gone == -1 && errno == ENOENT, "the name went with it");

  /* 200 one after another.  */
  int ok = 1;
  for (int i = 0; i < 200 && ok; i++)
    {
      char nm[32];
      snprintf (nm, sizeof nm, "/shmtest.%d", i);
      int f = shm_open (nm, O_CREAT | O_RDWR, 0600);
      if (f < 0 || ftruncate (f, 65536))
	{
	  ok = 0;
	  break;
	}
      char *m = mmap (NULL, 65536, PROT_READ | PROT_WRITE, MAP_SHARED, f, 0);
      if (m == MAP_FAILED)
	ok = 0;
      else
	{
	  m[65535] = 1;
	  munmap (m, 65536);
	}
      close (f);
    }
  area (&base, &max, &phys);
  CHECK (ok && phys == phys0, "200 objects made and dropped: area back to %u KB", phys);

  printf ("%s: %d failure%s\n", failures ? "FAILED" : "PASSED", failures,
	  failures == 1 ? "" : "s");
  return failures != 0;
}
