/* Thread stacks in UnixLib's own area (riscos-unixlib-web W30).
   Copyright (c) 2026 UnixLib Developers.

   A new thread's stack is an anonymous mapping in the program's own
   Physical Memory Pool area (sys/mman-pmp.c, W29) instead of an
   ARMEABISupport stack:

   - its pages are claimed when the thread is made, so a stack page never
     faults in on first touch (W1's commit for Thumb-2 code is not needed
     for these stacks);
   - the lowest page is a guard with no memory behind it, so running off
     the end of the stack stops the program at once instead of writing
     over whatever is below;
   - the stack isn't executable;
   - it goes with the program's area when the program exits.

   A handle is the address of the guard page.  The stacks are listed in a
   small table so that the stack holding an address can be found (as
   ARMEABISupport_StackOp 2 does); an ARMEABISupport handle is never in
   it.  When the own area can't be used (*Set UnixLib$MMap armeabi, the
   area is full, or the table is), the stack is ARMEABISupport's as
   before, and every function here passes such a handle on to it.

   The main thread's stack and the signal handler stack are made in
   sys/_syslib.s before any C runs and are still ARMEABISupport's.  */

#include <errno.h>
#include <stddef.h>
#include <sys/mman.h>
#include <swis.h>

#include <internal/os.h>
#include <internal/unix.h>
#include <internal/swiparams.h>
#include <pthread.h>

#ifdef __ARM_EABI__

extern void *__pmp_mmap (void *addr, size_t len, int prot, int flags);
extern int __pmp_munmap (void *addr, size_t len, int *result);

#define PAGE 4096u
#define OWN_MAX 256

static struct
{
  char *base;			/* the guard page; NULL if the slot is free */
  size_t len;			/* bytes, the guard page included */
  int dead;			/* freed, to be unmapped */
} own[OWN_MAX];

/* Unmap the stacks freed since last time.  A thread's stack is freed by
   the context switcher (pthread/context.c), which runs from an
   interrupt's callback, possibly while the interrupted code is inside a
   SWI such as OS_DynamicArea: so it only marks the stack, and the pages
   go here, from user mode, when the next stack is made.  */
static void
own_reap (void)
{
  for (int i = 0; i < OWN_MAX; i++)
    if (own[i].dead)
      {
	int result;
	__pmp_munmap (own[i].base, own[i].len, &result);
	__pthread_disable_ints ();
	own[i].base = NULL;
	own[i].len = 0;
	own[i].dead = 0;
	__pthread_enable_ints ();
      }
}

static int
own_slot (const void *handle)
{
  if (handle == NULL)
    return -1;
  for (int i = 0; i < OWN_MAX; i++)
    if (own[i].base == handle && !own[i].dead)
      return i;
  return -1;
}

/* A stack of SIZE bytes (rounded up to pages) with a guard page below.
   Returns its handle, or NULL.  NAME is for ARMEABISupport's.  */
void *
__unixlib_stack_alloc (size_t size, const char *name)
{
  size = (size + PAGE - 1) & ~(size_t) (PAGE - 1);
  own_reap ();

  /* The range as address space only (no memory: the guard stays so),
     then memory for all but the lowest page.  */
  char *p = __pmp_mmap (NULL, size + PAGE, PROT_NONE,
			MAP_ANON | MAP_PRIVATE);
  if (p != (char *) -1 && p != (char *) -2
      && __pmp_mmap (p + PAGE, size, PROT_READ | PROT_WRITE,
		     MAP_ANON | MAP_PRIVATE | MAP_FIXED) != p + PAGE)
    {
      int result;
      __pmp_munmap (p, size + PAGE, &result);
      p = (char *) -1;
    }
  if (p != (char *) -1 && p != (char *) -2)
    {
      int slot = -1, result;
      __pthread_disable_ints ();
      for (int i = 0; i < OWN_MAX; i++)
	if (own[i].base == NULL)
	  {
	    own[i].base = p;
	    own[i].len = size + PAGE;
	    slot = i;
	    break;
	  }
      __pthread_enable_ints ();
      if (slot >= 0)
	return p;
      __pmp_munmap (p, size + PAGE, &result);
    }

  void *handle = NULL;
  unsigned base;
  if (_swix (ARMEABISupport_StackOp, _INR (0, 3) | _OUTR (0, 1),
	     ARMEABISUPPORT_STACKOP_ALLOC, size >> 12, 1, name,
	     &handle, &base))
    return NULL;
  return handle;
}

/* 1 if HANDLE is one of ours.  */
int
__unixlib_stack_is_own (const void *handle)
{
  return own_slot (handle) >= 0;
}

void
__unixlib_stack_free (void *handle)
{
  int slot = own_slot (handle);
  if (slot < 0)
    {
      if (handle != NULL)
	_swix (ARMEABISupport_StackOp, _INR (0, 1),
	       ARMEABISUPPORT_STACKOP_FREE, handle);
      return;
    }
  own[slot].dead = 1;
}

/* The usable part of the stack: [*BASE, *TOP).  0, or -1.  */
int
__unixlib_stack_bounds (const void *handle, unsigned *base, unsigned *top)
{
  int slot = own_slot (handle);
  if (slot >= 0)
    {
      *base = (unsigned) own[slot].base + PAGE;
      *top = (unsigned) own[slot].base + own[slot].len;
      return 0;
    }
  if (handle == NULL
      || _swix (ARMEABISupport_StackOp, _INR (0, 1) | _OUTR (1, 2),
		ARMEABISUPPORT_STACKOP_GET_BOUNDS, handle, base, top))
    return -1;
  return 0;
}

/* The usable size and the guard's size, in bytes.  */
int
__unixlib_stack_size (const void *handle, size_t *size, size_t *guard)
{
  int slot = own_slot (handle);
  if (slot >= 0)
    {
      *size = own[slot].len - PAGE;
      *guard = PAGE;
      return 0;
    }
  unsigned s, g;
  if (handle == NULL
      || _swix (ARMEABISupport_StackOp, _INR (0, 1) | _OUTR (1, 2),
		ARMEABISUPPORT_STACKOP_GET_SIZE, handle, &s, &g))
    return -1;
  *size = s;
  *guard = g;
  return 0;
}

/* The stack holding ADDR (its guard page included), or NULL.  */
void *
__unixlib_stack_find (const void *addr)
{
  for (int i = 0; i < OWN_MAX; i++)
    if (own[i].base != NULL && !own[i].dead
	&& (const char *) addr >= own[i].base
	&& (const char *) addr < own[i].base + own[i].len)
      return own[i].base;
  void *handle = NULL;
  if (_swix (ARMEABISupport_StackOp, _INR (0, 1) | _OUT (1),
	     ARMEABISUPPORT_STACKOP_GET_STACK, addr, &handle))
    return NULL;
  return handle;
}

#endif
