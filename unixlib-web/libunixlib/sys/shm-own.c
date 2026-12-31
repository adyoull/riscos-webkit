/* Shared memory between programs in one area of UnixLib's own
   (riscos-unixlib-web W31).
   Copyright (c) 2026 UnixLib Developers.

   shm_open, ftruncate, mmap (MAP_SHARED), munmap, dup and close of
   shared memory without ARMEABISupport.  Every program using it shares
   one dynamic area, "UnixLib shared memory", a Physical Memory Pool area
   (as W29's): a dynamic area is at the same address in every task, so a
   program that opens an object by name maps it where its maker did, and
   no task has to have touched a page for another to see it.

   The area's first pages describe it (struct shm_head, below): the
   objects by name with their pages and a count of references, and which
   pages are in use.  The first program to want shared memory makes the
   area; the last one to end removes it.  An object goes when its last
   reference does (an open descriptor, a dup or a mapping in any
   program), as ARMEABISupport 1.08's do; shm_unlink only takes its name
   away.

   Programs change the description only with thread switches off, so no
   other thread of theirs can be part way through a change.  (W49) That
   isn't enough for another program: with MWC a thread on a worker core
   and another task, on core 0, run at the same moment, and two of them
   took the same object, or the same pages.  So the head has a lock too
   (area_lock), for all programs.  It is held only for changes to the
   table and the bitmap, never across a SWI: one from a worker is carried
   out by core 0, which may be the one waiting for the lock.  So pages are
   marked in use before they are claimed, and given back before they are
   marked free; an object that is going has refs of GOING until then.

   A descriptor is a number from SHM_FD_BASE, this program's own (a
   table below); mmap of it returns the object's address in the area.

   *Set UnixLib$Shm armeabi before a program starts gives the old way
   (ARMEABISupport's); so does an area that can't be made or is full.
   An object not found here is looked for there too (W44), as one made
   when the table was full is there.  */

#include <errno.h>
#include <stdio.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <swis.h>

#include <internal/os.h>
#include <internal/unix.h>
#include <pthread.h>

#ifdef __ARM_EABI__

#include "shm-own.h"

#define PAGE 4096u
#define BATCH 64
/* W44: version 2, a table of 2048 objects (160 filled up with a busy web
   page: then new objects were ARMEABISupport's, which other programs,
   looking here, couldn't open).  A new name, so that programs of either
   version each find their own.  */
#define AREA_NAME "UnixLib shared memory 2"
#define MAGIC 0x48534C55u	/* "ULSH" */
#define VERSION 2
#define OBJECTS 2048
#define HEAD_PAGES 37		/* the head and the object table */
#define MAP_PAGE HEAD_PAGES	/* the page-use bitmap */
#define FIRST_DATA (MAP_PAGE + 1)
/* W50: 128 MB, not 64: three of a browser's tabs, with their pictures of
   5.7 MB each, filled it.  Only addresses: pages are claimed as needed.
   The last RESERVE pages are for objects of up to SMALL pages, so that
   large ones can't leave no room for a message (one was lost).  */
#define AREA_MB 128
#define RESERVE 2048
#define SMALL 256
#define NAME_LEN 56

struct shm_object
{
  char name[NAME_LEN];		/* "" if the object has no name (unlinked) */
  unsigned first;		/* first page; 0 if no pages yet */
  unsigned pages;
  unsigned size;		/* as given to ftruncate */
  int refs;			/* 0: the slot is free */
};

struct shm_head
{
  unsigned magic, version;
  int area;
  unsigned pages;		/* logical size */
  unsigned phys_max;		/* pool size, pages */
  int users;			/* programs using the area */
  void *handler;		/* the area's handler code, in the RMA */
  int ap;			/* access privilege for read/write pages */
  struct shm_object objects[OBJECTS];
  /* W49.  After the rest: programs with an older UnixLib don't know of it
     (they share the area as before, without its protection).  */
  int lock;			/* 1: a program is changing the above */
};
#define GOING (-1)		/* refs: its pages are being given back */
_Static_assert (sizeof (struct shm_head) <= HEAD_PAGES * PAGE,
		"the head doesn't fit in HEAD_PAGES");

