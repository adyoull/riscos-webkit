# riscos-unixlib-web

The UnixLib that Strada, the WebKit browser for RISC OS, is linked with: a
copy of [riscos-unixlib](https://github.com/adyoull/riscos-unixlib) with what a
browser engine needs beyond it. This file covers only what's different here.

**Now: 5.0.3.22-web94** (30 December 2026), on riscos-unixlib 5.0.3.22.

## Why a separate library

- **Some of it is only right for a program like Strada:** three large tasks that
  share code and memory, on machines where addresses run out before memory does.
- **New work is tried here first.** What proves itself and is useful to other
  programs goes back to riscos-unixlib; much already has (below).
- Released programs keep to the tested library.

## Rules

- **Private.** No releases, forum posts or public links.
- **Linked statically into the browser only**, from this repository's build
  folder. Never installed in a toolchain (`make install` refuses), never in
  riscos-crossdev, never a shared library.
- **SharedUnixLibrary is not changed.**
- **Versions** are riscos-unixlib's version, then `-webN`, such as
  `5.0.3.22-web94`. Tags are the same with a `v`. The branch is `mwc`.
- One change per commit, a CHANGELOG entry, `make patches`, `make check`, and a
  test, as docs/MAINTAINING.md says.
- Keep it close to riscos-unixlib: merge each release or candidate as it comes.
  Where theirs does the same job, take theirs.

## What only this copy has

| Part | What it does | Where |
|---|---|---|
| Memory of the task's own | Anonymous `mmap`, thread stacks and mapped files come from "<task> mmap" areas that go when the task ends, not ARMEABISupport's. A new area asks for less if 48 MB of addresses can't be had (web76) | `sys/mman-armeabi.c`, `sys/mman-pmp.c`, `pthread/ownstack.c` |
| Shared memory of its own | "UnixLib shared memory": the same address in every task, freed with its last user | `sys/shm-own.c` |
| Smaller heap areas | Further areas of the heap take 32 MB of addresses, not 128 (web75). When none can be made, `malloc` uses the mmap areas (web76) | `sys/brk.c`, `stdlib/alloc.c` |
| Stacks mapped in full | Needed for Thumb-2 code (below) | `pthread/stackcommit.c` |
| Unaligned access repaired | On the ARMX6, which traps it, the access is done a byte at a time and the program carries on. Each place is listed at exit (web58) | `signal/align.c` |
| Split program | Code may be above the application space, in a dynamic area the tasks share | `sys/_syslib.s`, `unix/unix.c` |
| Sockets moved between tasks | `__unixlib_socket_release`, `__unixlib_socket_adopt` | `netlib/socketxfer.c` |
| Work at the very end | `__unixlib_at_any_exit`, and `__ul_last_exit` (web78): called however the program ends, for what RISC OS doesn't tie to a program | `unix/unix.c`, `sys/brk.c` |

First made here, and now in riscos-unixlib: thread suspend and resume for the
garbage collector, giving a thread its VFP registers back after a Wimp poll, the
profiler, thread names in !Cores, a register block for each program's faults
(P172), and `poll` and `select` keeping time on worker cores (P179).

## Thumb-2 (for the JIT)

JavaScriptCore's JIT on 32-bit ARM makes Thumb-2 code only: its ARM
backend (ARM_TRADITIONAL) was removed from WebKit in November 2018
(r238439). RISC OS doesn't use Thumb, and the PRM (OS_AbortTrap) says data
aborts from Thumb are passed straight to the abort environment handler.
Reading the code suggests that may be enough:

- UnixLib's thread switch (`pthread/_context.s`, `__pthread_callback`)
  restores the whole saved PSR (`MSR SPSR_cxsf`, `MOVS pc, lr`), so the T
  bit and IT state come back with the thread.
- ARMEABISupport maps stack pages on demand from a data abort
  *environment* handler (`abort-asm.s`, installed with
  OS_ChangeEnvironment 3), and returns the same way, restoring the SPSR.

`tests/riscos/thumbtest.c` (ThumbTest.zip) checks this on the Pi. It showed
that a Thumb-2 store to a stack page never used before stops the program, so
stacks are mapped in full when they're made (W1). Strada's JIT has run this way
since November 2026.

## December 2026: Strada on several cores (web42 to web55)

From 9 to 11 December this branch took riscos-unixlib rc47 to rc69 in
fourteen merges, each tested with Strada on a Pi 4 with Multicore's MWC
(0.44 to 0.46c). Most of those releases came out of what Strada's stage 2
(WebKit's main thread on a worker core, `MiniBrowser$MainCore worker`)
showed. The details are in CHANGELOG.md; what mattered for the browser:

| web | riscos-unixlib | What it brought Strada |
|---|---|---|
| web42-45 | rc47-rc55 | Mutex fast path without the big lock; slowest calls (popen, fork, redirection); P78 busy pages |
| web46 | rc59 | Recoverable SIGSEGV/SIGILL; handlers stay set; worker faults reported with their pc |
| web47 | rc60 | Data races between cores fixed (pthread_once, the suspended flag, the big lock's owner check) |
| web48 | rc62 | fork/exec on a worker fails cleanly (ENOSYS); posix_spawn, getifaddrs, FIONREAD |
| web49 | rc63 | Malloc caches on worker threads, twice as deep; calloc/realloc through them (from Strada's LockStats) |
| web50 | rc64 | **No heap or mmap areas left at exit** when the exit runs on a thread whose stack is in the mmap area (this branch's W30 stacks). Strada had left 400-600 MB per session |
| web51 | rc65 | A cache for any thread on another core |
| web52 | rc66 | **`free (NULL)` returns at once** (WebKit's `fastFree (nullptr)`: 277,000 lock takings per Octane); `getauxval` |
| web53 | rc67 | mmap claims up to 512 KB ahead (`UnixLib$MMapAhead`); `UnixLib$MallocCacheDepth` |
| web54 | rc68 | Executable maps served from the page cache get execute access (rc67's map-ahead made the JIT take a prefetch abort) |
| web55 | rc69 | `__unixlib_malloc_cache_depth` followed whenever it's set |

Measured with Strada's stage 2 (Octane 2.0, Pi 4):

- **UnixLib's big lock taken by worker threads per Octane run:** 846,044
  (rc60) to 553,686 (rc64), 258,615 (rc66, `free (NULL)`), 176,129 (rc69
  at cache depth 2).
- **Forwarded OS_DynamicArea calls:** 3,000-3,500 to about 2,300 with
  map-ahead (rc68).
- **Octane, stage 2:** 4648 (rc60, MWC 0.45f) to 4955-5228 (rc66-rc69,
  MWC 0.46). A normal start with MWC is about 4950; with MWC unused,
  about 4450 on the same build.

Lessons for a program using this library on several cores:

- **Setting `__unixlib_malloc_cache_depth` needs rc69.** Before it, the
  depth was read when the program's first thread cache was made, which
  is before `main` (core-0 threads have caches too).
- **`*Set` is global.** `UnixLib$LockStats`, `UnixLib$MallocStats`,
  `UnixLib$MMapCache` and the like apply to every UnixLib program started
  after them: unset them after a test.
- **Run-to-run spread is large** in the garbage-collector-heavy tests
  (Octane's Splay ranged 2,151 to 5,710 on near-identical builds), so
  compare several runs, not one.

## Since then: web56 to web82

| web | riscos-unixlib | What it brought Strada |
|---|---|---|
| web56-57 | 5.0.3.14-rc1, rc14 | Joins of threads MWC has already ended |
| web58 | rc14 | **The ARMX6:** unaligned accesses repaired |
| web59-62 | 5.0.3.15-rc1 to rc7 | Sleeps as timed waits; the December audit's fixes; workers don't sleep holding the big lock |
| web65 | 5.0.3.15-rc9 | Thread priorities on worker cores (MWC 1.17) |
| web67-69 | 5.0.3.15-rc10, 5.0.3.16 | Rounding and `vasprintf` fixes; a thread that carries on from a fault keeps its registers |
| web70-71 | 5.0.3.16, 5.0.3.17-rc2 | Each program's own fault register block; core 0 gets the big lock first |
| web72-74 | 5.0.3.17 | Mutexes of zeros; `poll` keeps time on worker cores |
| web75-76 | 5.0.3.17 | **Addresses:** smaller areas, so four busy tabs fit on a Pi 4 |
| web77 | 5.0.3.18-rc1 | A fault on another core is always reported |
| web78 | 5.0.3.18-rc1 | `__ul_last_exit`: sound streams closed however a page task ends |
| web79 | 5.0.3.19-rc1 | A callback while the program is not mapped in is turned away, instead of stopping the desktop |
| web80 | 5.0.3.19-rc2 | A started task keeps its memory after a fault repaired before `Wimp_Initialise` |
| web81 | 5.0.3.19-rc2 | A file read into a buffer on a thread's own stack no longer aborts |
| web82 | 5.0.3.19-rc2 | `__ul_mmap_in_slot`: a program may have its mappings and heap in its slot |
| web83 | 5.0.3.19 | The final release: `pthread_join` no longer waits for ever for a thread that ended by itself; `getenv` keeps 8 values |
| web84 | 5.0.3.19 | Shared memory: a lock between programs. A page on a worker core and the network task could be given the same memory: blank pages, damaged data |
| web85 | 5.0.3.19 | Shared memory: 128 MB of addresses, the last 8 MB kept for small objects, so that messages always have room |
| web86 | 5.0.3.19 | `__ul_mmap_slot_info`: how full a program's slot is |
| web87 | 5.0.3.19 | malloc's thread caches fill slowly: 17 MB less in a quiet page task |
| web88 | 5.0.3.20-rc1 | RISC OS on Linux: core 0 could miss the lock between cores on newer processors. Folders on FAT32 drives are listed |
| web89 | 5.0.3.21-rc1 | A thread on another core starts and ends much faster: its stack comes from UnixLib's own mmap area (David Sharp) |
| web90 | 5.0.3.21-rc1 | `select` and `poll` with more than 32 file descriptors: sockets with nothing to read were given as ready |
| web91 | 5.0.3.22-rc1 | P192 as in riscos-unixlib; `select` and `poll` on duplicated sockets and after `vfork` (P193) |
| web92 | 5.0.3.22-rc2 | Quitting, and `exec`, with threads busy on other cores (P194 to P197) |
| web93 | 5.0.3.22 | The same code; the final version's number |
| web94 | 5.0.3.22 | A crash on another core whose signal handler declines it ends the program, and is written to stderr with its registers and stack |

## How it began: 5.0.3.4-web1

It started from riscos-unixlib 5.0.3.4-rc1, whose fixes riscos-unixlib had taken
back for a time and the browser needed. They have long been in both.

| Id | Change | Why the browser cares |
|---|---|---|
| C2 | `sysconf` names after `_SC_PAGE_SIZE` get their own values; one processor; `_SC_PHYS_PAGES` | WTF/JSC size thread pools and GC heaps from these |
| P3 | `pthread_once` per object, no global hold | `std::call_once`, lazily made singletons everywhere |
| P4 | `pthread_cond_timedwait` exact, wrap-safe deadlines | WTF's ParkingLot, run loops and timers |
| P5 | Semaphores block; `sem_timedwait` works | thread suspension for the JS garbage collector (see W3) |
| I1 | `.fini_array` run at exit | C++ static destructors |
| C1 | DDEUtils prefix measured correctly | start-up from a build environment |
| K11, A4 | fork/vfork child fixes | not used by the browser; kept to stay identical to rc1 |
| C3, C4 | `scanf` length modifiers; `fread`/`fwrite` after short transfers | general correctness |

## Building and testing

As riscos-unixlib (docs/MAINTAINING.md): `make sources`, `make lib`, `make check`
and `make riscos-tests`. Build it with GCC 10, not GCC 16. The browser's build
finds it through `UNIXLIB_WEB`.
