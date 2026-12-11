/* Map stack pages up front (riscos-unixlib-web W1).
   Copyright (c) 2026 riscos-unixlib-web.

   2026: ARMEABISupport gives each stack only its top page and maps the
   rest when a store first faults on it.  That works for ARM code, but on
   the Pi a fault from Thumb-2 code on a never-used stack page stopped the
   program (ThumbTest's ThumbStack, 2026-10-21; the PRM says data aborts
   from Thumb skip part of the usual handling).  JIT-compiled JavaScript
   is Thumb-2, so a program that runs it commits its stacks first: these
   functions touch every page from ARM code, so each is mapped through
   the normal ARM path before any Thumb-2 code runs on it.  */

#include <stddef.h>
#include <stdint.h>
#include <swis.h>
#include <pthread.h>
#include <unixlib/local.h>

#include <internal/swiparams.h>

/* Touch [base, top), page by page, from the top down (the order a
   stack grows).  A read then a write of the same byte: the contents are
   kept, and both reads and writes fault the page in.  */
void
__unixlib_commit_range (void *base, void *top)
{
  uintptr_t lo = ((uintptr_t) base + 0xFFF) & ~(uintptr_t) 0xFFF;
  uintptr_t p = (uintptr_t) top & ~(uintptr_t) 0xFFF;

  while (p > lo)
    {
      volatile unsigned char *q = (volatile unsigned char *) (p - 0x1000);
      *q = *q;
      p -= 0x1000;
    }
}

/* Commit the whole of the calling thread's stack.  Returns 0, or -1 if
   ARMEABISupport doesn't know the stack (for example a non-EABI build).  */
int
__unixlib_stack_commit (void)
{
#ifdef __ARM_EABI__
  int here;
  unsigned base = 0, top = 0;
  void *handle = __unixlib_stack_find (&here);

  if (handle == NULL)
    return -1;
  /* W30: an own stack is mapped already.  */
  if (__unixlib_stack_is_own (handle))
    return 0;
  if (__unixlib_stack_bounds (handle, &base, &top)
      || base == 0 || top <= base)
    return -1;
  /* Everything below the current frame; the pages above it are in use
     and so already mapped.  */
  __unixlib_commit_range ((void *) base, (void *) &here);
  return 0;
#else
  return -1;
#endif
}