static int state;		/* 0 not tried, 1 in use, -1 not to be used */
static struct shm_head *head;
static unsigned char *page_map;	/* in the area: 1 bit a page */

/* This program's descriptors: the object each refers to (-1: free).  */
#define FDS 256
static short fds[FDS];
/* This program's mappings of each object.  */
static short mapped[OBJECTS];

#define FD_OK(fd) ((unsigned) ((fd) - SHM_FD_BASE) < FDS \
		   && fds[(fd) - SHM_FD_BASE] >= 0)

static const unsigned handler_code[] = {
  0xE3500002,			/* CMP   r0, #2      PreShrink */
  0x03A02000,			/* MOVEQ r2, #0      nothing may go */
  0xE3500004,			/* CMP   r0, #4      TestShrink */
  0x03A03000,			/* MOVEQ r3, #0 */
  0xE1500000,			/* CMP   r0, r0      V clear */
  0xE1A0F00E			/* MOV   pc, lr */
};

/* W49: the lock between programs (thread switches are off already).  A
   program that was stopped with it held would hold up all the others for
   ever: after a second it is taken from it.  */
static void
area_lock (void)
{
  unsigned start = 0, now, spins = 0;
  while (__atomic_exchange_n (&head->lock, 1, __ATOMIC_ACQUIRE))
    while (__atomic_load_n (&head->lock, __ATOMIC_RELAXED))
      if (!(++spins & 0xFFF)
	  && !_swix (OS_ReadMonotonicTime, _OUT (0), &now))
	{
	  if (!start)
	    start = now | 1;
	  else if ((int) (now - start) > 100)
	    return;
	}
}

static void
area_unlock (void)
{
  __atomic_store_n (&head->lock, 0, __ATOMIC_RELEASE);
}

static int
page_list (int reason, unsigned (*list)[3], unsigned n)
{
  int *at = (int *) list;
  int left = n;
  while (left > 0)
    {
      int *was = at;
      if (_swix (OS_DynamicArea, _INR (0, 3) | _OUTR (2, 3), reason,
		 head->area, at, left, &at, &left))
	return 0;
      /* W47c: no progress on this call, not only on the first: a call that
	 did some pages and then none looped here for ever (at exit after
	 Alt+Break, the desktop stuck).  */
      if (left && at == was)
	return 0;
    }
  return 1;
}

/* Claim and map pages FIRST..FIRST+N-1 (read/write, zeroed), or release
   them (CLAIM 0).  */
static int
pages_set (unsigned first, unsigned n, int claim)
{
  unsigned list[BATCH][3];
  if (claim && first + n > head->phys_max)
    {
      unsigned want = ((first + n + 255) & ~255u) - head->phys_max, got = 0;
      _swix (OS_DynamicArea, _INR (0, 2) | _OUT (2), 23, head->area, want,
	     &got);
      __atomic_add_fetch (&head->phys_max, got, __ATOMIC_RELAXED);
      if (first + n > head->phys_max)
	return 0;
    }
  for (unsigned done = 0; done < n;)
    {
      unsigned run = n - done < BATCH ? n - done : BATCH;
      for (unsigned k = 0; k < run; k++)
	{
	  list[k][0] = first + done + k;
	  list[k][1] = (unsigned) (claim ? -2 : -1);
	  list[k][2] = 0;
	}
      if (claim)
	{
	  if (!page_list (21, list, run))
	    return 0;
	  for (unsigned k = 0; k < run; k++)
	    {
	      list[k][1] = first + done + k;
	      list[k][2] = head ? head->ap : 0;
	    }
	  if (!page_list (22, list, run))
	    return 0;
	  memset ((char *) head + (size_t) (first + done) * PAGE, 0,
		  run * PAGE);
	}
      else
	{
	  page_list (22, list, run);	/* unmap */
	  page_list (21, list, run);	/* give back */
	}
      done += run;
    }
  return 1;
}

static int
map_test (unsigned p)
{
  return page_map[p >> 3] & (1 << (p & 7));
}

static void
map_set (unsigned first, unsigned n, int used)
{
  for (unsigned p = first; p < first + n; p++)
    if (used)
      page_map[p >> 3] |= 1 << (p & 7);
    else
      page_map[p >> 3] &= ~(1 << (p & 7));
}

