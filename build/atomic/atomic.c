/* Copyright (C) 2026 Andrew Youll. BSD-2-Clause: see LICENSE. */
/* Stand-in for libatomic, which riscos-crossdev's GCC 16 test toolchain
   doesn't have yet (2026-11-19): the generic __atomic_* calls GCC makes
   for objects too big for LDREXD/STREXD (std::atomic<std::optional<double>>
   in WebKit 2.52, for example). One lock for all of them: these are rare.
   UnixLib's threads are pre-emptive within the task (PThreadTicker), so a
   spin lock that yields is enough; tasks don't share these objects. */
#include <sched.h>
#include <stdbool.h>
#include <string.h>

static volatile int lock;

static void take(void)
{
  while (__atomic_exchange_n(&lock, 1, __ATOMIC_ACQUIRE))
    sched_yield();
}

static void give(void)
{
  __atomic_store_n(&lock, 0, __ATOMIC_RELEASE);
}

void __atomic_load(unsigned size, void *src, void *dst, int order)
{
  (void) order;
  take(); memcpy(dst, src, size); give();
}

void __atomic_store(unsigned size, void *dst, void *src, int order)
{
  (void) order;
  take(); memcpy(dst, src, size); give();
}

void __atomic_exchange(unsigned size, void *ptr, void *val, void *ret, int order)
{
  (void) order;
  take(); memcpy(ret, ptr, size); memcpy(ptr, val, size); give();
}

bool __atomic_compare_exchange(unsigned size, void *ptr, void *expected, void *desired, int success, int failure)
{
  (void) success; (void) failure;
  bool same;
  take();
  same = !memcmp(ptr, expected, size);
  if (same)
    memcpy(ptr, desired, size);
  else
    memcpy(expected, ptr, size);
  give();
  return same;
}