static int
find_pages (unsigned n)
{
  unsigned run = 0, end = head->pages;
  if (n > SMALL && end > 4 * RESERVE)
    end -= RESERVE;
  for (unsigned p = FIRST_DATA; p < end; p++)
    {
      run = map_test (p) ? 0 : run + 1;
      if (run == n)
	return (int) (p + 1 - n);
    }
  return -1;
}

/* The area by name, or none.  */
static int
find_area (void **base)
{
  int area = -1;
  for (;;)
    {
      if (_swix (OS_DynamicArea, _INR (0, 1) | _OUT (1), 3, area, &area)
	  || area == -1)
	return -1;
      int size, b, flags, max, phys, pmax;
      const char *name;
      if (!_swix (OS_DynamicArea, _INR (0, 1) | _OUTR (2, 8), 24, area,
		  &size, &b, &flags, &max, &phys, &pmax, &name)
	  && name && !strcmp (name, AREA_NAME))
	{
	  *base = (void *) b;
	  return area;
	}
    }
}

static int
make_area (void)
{
  int ap;
  /* Read/write in user and privileged modes, not executable.  */
  if (_swix (OS_Memory, _INR (0, 2) | _OUT (0), 18, 2 | 4 | 16 | 32, 0x3F,
	     &ap)
      && _swix (OS_Memory, _INR (0, 2) | _OUT (0), 18, 2 | 4 | 16 | 32,
		2 | 4 | 16 | 32 | 1 | 8, &ap))
    return 0;
  void *code;
  if (_swix (OS_Module, _IN (0) | _IN (3) | _OUT (2), 6,
	     sizeof (handler_code), &code))
    return 0;
  memcpy (code, handler_code, sizeof (handler_code));
  _swix (OS_SynchroniseCodeAreas, _INR (0, 2), 1, code,
	 (char *) code + sizeof (handler_code) - 4);
  int area, max;
  void *base;
  unsigned pages = AREA_MB * (1024 * 1024 / PAGE);
  while (_swix (OS_DynamicArea, _INR (0, 9) | _OUT (1) | _OUT (3) | _OUT (5),
		0, -1, 0, -1, (1 << 7) | (1 << 8) | (1 << 20), pages * PAGE,
		code, 0, AREA_NAME, 256, &area, &base, &max))
    {
      /* W50: no such run of addresses: half as many will do.  */
      if (pages > 64 * (1024 * 1024 / PAGE))
	{
	  pages /= 2;
	  continue;
	}
      _swix (OS_Module, _INR (0, 2), 7, 0, code);
      return 0;
    }
  /* The head and the bitmap, by hand (head isn't there yet).  */
  struct shm_head *h = base;
  unsigned list[FIRST_DATA][3];
  for (unsigned k = 0; k < FIRST_DATA; k++)
    {
      list[k][0] = k;
      list[k][1] = (unsigned) -2;
      list[k][2] = 0;
    }
  int *at = (int *) list;
  int left = FIRST_DATA;
  int ok = !_swix (OS_DynamicArea, _INR (0, 3) | _OUTR (2, 3), 21, area, at,
		   left, &at, &left) && !left;
  if (ok)
    {
      for (unsigned k = 0; k < FIRST_DATA; k++)
	{
	  list[k][1] = k;
	  list[k][2] = ap;
	}
      at = (int *) list;
      left = FIRST_DATA;
      ok = !_swix (OS_DynamicArea, _INR (0, 3) | _OUTR (2, 3), 22, area, at,
		   left, &at, &left) && !left;
    }
  if (!ok)
    {
      _swix (OS_DynamicArea, _INR (0, 1), 1, area);
      _swix (OS_Module, _INR (0, 2), 7, 0, code);
      return 0;
    }
  memset (h, 0, FIRST_DATA * PAGE);
  h->version = VERSION;
  h->area = area;
  h->pages = (unsigned) max / PAGE;
  h->phys_max = 256;
  h->handler = code;
  h->ap = ap;
  head = h;
  page_map = (unsigned char *) h + MAP_PAGE * PAGE;
  map_set (0, FIRST_DATA, 1);
  h->magic = MAGIC;
  return 1;
}

static int
shm_attach (void)
{
  if (state)
    return state > 0;
  state = -1;
  const char *how = getenv ("UnixLib$Shm");
  if (how && !strcmp (how, "armeabi"))
    return 0;
  for (int i = 0; i < FDS; i++)
    fds[i] = -1;

  __pthread_disable_ints ();
  void *base;
  int ok;
  if (find_area (&base) >= 0)
    {
      struct shm_head *h = base;
      ok = h->magic == MAGIC && h->version == VERSION;
      if (ok)
	{
	  head = h;
	  page_map = (unsigned char *) h + MAP_PAGE * PAGE;
	}
    }
  else
    ok = make_area ();
  if (ok)
    __atomic_add_fetch (&head->users, 1, __ATOMIC_RELAXED);
  __pthread_enable_ints ();
  state = ok ? 1 : -1;
  return ok;
}

static int
new_fd (int object)
{
  for (int i = 0; i < FDS; i++)
    if (fds[i] < 0)
      {
	fds[i] = object;
	return SHM_FD_BASE + i;
      }
  return -1;
}

/* Take a reference from OBJECT (thread switches off); the last frees it.  */
static void
object_unref (int object)
{
  struct shm_object *o = &head->objects[object];
  area_lock ();
  if (o->refs <= 0 || --o->refs > 0)
    {
      area_unlock ();
      return;
    }
  if (o->pages)
    {
      o->refs = GOING;		/* neither found by name nor free */
      area_unlock ();
      pages_set (o->first, o->pages, 0);
      area_lock ();
      map_set (o->first, o->pages, 0);
    }
  memset (o, 0, sizeof *o);
  area_unlock ();
}

int
__unixlib_shm_own_open (const char *name, int oflag, mode_t mode)
{
  (void) mode;
  if (!shm_attach ())
    return -2;
  if (!name || strlen (name) >= NAME_LEN || !*name)
    return __set_errno (ENAMETOOLONG);

  __pthread_disable_ints ();
  area_lock ();
  int object = -1, spare = -1;
  for (int i = 0; i < OBJECTS; i++)
    {
      struct shm_object *o = &head->objects[i];
      if (o->refs > 0 && o->name[0] && !strcmp (o->name, name))
	object = i;
      else if (o->refs == 0 && spare < 0)
	spare = i;
    }
  int result;
  if (object >= 0 && (oflag & O_CREAT) && (oflag & O_EXCL))
    result = __set_errno (EEXIST);
  else if (object < 0 && !(oflag & O_CREAT))
    {
      /* W44: perhaps ARMEABISupport's (made while the table was full) */
      area_unlock ();
      __pthread_enable_ints ();
      return -2;
    }
  else
    {
      if (object < 0)
	{
	  if (spare < 0)
	    {
	      area_unlock ();
	      __pthread_enable_ints ();
	      static int said;
	      if (!said)
		{
		  said = 1;
		  fprintf (stderr, "UnixLib: the shared memory table is full "
			   "(%d objects): ARMEABISupport's from now on\n",
			   OBJECTS);
		}
	      return -2;	/* full: ARMEABISupport's */
	    }
	  object = spare;
	  struct shm_object *o = &head->objects[object];
	  memset (o, 0, sizeof *o);
	  strcpy (o->name, name);
	}
      result = new_fd (object);
      if (result < 0)
	result = __set_errno (EMFILE);
      else
	head->objects[object].refs++;
    }
  area_unlock ();
  __pthread_enable_ints ();
  return result;
}

int
__unixlib_shm_own_unlink (const char *name)
{
  if (state <= 0 || !name)
    return -2;
  int found = 0;
  __pthread_disable_ints ();
  area_lock ();
  for (int i = 0; i < OBJECTS; i++)
    if (head->objects[i].refs > 0 && !strcmp (head->objects[i].name, name))
      {
	head->objects[i].name[0] = '\0';
	found = 1;
      }
  area_unlock ();
  __pthread_enable_ints ();
  return found ? 0 : -2;
}

int
__unixlib_shm_own_is (int fd)
{
  return state > 0 && FD_OK (fd);
}

int
__unixlib_shm_own_close (int fd)
{
  if (!__unixlib_shm_own_is (fd))
    return __set_errno (EBADF);
  __pthread_disable_ints ();
  int object = fds[fd - SHM_FD_BASE];
  fds[fd - SHM_FD_BASE] = -1;
  object_unref (object);
  __pthread_enable_ints ();
  return 0;
}

int
__unixlib_shm_own_dup (int fd)
{
  if (!__unixlib_shm_own_is (fd))
    return __set_errno (EBADF);
  __pthread_disable_ints ();
  int object = fds[fd - SHM_FD_BASE];
  int result = new_fd (object);
  if (result >= 0)
    {
      area_lock ();
      head->objects[object].refs++;
      area_unlock ();
    }
  __pthread_enable_ints ();
  return result < 0 ? __set_errno (EMFILE) : result;
}

int
__unixlib_shm_own_ftruncate (int fd, long length)
{
  if (!__unixlib_shm_own_is (fd))
    return __set_errno (EBADF);
  if (length < 0)
    return __set_errno (EINVAL);
  unsigned want = ((unsigned long) length + PAGE - 1) / PAGE;
  int result = 0;
  __pthread_disable_ints ();
  int object = fds[fd - SHM_FD_BASE];
  struct shm_object *o = &head->objects[object];
  if (want > o->pages)
    {
      /* More pages: a new run; the contents move if nobody has it
	 mapped (else it can't grow: mappings would be left behind).  */
      if (o->pages && o->refs > 1)
	result = __set_errno (EBUSY);
      else
	{
	  area_lock ();
	  int first = find_pages (want);
	  if (first >= 0)
	    map_set (first, want, 1);
	  area_unlock ();
	  if (first < 0)
	    result = __set_errno (ENOMEM);
	  else if (!pages_set (first, want, 1))
	    {
	      pages_set (first, want, 0);
	      area_lock ();
	      map_set (first, want, 0);
	      area_unlock ();
	      result = __set_errno (ENOMEM);
	    }
	  else
	    {
	      unsigned was_first = o->first, was_pages = o->pages;
	      if (was_pages)
		memcpy ((char *) head + (size_t) first * PAGE,
			(char *) head + (size_t) was_first * PAGE,
			(size_t) was_pages * PAGE);
	      area_lock ();
	      o->first = first;
	      o->pages = want;
	      area_unlock ();
	      if (was_pages)
		{
		  pages_set (was_first, was_pages, 0);
		  area_lock ();
		  map_set (was_first, was_pages, 0);
		  area_unlock ();
		}
	    }
	}
    }
  if (!result)
    o->size = length;
  __pthread_enable_ints ();
  return result;
}

int
__unixlib_shm_own_fstat (int fd, struct stat *buf)
{
  if (!__unixlib_shm_own_is (fd))
    return __set_errno (EBADF);
  memset (buf, 0, sizeof *buf);
  buf->st_mode = S_IFREG | 0600;
  buf->st_nlink = 1;
  buf->st_size = head->objects[fds[fd - SHM_FD_BASE]].size;
  buf->st_blksize = PAGE;
  buf->st_blocks = (buf->st_size + 511) / 512;
  return 0;
}

const char *
__unixlib_shm_own_name (int fd)
{
  if (!__unixlib_shm_own_is (fd))
    return NULL;
  const char *name = head->objects[fds[fd - SHM_FD_BASE]].name;
  return name[0] ? name : NULL;
}

void *
__unixlib_shm_own_mmap (size_t len, int fd, unsigned long offset)
{
  if (!__unixlib_shm_own_is (fd))
    return (void *) __set_errno (EBADF);
  void *result;
  __pthread_disable_ints ();
  int object = fds[fd - SHM_FD_BASE];
  struct shm_object *o = &head->objects[object];
  if (offset % PAGE || offset + len > (size_t) o->pages * PAGE || !len)
    result = (void *) __set_errno (EINVAL);
  else
    {
      result = (char *) head + (size_t) o->first * PAGE + offset;
      area_lock ();
      o->refs++;
      area_unlock ();
      mapped[object]++;
    }
  __pthread_enable_ints ();
  return result;
}

/* munmap: 1 if ADDR was one of this program's mappings here (*RESULT
   set), 0 if it isn't in the area.  */
int
__unixlib_shm_own_munmap (void *addr, size_t len, int *result)
{
  if (state <= 0)
    return 0;
  char *a = addr;
  if (a < (char *) head || a >= (char *) head + (size_t) head->pages * PAGE)
    return 0;
  (void) len;
  unsigned page = (a - (char *) head) / PAGE;
  *result = __set_errno (EINVAL);
  __pthread_disable_ints ();
  for (int i = 0; i < OBJECTS; i++)
    {
      struct shm_object *o = &head->objects[i];
      if (o->refs > 0 && mapped[i] && page >= o->first
	  && page < o->first + o->pages)
	{
	  mapped[i]--;
	  object_unref (i);
	  *result = 0;
	  break;
	}
    }
  __pthread_enable_ints ();
  return 1;
}

/* Is ADDR in the area (msync and others: nothing to do)?  */
int
__unixlib_shm_own_holds (const void *addr)
{
  return state > 0 && (const char *) addr >= (const char *) head
	 && (const char *) addr < (const char *) head
	 + (size_t) head->pages * PAGE;
}

void *
__unixlib_shm_own_mapped_at (int fd, size_t *len)
{
  if (!__unixlib_shm_own_is (fd))
    return NULL;
  struct shm_object *o = &head->objects[fds[fd - SHM_FD_BASE]];
  if (!o->pages)
    return NULL;
  if (len)
    *len = o->size;
  return (char *) head + (size_t) o->first * PAGE;
}

/* At exit: this program's descriptors and mappings go; the last program
   removes the area.  */
void
__unixlib_shm_own_exit (void)
{
  if (state <= 0)
    return;
  __pthread_disable_ints ();
  for (int i = 0; i < FDS; i++)
    if (fds[i] >= 0)
      {
	object_unref (fds[i]);
	fds[i] = -1;
      }
  for (int i = 0; i < OBJECTS; i++)
    while (mapped[i] > 0)
      {
	mapped[i]--;
	object_unref (i);
      }
  extern void __unixlib_exit_trace (const char *, int);	/* W47 temporary */
  __unixlib_exit_trace ("shm unrefs done, users", head->users);
  if (__atomic_sub_fetch (&head->users, 1, __ATOMIC_ACQ_REL) <= 0)
    {
      int area = head->area;
      void *code = head->handler;
      unsigned pages = head->pages, phys_max = head->phys_max;
      head->magic = 0;
      /* W36: give every claimed page back (mapped out with 22, released
	 with 21), shrink the pool to nothing (23), then remove the area:
	 removing a PMP that still had pages didn't give them back on RISC
	 OS on Linux.  The bitmap is copied first: it's in the area.  */
      /* W47c: a static copy, not malloc: after Alt+Break's Stop a thread
	 may have been stopped part-way through malloc, and the heap can't be
	 trusted.  The area is AREA_MB, so the bitmap fits.  */
      static unsigned char map_copy[(AREA_MB * 1024u * 1024u / PAGE + 7) / 8];
      size_t map_bytes = (pages + 7) / 8;
      unsigned char *map = map_bytes <= sizeof (map_copy) ? map_copy : NULL;
      if (map)
	{
	  memcpy (map, page_map, map_bytes);
	  unsigned list[BATCH][3];
	  unsigned run = 0;
	  for (unsigned p = 0; p <= pages; p++)
	    {
	      if (p < pages && (map[p >> 3] & (1 << (p & 7))))
		{
		  list[run][0] = p;
		  list[run][1] = (unsigned) -1;
		  list[run][2] = 0;
		  run++;
		}
	      if (run && (run == BATCH || p == pages))
		{
		  int *at = (int *) list;
		  int left = run;
		  _swix (OS_DynamicArea, _INR (0, 3), 22, area, at, left);
		  for (unsigned k = 0; k < run; k++)
		    list[k][1] = (unsigned) -1;
		  _swix (OS_DynamicArea, _INR (0, 3), 21, area, at, left);
		  run = 0;
		}
	    }
	  if (phys_max)
	    _swix (OS_DynamicArea, _INR (0, 2), 23, area, -(int) phys_max);
	}
      _swix (OS_DynamicArea, _INR (0, 1), 1, area);
      _swix (OS_Module, _INR (0, 2), 7, 0, code);
    }
  head = NULL;
  state = -1;
  __pthread_enable_ints ();
}

#endif
