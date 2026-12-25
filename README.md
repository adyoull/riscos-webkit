# riscos-webkit

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="package/minibrowser/branding/strada-logo-dark.jpg">
  <img alt="Strada, web browser for RISC OS" src="package/minibrowser/branding/strada-logo-light.png" width="600">
</picture>

WebKit for RISC OS: a web browser port. WebKitGTK **2.52.6** on riscos-gtk
(GTK 3), built with riscos-crossdev's GCC 16.2 toolchain (binutils 2.45.1,
`arm-riscos-gnueabihf`, `GCC16=1 WEBKIT=2.52`) and riscos-unixlib-web, an
experimental UnixLib for this port, which is kept in this repository under
`unixlib-web/` (see "UnixLib-web in this repository" below). The browser
is **Strada** (`!Strada`, build 0.0.0.203 at the time of writing):
GTK's MiniBrowser as its front end for now. Inside, the name is still
MiniBrowser (`MiniBrowser$Dir`, the program file, `<Choices$Write>.MiniBrowser`,
`<Wimp$ScrapDir>.MiniBrowser`); the task, the window, the icon bar icon
(`!strada`), `!Help` and the zip are Strada.

**How it works, in pictures:** [docs/HOW-STRADA-WORKS.md](docs/HOW-STRADA-WORKS.md)
(the three tasks, the engines and their JITs, pages and video to the screen,
the cores, how it's built).

The [User Guide](docs/guide/index.html) (also in `!Strada.Guide`, and opened from the toolbar menu).

**Private, work in progress.** AI (Anthropic's Claude) has been used as a
coding assistant on this port.


Much of what follows was written for the 2.44.0 port (to 0.0.0.34) and is
kept as the record of why each change was made; the move to 2.52.6 is
described in `patches/webkitgtk-2.52.6-PORT-NOTES.md`, and the patch is now
`patches/webkitgtk-2.52.6-riscos.diff` (refreshed with `diff -u` against
`build/work/webkit252/stock`). The 2.44.0 patch is kept for reference.

**Strada is built from WebKitGTK 2.54.3 now** (0.0.0.365, 24 Dec 2026):
`patches/webkitgtk-2.54.3-riscos.diff` goes on the stock 2.54.3 source
(`git apply`). The 2.44 and 2.52.6 patches beside it are the earlier ports.

## Several cores: Multicore's MWC and "stage 2" (0.0.0.152 to 0.0.0.203)

On a Pi 4 with Multicore's MWC module, UnixLib (from riscos-unixlib rc30 or
so) runs a program's pthreads on the other three cores ("workers"); a
thread that calls a SWI a worker can't do is moved to core 0 for it
("forwarded"). Strada uses this two ways:

- **Normal start:** WebKit's own threads (the JIT compilers, the garbage
  collector's markers, the parsers, the network task's threads) run on the
  workers; each task's main thread stays on core 0 with the Wimp.
- **Stage 2** (from 0.0.0.338 the default on CPUs without LPAE, such as the
  ARMX6's, `*Set Strada$MainCore core0` for a normal start; elsewhere
  `*Set Strada$MainCore worker` before starting, from 0.0.0.152): the web content task's main thread, where the JavaScript
  runs, moves to a worker. A "pump" thread stays on core 0 for the Wimp and
  for the work that must be there. Pieces that make it work:
  - the pump ends the task on core 0 (0.0.0.161); frame round trips
    (162); idle turns left, turns end with the frame, yield rather than
    sleep (163-173); it waits on events (174);
  - SWI-heavy threads (GLib's worker, the socket threads) are kept on core
    0 (156, 158);
  - JSC's garbage collector marker count set from the worker count
    (`JSC_numberOfGCMarkers`, 177-182);
  - **a bigger JS heap in stage 2** (196: `JSC_smallHeapSize` 16 MB,
    `JSC_largeHeapSize` 128 MB, both only if not already set);
  - **JSC's CPU probes run on core 0 before the move** (197:
    `riscosCPUHasLPAE`, `isARMv7IDIVSupportedAtRunTime`,
    `isARMv8VRINTSupportedAtRunTime`);
  - **UnixLib's malloc cache depth 2** (`__unixlib_malloc_cache_depth = 2`
    in the stage-2 block of `WebProcessMainGtk.cpp`; it takes effect from
    UnixLib rc69/web55, 202). `UnixLib$MallocCacheDepth` overrides it.

### What was found, 9 to 11 December 2026

Measured on the owner's Pi 4 (RISC OS 5.31, MWC 0.44 to 0.46c), Octane 2.0
started from the browser, with MWC's `*MWCInfo` (forwarded SWIs, the
longest wait for each and its caller) and UnixLib's `UnixLib$LockStats` /
`UnixLib$MallocStats` files. Callers were named with `nm -n` of
`split/MiniBrowser-0x40000000` (the code area is at 0x7BEF0000, so take
0x3BEF0000 off an address).

- **Dynamic areas left after quitting** (400-600 MB a session, shown as
  "Abandoned memory maps"): UnixLib's exit ran on a thread whose stack was
  in the mmap area and skipped freeing it. Fixed in rc64 (P106, web50,
  0.0.0.193). Every run since ends with all MiniBrowser areas gone.
- **`free (NULL)` took UnixLib's big lock** (WebKit's `fastFree (nullptr)`:
  about 277,000 takings an Octane run). rc66 returns at once (web52,
  0.0.0.195).
- **RegExp lost half its score in stage 2** (523 against about 835 in a
  normal start). The cause: the garbage collector stopping the main thread,
  now on a worker, from core 0 far more often with the default heap sizes.
  The bigger heap (196) took RegExp alone to about 848. Turning the JIT off
  gave 71, so the JIT stays on.
- **OS_PlatformFeatures took up to 410 ms** in stage 2: JSC asked reason
  34 (LPAE) from the worker, which waited for core 0's next turn. Fixed
  both sides: the probes now run on core 0 first (197), and MWC 0.46c
  answers reasons 0 and 34 in any turn.
- **mmap map-ahead** (rc67, `UnixLib$MMapAhead`): forwarded OS_DynamicArea
  calls fell from 3,000-3,500 to about 1,900-2,400 a run. rc67's version
  gave pages from its cache without execute access and the JIT took a
  prefetch abort; fixed in rc68 (web54, 0.0.0.199).
- **Malloc cache depth:** depth 2 cuts the big lock's takings by about a
  third (to 176,129 a run, from 846,044 with rc60) with no measurable change
  in the score; depth 4 was slower. Before rc69 the depth was read when the
  first thread cache was made, before `main`, so setting it from Strada
  (199-201) did nothing ("depth 1" in LockStats).
- **WebAssembly** works in both a normal start and stage 2 (a test page
  that compiles and runs a module: same result, 12 ms and 9 ms).

Octane 2.0 on the Pi 4 (higher is better):

| Build | UnixLib | How started | Score |
|---|---|---|---|
| 0.0.0.193 | web50 (rc64) | MWC not used | 4431, 4508 |
| 0.0.0.193 | web50 (rc64) | normal, MWC on | 4947 |
| 0.0.0.191 | web48 (rc62) | stage 2 | 4732 |
| 0.0.0.193 | web50 (rc64) | stage 2 | 4846 |
| 0.0.0.194 | web51 (rc65) | stage 2 | 4913 |
| 0.0.0.195 | web52 (rc66) | stage 2 | 4955 |
| 0.0.0.196 | web52 (rc66) | stage 2, bigger heap | 5019 (RegExp 1022) |
| 0.0.0.197 | web52 (rc66) | stage 2, probes on core 0 | 4997 |
| 0.0.0.198 | web53 (rc67) | stage 2, depth 1 / 2 / 4 | 4969 / 5123 / 4867 |
| 0.0.0.199-200 | web54 (rc68) | stage 2 | 5088, 5081 |
| 0.0.0.201 | web55 (rc69) | stage 2 | 5228, 4716, 4949 |
| 0.0.0.202 | web55 (rc69) | stage 2, depth 2 applied | 4636, 5126 |

The spread between runs of one build is mostly Splay and SplayLatency (the
garbage collector): compare several runs, not one.

### Testing notes

- `*Set` is global: unset `UnixLib$LockStats`, `UnixLib$MallocStats`,
  `UnixLib$MMapCache`, `UnixLib$MallocCacheDepth`, `MiniBrowser$MainCore`
  and the like after a test, or every UnixLib program started later gets
  them.
- After about 25 starts in one session, Starter once failed with "Unable to
  allocate logical address space"; a restart cleared it. Not yet explained.

### Still open

- The helper tasks still hold the desktop for about 4.4 s at start (GTK
  starting in the web content and network tasks; 189 lets them poll
  sooner, but most of the time is before Wimp_Initialise).
- **The screen blanks for about a second** after the loading window goes,
  then comes back with the desktop and Strada's window. Screenshots every
  0.12 s caught no blank frame and the browser wrote nothing, so it looks
  like the display resyncing (a mode or overlay change) rather than
  something drawn. Not yet traced.
- Stage 2 is not the default: normal start with MWC is about as fast and
  has fewer moving parts.

## UnixLib-web in this repository

`unixlib-web/` is riscos-unixlib-web (branch `mwc`), added with `git
subtree` so the browser and the UnixLib it was tested with are kept
together for now. It is web55: riscos-unixlib 5.0.3.13-rc69 with this
port's own changes (W-numbered, in `unixlib-web/WEB.md` and
`unixlib-web/CHANGELOG.md`). Build it with GCC 10 (`make lib`), not GCC
16. `build/env.sh`'s `UNIXLIB_WEB` can point at it.

To take a new riscos-unixlib release: merge it in the standalone
riscos-unixlib-web clone (`make lib`, `make patches`, `make check`), then
bring that here:

```
git subtree pull --prefix=unixlib-web <path or URL of riscos-unixlib-web> mwc
```

Commits made here under `unixlib-web/` can go back the other way with
`git subtree push --prefix=unixlib-web <remote> <branch>`.

## What works (RISC OS 5.31 on Linux test bed, November 2026)

- WebKit's three processes run as three Wimp tasks (the browser, web
  content, network), talking over loopback sockets, with shared memory
  passed by name.
- Pages are drawn in software into shared memory and shown by GTK.
- HTML, CSS (flexbox, grid, gradients, shadows), web fonts, JavaScript
  with the JIT (below), Intl, canvas, SVG; PNG, JPEG, GIF and WebP
  pictures; forms and typing; links, Back.
- http and https; https by Mbed TLS inside the network task from 0.0.0.18
  (`gio-acornssl/tls-mbed.c`; RISC OS's AcornSSL module is still there:
  `*Set MiniBrowser$TLS acornssl`). See "https" below.

- `<video>` and `<audio>` (a `MEDIA=1` build, below), played by reelcore,
  riscos-ffmpeg's player core.
- Tabs, bookmarks, history, address-bar suggestions, and a page menu with
  Open Link in New Tab and Bookmark Link (below).
- Web Audio (the `MEDIA=1` build), out through SharedSoundBuffer (below).
- WebRTC (`MEDIA=1 WEBRTC=1`), by libdatachannel on Mbed TLS: data
  channels, and video calls with Google Chrome both ways (H.264 sent and
  received, VP8 received, the other side's Opus sound played), screen
  sharing, and cameras (a phone running IP Webcam or DroidCam, over the
  network; Linux's webcams under RISC OS for Linux running natively; a test
  pattern) (below).
- A front end tidied up in the RISC OS way (still GTK; a native Wimp one
  waits on riscos-gtk): tooltips with keys on every button, a padlock for
  the connection, the site's icon on its tab, tabs always shown with a +,
  Strada's menu on Menu anywhere on a page, a Choices window
  (`BrowserChoices.c`; `<Choices$Write>.MiniBrowser.Choices`), a page
  saying why a site couldn't be opened, with Try again.
- Saved passwords (`BrowserPasswords.c`): a script in its own script world
  notices logins and fills them in again (by itself on https pages); they
  are kept encrypted (AES-256-GCM, libgcrypt) in
  `<Choices$Write>.MiniBrowser.Passwords`, with an optional primary
  password (PBKDF2-SHA256, 150,000 rounds). `tests/ui/login-server.py` is
  a pretend site to try it on.

Not yet: a microphone (calls send no sound), a camera on RISC OS itself,
YouTube and other Media Source Extensions sites (they need a
reelcore that reads from the browser: asked of riscos-ffmpeg), a native
RISC OS front end, the Web Inspector, shared libraries (each task loads
its own copy of the program).

## The JIT

JavaScriptCore's JIT runs: the baseline JIT and the optimising one (DFG),
as on 32-bit ARM Linux. That JIT only makes Thumb-2 code, so all of
WebKit is built as Thumb (`-mthumb`). `build/build-webkit.sh` builds with
it (`JIT=0` builds the interpreter-only version, CLoop, as before; both
need riscos-unixlib-web 5.0.3.7-rc2-web6 with W21 or later). Every stack is mapped up front
(`__unixlib_commit_stacks`, `WTF/wtf/Threading.cpp`): on a Pi a Thumb-2
store to a stack page never used before stops the program.

On RISC OS on Linux, running natively (1.0.0018), the program is too big
(about 105 MB) for NativeSupport before 0.21 to patch its privileged
instructions, so UnixLib must not depend on that: riscos-unixlib's O1
(in riscos-unixlib-web from 5.0.3.6-web3) makes its mode changes through
the port's HAL device. Before that (W15, now dropped), the desktop
stopped as the browser started.

**On native RISC OS the JIT is on from 0.0.0.17** (the owner's
decision, 11 Nov 2026; 0.0.0.14 to 0.0.0.16 had it off there unless
`MiniBrowser$ForceJIT` was 1). 0.0.0.10 to 0.0.0.14 stopped as the web
task started with the JIT on: JavaScriptCore maps its JIT memory's guard
pages PROT_NONE, UnixLib's `mmap` zeroed them all the same, and
ARMEABISupport 1.08 on hardware really makes them unwritable ("abort on
data transfer" in `memset` from `mmap`). riscos-unixlib 5.0.3.8 maps such
memory writable, zeroes it and then protects it. `*Set MiniBrowser$NoJIT
1` still turns the JIT off.

**The JIT is on, except under an older NativeSupport.** RISC OS on
Linux's NativeSupport 0.20 to 0.28 patch code a program synchronises as
if it were ARM code; the JIT's code is Thumb-2, so a patched word breaks
it (the desktop froze on bbc.com; with 0.28 and the 5.31 ROM, links did
nothing). NativeSupport 0.30 leaves code in ARMEABISupport's `mmap#N`
areas (the JIT's pool) alone, also with the 5.31 ROM. `!Run` therefore
sets `JSC_useJIT false` only when a NativeSupport older than 0.30 is
loaded; native RISC OS has none. `*Set MiniBrowser$NoJIT 1` before
starting turns the JIT off anyway. In the kit (ROM 5.31-18, NativeSupport
0.30, SyncPatch On) bbc.co.uk loads with the JIT on and links to BBC
News and bbc.com articles work; 18,169 of 18,458 code synchronisations
were the JIT's, all left alone.

**`MiniBrowser` is a loader; the program is `Image`.** NativeSupport 0.21
and later patch a program as ARM code (from &8000 to the end its AIF
header gives) whenever the whole of it is synchronised while it is the
current application: at start-up, and also later, for instance when a
debugger such as EDT puts breakpoints in and synchronises the whole cache.
MiniBrowser's code is Thumb-2 and most of its 71 MB is data, so a patch
breaks it (its tables got rewritten at start-up; with EDT attached the web
process died). The loader (`package/minibrowser/loader/loader.s`, 376
bytes) reads `Image` to &8000 with OS_GBPB, so FileSwitch never
synchronises it as a program, and makes one whole-cache
OS_SynchroniseCodeAreas from the RMA while the AIF header describes only
itself. It then runs the header once with the real sizes (its own
zero-initialisation needs them), comes back, and makes the header describe
only itself for good before entering the program. NativeSupport leaves the
image alone ("Programs over 64 MB patched: 0", also after EDT has
attached); UnixLib's few privileged instructions trap and are emulated,
and O1 keeps them off the hot paths. In the kit, MiniBrowser starts and
loads bbc.co.uk and its articles with NativeSupport 0.20, 0.27 and 0.28
(the last with the 5.31-18 ROM).

Natively, a Thumb-2 instruction in an IT block could run when its
condition failed, after a fault inside the block (NativeSupport lost the
IT state on the way back; fixed in 0.27). WebKit is now built with
`-mrestrict-it`, so GCC only makes one-instruction IT blocks (none of the
86,000 longer ones remain), which is right with any NativeSupport: an
instruction that faulted had its condition met, and nothing follows it
in the block. The JIT's own code and the interpreter only put register
moves in IT blocks.

In the test bed, the start page's primes test takes 3.2 s with the JIT
and 20.9 s without, and all 15 of Octane's benchmarks give correct
results (`tests/riscos/octane`). Whole pages load no faster there:
the emulator has to translate every newly made or patched piece of code
again (Google: about 8 minutes, without the JIT 6). A Pi doesn't, and is
where the JIT should show.

## Memory

The three tasks are one program, so each holds a copy of it. To keep that
down (measured natively on RISC OS on Linux 1.0.0018, start page loaded):

- **ICU's data (30 MB) is shared.** The program links ICU's stub data;
  `!Strada.ICUData` is loaded before `main` into one dynamic area,
  "WebKit ICU data", which the other tasks find and use. The last task to
  end removes it (`Tools/MiniBrowser/gtk/main.c`). If the area can't be
  made, a task loads its own copy. `<Wimp$ScrapDir>.MiniBrowser.ICU`
  says what each task did.
- **Unused code is left out** (`-ffunction-sections -fdata-sections`,
  `--gc-sections`): code 64.4 MB to 57.9 MB.
- **The C heap is a dynamic area of its own** ("MiniBrowser Heap",
  `__dynamic_da_name`), so the WimpSlot is just the program and 4 MB.
  UnixLib adds further areas as the heap grows (each at most 128 MB:
  RISC OS's limit for one area). One block of 128 MB or more needs two
  areas side by side, and there isn't the address space for that with
  three tasks' areas under RISC OS on Linux (about 760 MB of dynamic
  area space in all): Octane's zlib test, which asks for one 128 MB
  ArrayBuffer, says "Out of memory" there.

Each task's slot went from 139,280K to 73,536K; the heaps are 28 MB for all three.
- **Only the web task has a JIT, with a 16 MB pool.** JavaScriptCore
  reserves its JIT's pool (32 MB on 32-bit ARM) in every task that starts
  it, in ARMEABISupport's mmap#N areas. The browser and network tasks run
  no page's JavaScript, so they get the interpreter and a 64 KB pool
  (`JSC_useJIT`, `JSC_jitMemoryReservationSize` in each task's own
  environment, main.c). mmap areas: 105 MB to 25 MB.

In all, about 520 MB to about 300 MB for the three tasks.

**From 0.0.0.23 (riscos-unixlib-web 5.0.3.9-web11, W29 and W30)** each
task's anonymous memory and its threads' stacks are in a dynamic area the
task owns, "MiniBrowser mmap" (96 MB of address space each), instead of
ARMEABISupport's mmap#N and stack areas:

- the area goes when the task ends, so nothing is left behind (before,
  every run left mmap#N areas, one on the owner's Pi still holding 21 MB);
- pages are claimed when mapped, so no abort handler maps them in on first
  touch;
- protection is real: the JIT pool's guard pages, and each thread stack's
  guard page, have no memory behind them, so running off the end of a
  stack or a buffer stops the task at once instead of writing over other
  memory; stacks aren't executable.

In the kit with the GPU test page, the three areas held 25.6, 11.3 and
9.2 MB, and the three mmap#N areas ARMEABISupport still makes (shared
memory between the tasks) held 1.4 MB; after Quit only those three empty
mmap#N areas were left. The main thread's stack and the signal stack stay
in ARMEABISupport's "UnixLib stacks". `*Set UnixLib$MMap armeabi` before
starting Strada gives the old way, to compare. When a task's area is
full, further memory comes from ARMEABISupport as before.

**From 0.0.0.32: no 100 MB area left behind per task.** Each run used to
leave three empty ARMEABISupport "mmap#0" areas of 100 MB (one per task:
fontconfig's caches and SQLite map files, and ARMEABISupport keeps an
area once a program has mapped anything through it). They hold no
memory but use up address space: after about 18 runs the tasks' heap
areas could only be 32 MB, and pages such as YouTube stopped the web
task (an allocation failing while it parsed a style sheet) or came up
unstyled. riscos-unixlib-web 5.0.3.10-web15 (W33) maps UnixLib's files
in its own area, which goes when the program ends. `*Set UnixLib$MMapLog
1` before starting reports anything that still goes to ARMEABISupport.
A restart clears areas left by earlier builds.

**From 0.0.0.33: no memory lost per run.** riscos-unixlib-web
5.0.3.10-web16 gives the memory of UnixLib's own areas back at exit
(W36): on RISC OS on Linux removing an area that still held pages didn't
return them, so every Strada run lost about 50 MB (on the Pi free memory
fell from 784 MB to 2 MB over a morning of testing). Mappings bigger than
the 96 MB area, or that don't fit any more (Octane's zlib test asks for
128 MB), go in further areas of Strada's own rather than ARMEABISupport's
(W34), so no "mmap#N" area is left behind either. The ICU data area and
the IPC table are released however a task ends, crash included
(`__unixlib_at_any_exit`, W35): a crashed task used to leave them counted
as used. Pi: free memory the same before and after a run with Octane.
Only a task killed from outside (no exit at all) can still leave
anything.

**Octane on the Pi 4 (0.0.0.33):** 3248, 3182, 3155 (Iris on the same Pi:
3186). Engine settings tried: `JSC_useConcurrentJIT true` 1749 (the
compiler thread hardly gets a turn: keep it off), `JSC_useConcurrentGC
false` 3182 (no difference). A profile of the web task during Octane: 61%
in JIT-made code, 10% JavaScriptCore's runtime, 8% compiling (DFG and
baseline, on the JavaScript thread), 5.5% slow paths, 4% GC, under 1%
malloc and the Wimp; `%` and `/` through fmod (no hardware divide in the
JIT) about 4%.

**From 0.0.0.34: faster than Iris on Octane.** Pi 4: **3334** (Iris
3186 and 3263 on the same Pi). Two changes in JavaScriptCore:
- Functions up to a bytecode cost of 100000 reach the optimising JIT
  (DFG), not Linux's 42403 for 32-bit ARM: zlib 6370 -> 9189 (Iris 8747,
  8942), nothing else worse. `JSC_maximumOptimizationCandidateBytecodeCost`
  still overrides it.
- Hardware divide: the DFG uses SDIV for integer `/` and `%` when
  OS_PlatformFeatures 34 says the CPU has it (flag 54: Cortex-A7/A15/A53/
  A72...; not the ARMX6's Cortex-A9, which keeps the old way). Decided
  when Strada starts, not built in. `*Set JSC_noIDIV 1` turns it off.
  fmodDouble takes the exact integer route for whole numbers either way,
  so every tier gives the same `%` result.

Tried and left alone: lower tier-up thresholds (`JSC_thresholdForJIT...`,
`...ForOptimize...`: 2948, Crypto much slower); Linux's inlining limits
put back to WebKit's (3059, Box2D slower). Where Iris is still ahead is
NavierStokes (7272 vs ~3600): its functions all reach the DFG early and
stay there (`JSC_reportDFGCompileTimes true`), and the same loops written
out (double arrays, `|0`, bilinear reads, closures) run at the same speed
in both browsers (`tests/riscos/nsb.html`), so the difference is somewhere
not yet found. Float64Array loops are 4x slower than Array ones in both.

## Tabs and the web content task (from 0.0.0.31)

Every tab shares one web content task (`related-view`; no process swap
on navigation), since each task is a copy of the whole program. Two
tabs loading the same site at once (the addresses Strada is started
with, or a tab reopened beside one showing the same site) met a race in
WebKit: before a page loads, the browser task tells the network task
that the web task may use the site's cookies and waits for its reply,
but for a site the web task already had it didn't wait, though the first
request could still be on its way. On a Pi 4 the second tab's load then
reached the network task first; the network task took it as forged and
had the web task ended (`NetworkConnectionToWebProcess`'s
`scheduleResourceLoad` check), so the shown tab was reloaded in a new
task and the hidden one was left empty, with no address.
`NetworkProcessProxy::addAllowedFirstPartyForCookies` now always sends
the request and waits for its reply on RISC OS: the network task handles
them in order.

`*Set WEBKIT_PROCESS_LOG 1` before starting logs which task each page
and navigation uses and why a task ends (`process:` lines: the browser's
in the Log, the network task's in its scrap log).

Closing a tab with its × now does what Ctrl-F2 does
(`webkit_web_view_try_close`: the page may ask first, and Reopen closed tab
remembers it). Ctrl-Shift-T arrives as Ctrl-T's accelerator (riscos-gtk's
key event has no Shift in it), so New tab reads Shift from the keyboard
(OS_Byte 129, INKEY(-1)) and reopens the last tab closed when it's held.

Still open: a web task ended that way doesn't always go away (its scrap
log stays open, and its memory, about 150 MB, stays used until it's
quit in the Task Manager).

## Video on the Pi's hardware decoders

`<video>` and `<audio>` play through reelcore, which decodes H.264 on the
VideoCore and HEVC on the Pi 4's HEVC block (ReelHWAccel, linked from
the riscos-ffmpeg devkit as `-lvcdec -lhevcdec`), and anything else on
the ARM. The Log's "Media stats" line at the end of each video says
which: decoder 1 VideoCore, 3 HEVC block, 0 ARM, 2 ARM after the
hardware failed part way. RISC OS doesn't free a hardware decoder when a
task is ended other than by a normal exit, and one left open breaks
hardware decoding in every program until a restart, so the web task
closes them (`reelcore_hw_close_all`) when a signal stops it: the ending
signals always, the fault signals only where JavaScriptCore has no
handler of its own (`MediaPlayerPrivateReel.cpp`).
Known: a video opened on its own (its address in the address bar, WebKit's
media document) is laid out tiny (a 1280x720 video drawn at 89x50; the
Log's "Media painted" line with `WEBKIT_POLL_STATS` set), though it plays.
`WEBKIT_POLL_STATS` also logs each video's size, length and sound
("Media opened").

## Media Source Extensions (from 0.0.0.32)

YouTube's player, and most video sites, don't give `<video>` a file:
their script fetches the video in pieces and hands them to a
`SourceBuffer` (MSE). `MediaPlayerPrivateReelMSE.cpp` plays that with the
same reelcore:

- **In:** each SourceBuffer gets fragmented MP4 (an initialisation
  segment, `ftyp`+`moov`, then `moof`+`mdat` fragments).
  `SourceBufferPrivateReel` cuts the appended bytes into top-level boxes
  and has libavformat ("mov", `use_tfdt`, `ignore_editlist`) read each
  fragment, with the initialisation segment in front, from memory into
  samples. WebKit's own `SourceBufferPrivate` does the buffering,
  removing, `buffered` ranges and quality switches.
- **Out:** the samples WebKit enqueues for playing are written as live
  Matroska (millisecond times, a cluster every 200 ms) into a queue per
  track (`ReelFeed`, 3 MB high water), which reelcore reads as an
  ordinary stream (`reelcore_open_io`): H.264 on the VideoCore, AAC
  through SharedSoundBuffer, the same as a file. An H.264 key frame
  carries its SPS and PPS, so a change of quality part way plays on.
  At the end of the stream the last cluster is written out.
- **Seeking and flushes:** reelcore is closed and opened on new queues
  starting at the target's key frame (WebKit enqueues from there), and
  told to seek to the target.
- **What's offered** (`isTypeSupported`, `MediaCapabilities`):
  `video/mp4` and `audio/mp4` with avc1/avc3 and mp4a.40, up to
  1920x1088 and 60 fps. VP9, AV1 and WebM are refused, so YouTube sends
  H.264 and AAC. On a processor without LPAE (the ARMX6's Cortex-A9) the
  biggest picture offered is 540 lines unless set (from 0.0.0.360): 480p
  from YouTube, up to 960x540 from iPlayer.
  `*Set Strada$VideoMax 720` before starting (360, 480, 720, 1080) sets it
  on any machine. `WEBKIT_MSE_LOG` (or `WEBKIT_POLL_STATS`) logs what the
  page asks for and each open, seek and flush ("MSE: ..."), and every
  5 s where it is, how far is buffered and how much is queued.
- **On the Pi (0.0.0.32):** YouTube's player opens MediaSource, gets
  480p H.264 + AAC, and Big Buck Bunny plays on the VideoCore (decoder 1,
  about 24 frames a second, sound). Not yet right: the first seconds are
  decoded slowly (the picture falls behind the sound), and after "Reject
  all" on YouTube's cookie question the page reloads and its player says
  "Something went wrong" before it asks for MediaSource. Being looked at.
- `*Set WEBKIT_CONSOLE_LOG 1`: pages' console messages and uncaught
  JavaScript errors go to the web task's log.

## Where the time went on a Pi 4, and what was done (from 0.0.0.30)

Profiled with UnixLib's sampler (`*Set UnixLib$Profile <prefix>`,
`tools/prof.py`) on the owner's Pi 4 under RISC OS on Linux, 0.0.0.28:
www.bbc.co.uk loaded and scrolled, and the GPU test page (painting).

| Where | Share (task's own working time) | Done |
|---|---|---|
| pixman's high-quality downscale (`separable_convolution`), on every paint of a shrunk picture | 9% of the web task (bbc.co.uk) | The shrunk copy is made once and kept with the picture (`CairoOperations.cpp`, `downscaledCopy`; decoded pictures only: `markSurfaceDecodedImage` in `ScalableImageDecoder.cpp`); later paints are 1:1 NEON copies. Same pixels. |
| Reading the monotonic clock (three SWIs, three 64-bit divisions a read) | 13% of the browser task, ~20% of the network task, 3-4% of the web task | riscos-unixlib-web W32: Linux's `clock_gettime` under RISC OS on Linux, no divisions natively. 3.90 us -> 1.70 us a read on the Pi. |
| Mbed TLS's big-number arithmetic: a full handshake (certificate signatures, P-384) for every connection | ~40% of the network task | Session resumption (`tls-mbed.c`: TLS 1.3 tickets, TLS 1.2 sessions, kept by host name); a resumed connection skips the certificates. `WEBKIT_TLS_LOG` says "resumed" or "certificates checked". From 0.0.0.32 a ticket that arrives while Strada is sending is kept and the send tried again (in 0.0.0.30-31 that send failed, "TLS write: ... NewSessionTicket": Octane's scripts and style sheet never loaded). Mbed TLS already used ARM's `umaal` assembler. |
| pixman gradients: a double -> 64-bit integer and a 64-bit integer -> float conversion per pixel, both libgcc calls on ARMv7 | ~10% of the web task (GPU test page) | `patches/pixman-riscos-gradient.diff`: integer step with 32 bits of fraction; 32-bit conversion. 2000 random gradients identical to the original on the host; pixman's tests pass. |
| libwebp decoding in plain C | ~1.5% of the web task | libwebp built with NEON (`build-deps.sh libwebp`). |

Also: JPEG (libjpeg-turbo), PNG (libpng), zlib (zlib-ng) and pixman's
fills, copies and compositing already used NEON. Left: riscos-gtk's
per-redraw red/blue swap (12% of the browser task painting; riscos-gtk's
code), cairo's path rasteriser and WebKit's own C++. `NEON=1` builds WebKit
itself for NEON and the Cortex-A72 (`build-webkit.sh`, own build folder).

**From 0.0.0.31:** GTK and GDK come from riscos-gtk's static devkit
3.24.52-23 (`GTK_SDK` in `env.sh`; `build-deps.sh gtk` copies its
libgtk-3.a, libgdk-3.a, libgailutil-3.a, headers and .pc files into the
sysroot, keeping the old ones as `.old`; everything under GTK is the same
version as before). Its redraw swaps red and blue with NEON (the Log says
"R/B swapped with NEON"), function keys with Shift and Ctrl and Print Scrn
reach Strada, and a link dragged to a Filer window is saved as a URI file.
The packages are built with `NEON=1` (WebKit compiled for NEON and tuned
for the Cortex-A72; `bin/MiniBrowser` of the static package is relinked
with the new GTK too).

## Speed

- **The tasks don't sleep while they're talking.** riscos-gtk's main loop
  waits in the Wimp 2 cs at a time and looks at GLib's descriptors in
  between, so a task asleep there didn't see a message from another of
  WebKit's tasks, or data on a socket, until its 2 cs were up; one
  resource took several such waits. Now a task that has just sent or
  received an IPC message, or had a descriptor ready, polls the Wimp
  without waiting (other tasks still get their turn each time) until
  100 ms pass with nothing happening, and whenever GLib asks to wait
  less than 1 cs (a 4 ms timer slept 1 to 2 cs each time) (`riscosNoteActivity`,
  `Shared/RISCOSWimp.h`; `*Set WEBKIT_NO_BUSY_POLL 1` before starting
  turns it off, to compare).
- **A busy task doesn't poll the Wimp at every chance.** A Wimp poll is
  two changes of task, and each costs a big program: its slot is mapped
  out and in again, and on RISC OS on Linux (`Kernel/c/LinuxC`,
  AMBControl reason 3: a fresh mmap of the whole slot) it then takes a
  page fault on every page it touches. `tests/wimp` (`!SwitchTest`,
  `build/build-wimp-test.sh`) measures it: in the emulator three tasks
  that each read 1000 pages of their slot per turn get a turn every
  150 ms, against 5 ms when the pages are in a dynamic area. Two places
  polled far too often:
  - GLib calls the poll function on every pass of the main loop, with no
    wait when it already has work. Now, with work to do or a wait under
    1 cs, the task looks at its descriptors and lets its threads run, and
    polls the Wimp only when it has kept the processor for as long as its
    last poll took (1 cs at least, 5 cs at most).
  - The thread that lets other tasks run during long JavaScript fires its
    trap every 50 ms whether or not JavaScript is running, so the first
    script after it (every timer's, in practice) polled the Wimp at once.
    Now only after 50 ms of this task running (up to 200 ms where a poll
    costs that much).
  Emulator, `!Strada.Test.speed`, before and after (both hybrid):
  `setTimeout(0)` 237 to 27 ms, 100 fetches at once 289 to 34 ms each,
  the JavaScript loop 20.2 to 3.2 s, an animation frame 937 to 585 ms.
  `*Set WEBKIT_POLL_STATS 1` before starting logs each task's main loop
  times (its own work, its threads, the Wimp) every 100 polls.
- **The split image** (`build/link-split.sh`, then `SPLIT=1` for
  `build/package-minibrowser.sh`): one copy of the program's code, in a
  dynamic area that all three tasks use; only each task's data in its
  slot (13.7 MB instead of 112 MB). A task switch then leaves the code
  alone. This is what a shared library would give, but GCCSDK's `-fPIC`
  can't be assembled as Thumb-2 (no relocation for `ldr rX, [rY,
  #__GOTT_INDEX__]`), and WebKit's JIT needs the whole build Thumb-2. It
  costs nothing at run time (the code is the ordinary non-PIC code) and
  nothing is compiled again.
  - `build/link-split.sh` links the ordinary build's objects three times,
    with the code at &40000000, &50000000 and &62340000 and the data
    always at &18000 (the linker's own script with two lines changed).
  - `tools/mksplit.py` compares the links: whatever differs is an address
    of code (472,000 words, 232,000 MOVT instructions, 139 distances in
    the exception tables; and 74,000 words in the data). That finds the
    linker's own veneers and GOT entries too. It then checks that it can
    turn the first link into each of the others exactly, and writes
    `Code` and `Data` (formats in the script).
  - The loader (`package/minibrowser/split`: `head.s`, `loader.c`,
    freestanding; it is the `MiniBrowser` file, 3 KB, run at &8000)
    loads `Data` into the slot; finds the area "Strada code <build>" or
    creates it, reads `Code` into it and adjusts it for where the area
    is (a multiple of 64K from where it was linked, so only MOVTs
    change, never MOVWs); adjusts the data; and enters the program.
    Its first &40 bytes look like an AIF header describing only itself
    (RISC OS on Linux's NativeSupport patches what the header at &8000
    says is the program), with the GOT pointer GCCSDK `-fPIC` objects
    want at &8038.
  - riscos-unixlib-web W22 and W23: UnixLib's checks that an address is
    program code allow code above the application space; and a split
    image exits through the loader's routine at &8004, which counts the
    tasks using the area and removes it with the last one. A task that
    dies without exiting stays counted: the area then stays, and the
    next start uses it (an area of another build with no users is
    removed at the next start).
  - Emulator, `!Strada.Test.speed`, hybrid 0.0.0.7 against split: an idle
    task's 2 cs sleep in the Wimp comes back after 21 ms (48), timer 12 ms
    (27), fetch one at a time 67 ms (439), 100 at once 13 ms (34),
    animation frame 195 ms (585), JavaScript loop 2.0 s (3.2).
  - The area was 97 MB (125 MB in 0.0.0.344). RISC OS 5's boot sequence
    (DALimit) limits a new dynamic area to 128 MB. From 0.0.0.345 the
    loader lifts that while it makes this area, if it needs to, and puts
    it back (`create_area` in `loader.c`).
- **Screen updates and messages between the tasks** (0.0.0.10; the
  figures are the emulator's, split image, `!Strada.Test.frames` and
  `.speed`). `*Set WEBKIT_POLL_STATS 1` logs, in each task: "Frame stats"
  (each stage of an update, every 50), "Message stats" (which messages
  the main thread's time went on), "Shared memory stats", and after the
  133rd and 333rd update a "Trace" of the last 160 points passed (Wimp
  poll in and out, socket read and write, handlers) with the clock, the
  same in every task, so the traces can be laid side by side. What they
  found, and what was done:
  - **A message read by a thread waited for a Wimp poll.** riscos-gtk's
    poll function always polls the Wimp once, and with a message waiting
    that poll took 10 to 15 ms (the other tasks' 2 cs sleeps run out and
    each takes a turn). Now, if a descriptor is ready and the Wimp was
    polled within the last 1 to 5 cs, the main loop handles it first
    (AuxiliaryProcessMain.cpp). The biggest gain: an update's hand-over
    (sent to acknowledged) went from 70 to 45 ms, a fetch's round trip
    from 67 to 52 ms.
  - **Each update's shared memory was made and thrown away.** 1.8 MB:
    14 ms to map, 12 ms for the first touch of its pages, 36 to 75 ms to
    free (`tests/wimp/shmtime.c`), and the browser task, last to hold it,
    paid for the freeing in every Update handler (43 ms; now 4). The web
    task keeps the last update's memory and uses it again when it fits
    (DrawingAreaCoordinatedGraphics.cpp; `WEBKIT_NO_UPDATE_REUSE=1` for
    the old way).
  - **The receiving task is woken** with a Wimp message
    (Message_StradaWake, &5B100: the base of StradaIPC's SWI chunk,
    allocated by ROOL on 17 Dec 2026; only ever sent to Strada's own tasks) instead of sleeping out its 2 cs
    (ConnectionUnix.cpp; `WEBKIT_NO_WAKE=1`). Worth about 10% on frames.
    Polling the Wimp straight after sending as well made fetches much
    slower (52 to 90 ms) and was taken out.
  - **No display link** for ordinary drawing: WebCore's own timer
    schedules frames in the web task, instead of a round trip to the
    browser task before each (`WEBKIT_DISPLAY_LINK=1` brings it back).
    A small gain.
  - Frames, before all this and after: a small box 85 to 61 ms, a plain
    colour over the window 197 to 63 ms, text 213 to 97 ms, a gradient
    334 to 213 ms (that one is the painting: 140 to 175 ms of it).
  - What a frame is now: painting, plus about 45 ms of hand-over: two
    changes of task at 7 to 13 ms each (RISC OS on Linux faulting in
    each task's data after the switch), the browser task's own work
    (4 ms for the update, 10 to 13 ms for GDK's frame), and the socket
    reads and writes. GTK and GDK's share is small.
- **After starting a task, ARMEABISupport's abort handlers are made this
  task's again** (0.0.0.11; `riscosReclaimAbortHandlers`,
  ProcessLauncherGLib.cpp). ARMEABISupport maps stack and mmap pages on
  first touch and keeps one global pointer to the current program's
  handlers, set when a program registers and by a Wimp filter on each
  return from Wimp_Poll; Wimp_StartTask returns with it at the new
  task's. On native RISC OS 0.0.0.10 stopped with "abort on data
  transfer" when the browser task made a thread straight after starting
  a web task: the faster main loop no longer polls the Wimp in between.
  RISC OS on Linux doesn't fault on those pages, so the emulator can't
  show it or the cure.
- **The hybrid build** (`build/link-mixed.sh`, then `MIXED=1` for
  `build/package-minibrowser.sh`; riscos-crossdev 1.11's mixed linking,
  with riscos-unixlib-web 5.0.3.7-web7): GTK and the 25 libraries under
  it come from riscos-gtk's `!GTKLibs` instead of being linked in, which
  takes 15 MB of code out of each task's slot and into SOManager's
  dynamic area, where a task switch doesn't touch it. UnixLib, WebKit and
  the rest are still linked in. Idle wake-ups cost 30% less in the
  emulator (48 ms against 70 ms). The program is an ELF file run by
  `!SharedLibs`; `!Run` boots `!SharedLibs` and `!GTKLibs` from
  `!Boot.Resources` and says what's missing. pixman, libjpeg-turbo, libpng
  and zlib are then `!GTKLibs'` (NEON chosen at run time), not the ones
  below. libepoxy stays linked in as well (`!GTKLibs'` has no EGL).
- **NEON in the drawing and picture libraries.** The riscos-gtk SDK's
  pixman, libjpeg-turbo, libpng and zlib have no NEON code.
  `build/build-deps.sh` builds its own into the merged sysroot (the SDK's
  are kept as `*.sdk`): pixman with its ARMv6 and NEON assembler
  (`patches/pixman-riscos-neon.diff` asks VFPSupport_Features whether the
  processor has NEON), libjpeg-turbo with SIMD, libpng with NEON filters,
  and zlib-ng in zlib-compatible mode. The last three are built for NEON
  outright (`-mfpu=neon`), so the browser needs a processor with NEON.
  `tests/neon/pixcheck.c` (`build/build-neon-test.sh`) checks pixman's
  NEON results against its C ones on RISC OS.
- **Test pages.** `!Strada.Test.speed` times timers, round trips between
  the tasks, frames, drawing and a little JavaScript.

### Shared memory between the tasks, and ARMEABISupport 1.08

Shared memory is passed by name; the receiver is told the address where
the first mapper has it and uses that (riscos-unixlib-web W21), because
two mappers upset ARMEABISupport 1.08's reference counts. Two rules
follow from a crash on native RISC OS (0.0.0.10 and 0.0.0.11):

- No address outlives the run. The table in which receivers acknowledge
  shared memory is a dynamic area of its own, "Strada acks", found by
  name with a count of its users (`riscosAckTable`, ConnectionUnix.cpp).
  It used to be shared memory with its address in a system variable.
- A told address is checked (W24, OS_Memory 24). If there is no memory
  there, the task maps the object itself and the log says
  "IPC: shared memory ...: no memory at &...".

Why it matters: a fault in ARMEABISupport's area at an address the task
has no mapping for reaches a Reporter call left in 1.08's abort handler.
Without Reporter loaded the handler runs into its own message text
("Illegal Instruction", registers full of "mmap_abort_handle"), never
clears its busy flag, and every program's page faults are then refused
("abort on data transfer") until the machine restarts.

### Floating point after a Wimp poll (native RISC OS)

The Wimp gives a task its VFP context back lazily when Wimp_Poll or
Wimp_StartTask returns (`Wimp07`: VFPSupport_ChangeContext with the lazy
flag). If another task used VFP meanwhile, the first VFP instruction
afterwards traps into VFPSupport's lazy handler, which restarts it at
`lr - 4`. That is right for ARM code; for a Thumb instruction lr is the
instruction + 2, so it restarts two bytes early, in the middle of the
instruction before or on a 16-bit one a second time. WebKit is all
Thumb-2. 0.0.0.9 to 0.0.0.12 stopped on the Pi with "Illegal
Instruction" two bytes before the main loop's first floating point after
the poll; other odd faults may have been the same thing.

`riscosReclaimVFP()` (RISCOSWimp.h; riscos-unixlib-web W25,
`__pthread_vfp_reclaim`, ARM code) activates the thread's context at
once. It is called straight after the poll function returns and after a
task is started, and no floating point may come before it. RISC OS on
Linux doesn't show the fault: VFP instructions don't trap there.
riscos-unixlib's test VFPPoll (`UnixLibTests-VFPPoll.zip`) checks this on
real hardware.

## The RISC OS front end (from 0.0.0.24)

Following the RISC OS Style Guide (Issue 3, 2015; `PRMs/Style.pdf`) and,
where it has nothing to say, NetSurf (the RISC OS browser people know) and
other browsers. `Tools/MiniBrowser/gtk/BrowserRISCOS.c` holds the RISC OS
parts; the keys are in `main.c` (`startup`), the menu in `BrowserWindow.c`.

- **Keys** (chapter 10's function keys; Alt is never used, as the Guide
  asks): F1 !Help, F2 the address (selected, to type over), ^F2 close tab,
  F3 / ^S Save page, ^F3 Save as text, F4 / ^F find, F5 reload, ^F5 / ^R
  reload bypassing the cache, F6 Hotlist, ^F6 / ^D bookmark, F7 History,
  F8 / ^U view source, F11 full screen, Escape stop, Print Scrn / ^P print,
  ^T new tab, ^Shift-T reopen the last tab closed, ^Page Down/Up next and
  previous tab, ^+ ^- ^0 zoom. Alt-Left/Right and Alt-Home are gone; back
  and forward are the buttons (Menu on them lists the pages), as NetSurf.
  riscos-gtk doesn't yet pass on Shift or Ctrl with a function key, Print
  Scrn, or Shift with a Ctrl-letter (`handoffs/2026-11-18-gtk-modified-function-keys.md`),
  so ^F2, ^F3, ^F5, ^F6, Print Scrn and ^Shift-T do nothing yet; the menu
  and ^W ^R ^D ^P cover them.
- **Save page** (F3): the page's HTML (the main resource as it came) through
  a Save box (riscos-gtk's GtkFileChooserNative: drag the icon to a
  directory display, or type a full name), typed HTML (&FAF). **Save as
  text** (^F3): the page's words (`innerText`), typed Text. A page with no
  text says so instead of saving an empty file.
- **View source** (F8): the HTML written to `<Wimp$ScrapDir>.Strada.SourceN`
  (the last ten), typed Text and run, so the user's own text editor shows it.
- **Files dropped** on a Strada window (`gdk_riscos_window_set_load_func`) or
  its icon bar icon (GApplication "open"): HTML, Text, PNG, JPEG, GIF, WebP,
  SVG and PDF are shown; a URI file (&F91, AcornURI) or URL file (&B28, ANT)
  opens its address. Any other type gets an error box, as the Guide asks.
- **Hotlist** (F6) and **History** (F7) are pages (`minibrowser-about:hotlist`,
  `:history`) in a new tab: a list with times, links and a box to narrow it.
- **Menu**: grouped as the Guide's menus are: New tab, New private window,
  Reopen closed tab | Save page..., Save as text..., Print..., Find in
  page..., View source | Bookmarks, History, Hotlist | Choices..., Help,
  Close tab. Quit is on the icon bar menu only (chapter 6). Items that open
  a dialogue box end in "...".
- **From 0.0.0.29:** the window's look follows the usual browser layout
  (owner's example: Chrome's): tabs along the top, from the left, each
  about 22 characters wide, on a darker strip, the chosen one the colour
  of the toolbar under it; the toolbar moves into the tab shown
  (`browserWindowPutToolbarInTab`; info bars go under it,
  `browser_tab_top_position`; closing a tab gives it back to the window
  first). Toolbar: Back, Forward, Reload/Stop, Home, the address, Bookmark,
  Menu (Find is on the menu, F4, ^F); flat buttons with 16-pixel pictures
  that light up under the pointer; a white address field with a blue edge
  while typing and a thin blue line at its foot while loading; the site's
  name in black and the rest of the address in grey. Style sheet in
  `browserWindowApplyStyle`. **The padlock now shows:** gio-acornssl gives
  GIO the server's certificate chain with Mbed TLS (`GioAcornsslCertificate`,
  `tls_mbed_peer_chain`), so WebKit knows an https page's security; before,
  peer-certificate was always NULL and no padlock appeared.
- **From 0.0.0.28:** the Save link box shows the URI file icon (riscos-gtk
  takes a Save box's icon from the name's extension, and a URI file has
  none, so `RISCOS_GTK_DEFAULT_FILETYPE` is set to `f91` while that box is
  open and put back after). Names offered in Save boxes stop at the last
  whole word instead of mid-word. A link dragged out of a page is still
  saved by riscos-gtk as a Text file "TextFile" holding the address (asked
  of riscos-gtk: a URI file instead).
- **From 0.0.0.26:** (0.0.0.26 made the menu button's menu a Wimp menu with
  the keys on the right; the owner found that odd for a toolbar's menu, so
  0.0.0.27 has the popover again.) **Save link as URI file...** on a link's menu: an AcornURI file
  (&F91: `URI 100`, the address, the link's text), for a directory or the
  pinboard. Save boxes chosen from a Wimp menu open once the menu has gone
  (else the click closing the menu closed the transient box too). A page
  with no title (text, a picture) is named after the last part of its
  address on its tab and in the window's title. No Inspect Element.
- **From 0.0.0.25:** shared memory between the tasks is in UnixLib's own
  shared area ("UnixLib shared memory", riscos-unixlib-web W31) instead of
  ARMEABISupport's: the same address in every task, an object freed with
  its last reference, the area gone when the last task ends.
- Checked in the QEMU kit (5.31-28): F3 Save box with the HTML icon, saved
  and typed &FAF; Save as text 20 KB of the test page's words, typed &FFF;
  F7 History page; F8 opened the source in Edit; ^W and the menu. Not
  checked: dropping files (the kit can't drag), the icon bar drop.

## https (Mbed TLS inside the network task, from 0.0.0.18)

Up to 0.0.0.17 every https connection went through RISC OS's AcornSSL
module. Measured on a Pi 4 with `tests/pi` (NetTest), fetching
www.bbc.co.uk's front page (885 KB): AcornSSL 1.3-1.6 s, with 150-425 ms
of the handshake spent inside the module in single calls (the desktop
stopped for each), and a receive with nothing to read waiting up to 10 ms
inside the SWI. Mbed TLS in the program: 480-725 ms, 27-82 ms of its own
work for the handshake. So from 0.0.0.18 the network task does TLS itself:

- `gio-acornssl/tls-mbed.c`: Mbed TLS 3.6 (TLS 1.2 and 1.3) on the UnixLib
  socket. Certificate authorities come from `InetDBase:CertData` (RISC OS's
  own list) and PackMan's CaCertificates if it's installed; a certificate
  that doesn't verify, or is for another name, is refused with Mbed TLS's
  reason in the error page.
- ChaCha20-Poly1305 suites are offered first: Mbed TLS's AES-GCM is plain C
  here (11 MB/s on the Pi against 82 for ChaCha20). Servers choose, and
  some (the BBC's) still pick AES-256-GCM. NEON AES and GHASH are to come.
- From 0.0.0.19 a handshake's next step is taken when the server's answer
  arrives on the socket, not at the next 10 ms tick.
- **Handshakes on MWC's worker cores (0.0.0.350).** They are four fifths of
  what TLS costs, nearly all calculation. With MWC loaded up to three are
  calculated at once on the workers; the socket calls stay on core 0
  (`tls-mbed.c`, "The handshake"). `*Set Strada$TLSCore core0` keeps them on
  core 0. A thread makes no system call to say it has finished (that waited
  for this task's next turn at the Wimp); the main loop looks, and deals with
  a finished one before the Wimp's turn (`AuxiliaryProcessMain.cpp`). Up to
  0.0.0.346 a waiting handshake also asked its socket again and again, up to
  40 ms at a time. Host test: `tests/host/gio-acornssl/run-mbed.sh` (thread
  and address sanitisers).
- Not there yet: ALPN (so no HTTP/2 over it), and
  accepting a certificate by hand.
- `*Set WEBKIT_TLS_TIMES 1` writes where TLS's time goes to the same log
  (handshakes, decrypting, sending, and the socket calls inside them), every
  five seconds of traffic. `tests/pi/tlsspeed.c` (TLSSpeed) measures the
  calculations alone.
- `*Set MiniBrowser$TLS acornssl` before starting goes back to AcornSSL.
  `*Set WEBKIT_TLS_LOG 1` writes each connection's protocol and suite to
  the network task's log (`<Wimp$ScrapDir>.WebKitNet<n>`).

## The JIT's cache flush on RISC OS on Linux (from 0.0.0.22)

JavaScriptCore flushes the processor's caches for every piece of code it
writes or patches (`ARMv7Assembler::cacheFlush`, `OS_SynchroniseCodeAreas`).
On RISC OS on Linux that SWI goes through NativeSupport, which looks for
privileged instructions to patch in each range: measured on a Pi 4 (BASIC,
20,000 calls), 193 us a call whatever the size, against 4.5 us for an
ordinary SWI. Loading www.bbc.co.uk made about 18,000 of them: 3.5 s, a
fifth of the web task's processor time. Linux's own cacheflush (system call
&F0002, through `IXSupport_LinuxSyscall`) takes 3 us there.

So the program is linked with `-Wl,--wrap=_kernel_swi` (MiniBrowser's
CMakeLists.txt, `build/link-split.sh`) and `__wrap__kernel_swi` in
`Tools/MiniBrowser/gtk/main.c` sends `OS_SynchroniseCodeAreas` with R0 = 1
to Linux's cacheflush when `IXSupport_LinuxSyscall` answers; on native
RISC OS it isn't there, the first try fails, and every call goes to
`OS_SynchroniseCodeAreas` as before. The JIT's header is unchanged (so no
twelve-hour rebuild). After it, the same page: the flush 16 cs instead of
430. Reported to ROL (`handoffs/2026-11-17-rol-os-synchronisecodeareas-193us.md`).

## The GPU, through RISC3D (from 0.0.0.21)

Where RISC3D has a GPU driver (Linux3D on RISC OS on Linux, V3DRender on
a Pi 4 running RISC OS), WebKit's compositor uses it:

- **What the GPU does:** it puts a page's layers together (TextureMapper,
  OpenGL ES 2 through riscos-mesa's EGL). Text and pictures inside each
  layer are still painted by the processor (cairo) and handed to the GPU
  as textures. So what gains is what moves layers about: 3D transforms,
  CSS animations and transitions of transform and opacity, and, with
  `always`, scrolling.
- **How a frame reaches the screen:** the web task draws off screen and
  reads the finished frame back into shared memory
  (`AcceleratedSurfaceDMABuf`'s shared-memory target, which WebKit has for
  displays without DMA-BUF); the browser task plots it with cairo as it
  plots any update, and makes no OpenGL calls itself.
- **Who decides:** `riscos_mesa_pick_renderer` (riscos-mesa 20.3.5-19 and
  later) says whether an OpenGL ES 2 context would be RISC3D's. If not,
  nothing changes: OpenGL in software is far slower than cairo here (the
  GPU test page in the emulator: 0.4 frames a second forced through
  software OpenGL, 7 to 11 painted by cairo).
- **Off by default from 0.0.0.22.** Measured on the owner's Pi 4 (RISC OS
  on Linux, Linux3D, V3D through Mesa 26.1.6) with the GPU test page:
  through the GPU 25.5 frames a second for the moving boxes and 23.5 for
  scrolling; painted by the processor 34.0 and 34.3. Reading each frame
  back (16 ms for 1020x663) costs more than the GPU saves. Also seen
  there: the 3D-turned box drawn wrongly, and the web task crashing on
  quitting (a thread still drawing while the program's exit handlers
  ran). Both open.
- **`MiniBrowser$GPU`** (a system variable, set before starting):
  - unset: never (the default from 0.0.0.22);
  - `on`: pages that ask for layers are put together by the GPU, the
    rest painted as before (WebKitGTK's "on demand");
  - `always`: every page;
  - `force`: as `always`, even when riscos-mesa would draw in software
    (for testing the path where there is no GPU).
- **The logs:** the browser's Log has a line starting "GPU:" saying which
  of these it is; the web task's log names the renderer
  ("GPU: pages are put together by V3D ...") when the first composited
  frame is set up, and with `WEBKIT_POLL_STATS` what reading frames back
  costs, every 100 frames.
- **`!Strada.Test.gpu`** (linked from the test page): three moving boxes
  and scripted scrolling, each timed for 5 seconds, to compare the
  settings.
- **riscos-mesa from !MesaLibs (from 0.0.0.102):** EGL, OSMesa and
  `libMesaGPU` (Mesa 26.1.6's driver for the Pi 4's GPU, which RISC3D
  reaches through V3DRender) are no longer linked in. Each task loads
  them at start from `!MesaLibs` (20.3.5-26 or later) through SOManager,
  with our own small loader, somlink (`package/minibrowser/somlink`):
  SOManager keeps one copy of their code for every program using them,
  each task gets its own copy of their data, and the Mesa functions the
  browser calls are stubs bound at start (`tools/gen-somlink.py`, run by
  `build/link-split.sh`). Strada stays a static split image: ld-riscos
  isn't used, as it would load the program into the slot. SOManager's
  workspace for the task is &8034-&8047, reserved in the split loader's
  header; somlink keeps the program's own GOT first in the table at
  &8038. The code area is about 20 MB smaller than with them linked in.
  `SOMLINK=0 build/link-split.sh` links them in as before (riscos-mesa
  20.3.5-26's devkit).
- **In the source:** `platform/graphics/riscos/PlatformDisplayRISCOS.h`
  (the switch, `riscos_webkit_gpu_mode`, and EGL started only when it is
  on), `egl/GLContext.cpp` (no sharing context: riscos-mesa keeps contexts
  that share in software; a pbuffer if a surfaceless context is refused),
  `UIProcess/gtk/HardwareAccelerationManager.cpp` and
  `AcceleratedBackingStoreDMABuf.cpp` (shared memory mode),
  `WebProcess/WebPage/dmabuf/AcceleratedSurfaceDMABuf.cpp` (the log lines;
  RGBA read-back and a swap where BGRA is refused).
- **Not there:** WebGL (it needs ANGLE built), video frames as textures,
  frames shown without the read-back (RISC3D's overlays).
- **Tested:** only the path itself, in the emulator, forced through
  software OpenGL. Not yet with a GPU.

## Downloads (from 0.0.0.20)

Up to 0.0.0.19 a download went nowhere: WebKit's default is the user's
Downloads folder, which RISC OS doesn't have. Now, when a download starts,
a RISC OS Save box opens (riscos-gtk's `GtkFileChooserNative`) with the
file's icon and the server's name for it: drag the icon to a directory
display or to another program, or type a full name and press Return.
The download waits for that, and Cancel stops it. When it has finished
the file's type is set from MimeMap (by the extension, else the server's
Content-Type), the bar says "Saved:" with the RISC OS name, and its
button opens the directory. The code is in
`Tools/MiniBrowser/gtk/BrowserDownloadsBar.c`.

## The disc cache (from 0.0.0.19)

Up to 0.0.0.18 nothing was ever stored: WebKit sizes its disc cache from
the disc's free space, UnixLib has no `statvfs`, and the size came out
as 0. Now:

- The size is fixed: 100 MB, or `*Set WEBKIT_DISK_CACHE_MB <n>` (0 turns the
  disc cache off). It is in `<Wimp$ScrapDir>.MiniBrowser.cache`.
- One file a resource. WebKit keeps bodies over a page in a second file
  with a hard link to it; RISC OS has no hard links, and on a Pi 4's SD
  card making and closing a file costs 8 ms against 4 ms to write 8 KB
  into it (`tests/pi`, NetTest).
- Files are read and written in the calling thread, with no thread made
  for each and no hand-over to the I/O queue for a read: a RISC OS file
  call stops the whole task whichever thread makes it, and each hand-over
  waits for UnixLib's ticker or the task's next turn. (With the threads a
  second visit to www.bbc.co.uk was 20 s slower than no cache in the
  emulator; without them the network task's share is about 3 s.)
- A record's date isn't updated when it is read (a disc write per read),
  so records are dropped by age, not last use.
- The cookie and HSTS databases are put in SQLite's write-ahead mode
  before libsoup opens them (555 ms against 211 ms for a small database
  made, filled and reopened on the Pi).
- In the emulator a second visit is no quicker than the first (the page's
  own work dominates there, and its network is quick). The Pi, with real
  handshakes and downloads, is where it should show.

## Starting, and links from other programs

`!Run` ends by running `Starter`, a small BASIC Wimp task ("Strada
links" in the Task Manager), not the browser:

- **At once:** an icon bar icon and a loading window (the logo banner,
  the version under its "Strada", "Loading..."; `Splash` is its sprite, made from
  `branding/strada-logo-light.png` by `icon/mksprites.py`). Then it starts
  the browser (`Start`: the WimpSlot and `Run MiniBrowser`) with
  Wimp_StartTask, which returns when the browser first polls the Wimp:
  by then the browser's own icon is on the icon bar and Starter's goes.
  The loading window stays until the browser's first window is up
  (`Strada$Ready`, set from `Tools/MiniBrowser/gtk/main.c`), 60 seconds
  at most.
- **While the browser runs:** it answers the Acorn URI handler's
  Message_URI_MProcess (&4E382, with Message_URI_MProcessAck &4E384) and
  the ANT Message_OpenURL (&4AF80, acknowledged) for http: and https:
  addresses, and gives each to the browser by running `Start <address>`:
  riscos-gtk's one-copy rule hands it to the running copy. It goes when
  the browser's task does (Message_TaskCloseDown).
- **A copy already running:** Starter runs `Start` straight away, no
  window, and the address goes to the running copy.
- **How the running copy gets it (from 0.0.0.31):** riscos-gtk 3.24.52-23
  hands a second copy's command line to the running one as files to open,
  so an address arrives as a file name in RISC OS's spelling, "/" and "."
  swapped (`https:..www/bbc/co/uk.`). `openFilesFromIconBar` in `main.c`
  turns http: and https: names back into the address and opens it in a
  tab of its own (`browser_window_open_in_new_tab`), which is shown.
- **If anything in Starter fails** it runs `Start` directly, so the
  browser still starts.
- **Reading the code (from 0.0.0.188):** Starter makes the shared
  "Strada code" area and reads `Code` (about 140 MB) into it 2 MB at each
  null event ("Loading... n%", then "Starting..."); the loader only adjusts
  it. The desktop held for 1.4 s at start instead of 8.6 s. A second start
  while Starter is reading says "Strada is already starting".
- **The helpers (from 0.0.0.189):** the web content and network tasks
  start their yield thread before `gtk_init`; it polls once Wimp_Initialise
  has worked (`WEBKIT_LATE_YIELD` gives the old order).
- **The browser's output (from 0.0.0.203):** `Start` sends the browser's
  stdout and stderr to `<Wimp$ScrapDir>.MiniBrowser.Browser`, as the
  helpers' already go to `WebKitWeb<n>` / `WebKitNet<n>` there.

`!Boot` names Strada in `Alias$Open_URI_http`/`https` and
`Alias$URLOpen_http`/`https` only when no other browser has (NetSurf and
Iris set them too): the URI handler runs that program when no running
task claims an address, then sends the address again as a message; the
ANT way puts the address on the command line.

The messages go through Starter because the riscos-gtk this is linked
with has no way for a program to receive a Wimp message of its own
(asked for: `handoffs/2026-11-11-gtk-wimp-message-hook.md`). Addresses
Strada can't show (mailto: and so on) are not passed out to URI_Dispatch
yet.

### Giving the desktop its turn (the yield thread), and finding where time goes

On the owner's Pi 4 (native RISC OS, JIT off) loading bbc.co.uk, the
network task worked for about 450 ms between Wimp polls, the web task 60
to 210 ms, and the browser task's polls took 190 to 570 ms to come back:
two or three turns a second for the desktop. From 0.0.0.17:

- **A yield thread in the web content and network tasks**
  (`riscosWimpYieldThread`, AuxiliaryProcessMain.cpp; the owner's idea:
  "can't you use pthreads and pthreadticker?"). PThreadTicker gives it a
  turn every centisecond whatever the main thread is doing; when the task
  has kept the processor for four times what a poll costs (10 to 100 ms)
  it calls Wimp_Poll itself with every maskable event masked, so the Wimp
  keeps those for the main thread and returns a null event after the
  other tasks' turn. Those tasks have no windows, so nothing unmaskable
  can arrive (one is logged and dropped if it does). Not in the browser
  task (windows; it may be inside a redraw). It can't interrupt a SWI.
  `WEBKIT_NO_YIELD_THREAD=1` off; `WEBKIT_YIELD_MS=n` a fixed time.
- **Holds go by what a poll costs, not by how long the last one took**
  (`riscosWimpPollFloor`, `riscosWimpHold`, RISCOSWimp.h): the last
  poll's time includes every other task's work, so three busy tasks each
  held on for the maximum. A poll with nothing to do costs about 0.25 ms
  on the Pi and 7 to 30 ms under RISC OS on Linux.
- **Poll stats** now end with the yield thread's turns and the poll cost.
- **A profile** (riscos-unixlib-web W27): `*Set UnixLib$Profile
  <Wimp$ScrapDir>.MiniBrowser.Prof` before starting; each task writes
  `Prof<pid>` when it exits normally. `tools/prof.py
  build/out/Strada-<n>.syms Prof<pid>` names the functions (the `.syms`
  file is `nm -n` of that build's split link, kept by hand beside the
  zip; `-static.syms` for the static one).
- A cookies or HSTS file that is no longer an SQLite database is removed
  at start (`riscosRemoveDamagedDatabase`): libsoup otherwise fails every
  query for the rest of the run.

Kit (5.31-24, bbc.co.uk through the relay): no stray events, no faults;
the network task gave 134 extra turns in its busiest hundred polls.

## Building

```sh
build/fetch-sources.sh        # WebKitGTK, ICU and the libraries, from Ubuntu's archive (checked)
build/build-icu.sh            # ICU: host tools, then static RISC OS libraries
build/build-deps.sh           # libxml2, sqlite, libwebp, libsoup 3, HarfBuzz... into the sysroot
build/build-gio-acornssl.sh   # GIO's TLS on AcornSSL, into the sysroot
build/build-webkit.sh         # WebKitGTK and MiniBrowser with the JIT (hours; needs a 4 GB swap file)
build/package-minibrowser.sh  # build/out/!Strada and Strada-<build number>.zip (package/minibrowser/VERSION, e.g. 0.0.0.1)
```

Settings in `build/env.sh`: `RCD_DIR` (riscos-crossdev with its
toolchain), `UNIXLIB_WEB` (riscos-unixlib-web, `make lib` done),
`GTK_SDK` (riscos-gtk's static devkit, unpacked; `build-deps.sh gtk` after
changing it), `MESA_DEVKIT`. After changing WebKit's sources in
`build/work/webkit`, `build/build-webkit.sh build` rebuilds (in
`build/work/webkit-jit-build`; `webkit-build` with `JIT=0`); regenerate the patch with
`cd build/work/webkit && diff -ruN orig/webkitgtk-2.44.0 webkitgtk-2.44.0`
(2.44.0; for 2.52.6, `GCC16=1 WEBKIT=2.52 WORK=build/work16` and the
patch's sections refreshed against `build/work/webkit252/stock`).

**Video and audio.** `MEDIA=1 build/build-webkit.sh` (and
`MEDIA=1 build/package-minibrowser.sh`) builds with `<video>`/`<audio>`
on, in `build/work/webkit-jit-build-media`, against the riscos-ffmpeg
devkit unpacked in `build/work/ffmpeg-devkit` (`REEL_DEVKIT`).
GStreamer is off; `Source/WebCore/platform/graphics/reel/MediaPlayerPrivateReel.cpp`
is the player:
- reelcore opens the address itself (`file:`, `http:`, `https:`), with the
  page's user agent and referrer;
- sound goes through SharedSoundBuffer and is the clock; from 0.0.0.18
  reelcore keeps 2 s of sound ahead (`reelcore_set_audio_lead`, riscos-ffmpeg's
  io1 devkit; `*Set WEBKIT_SOUND_LEAD` 0.1 to 3 to try another), and with
  `WEBKIT_POLL_STATS` a "Media stats" line is written when a player closes;
- `reelcore_update()` runs from a timer on the web task's run loop;
- each new picture is drawn at the size it's shown into a Cairo image and
  painted into the page.

H.264 goes to the Pi's VideoCore and HEVC to the Pi 4's HEVC block; VP8,
VP9, AV1, AAC, Opus, Vorbis and MP3 are decoded in software. reelcore's
SDL2 audio isn't used (`build/reel/sdl-none.c` stands in for it). Some
of riscos-ffmpeg's libraries are GPL 2, so the media build as a whole is
GPL 2 (`Licences.Media` in the application). The WimpSlot now counts the
program's zero-initialised data (9 MB more in the media build).

Known: a video opened on its own (a link straight to a `.webm`) is laid
out far too small; under QEMU's emulated CPU the pictures fall behind the
sound and most are dropped (the sound stays right).

**Tabs, bookmarks and history** (`Tools/MiniBrowser/gtk/BrowserPlaces.c`,
`BrowserWindow.c`):
- Bookmarks and History are text files in `<Choices$Write>.MiniBrowser`,
  in the window menu, with the address bar suggesting from both.
- The last session is restored when MiniBrowser starts without an address
  (not yet tried on RISC OS).
- New tabs share the web content task (`related-view`), since each task
  is a whole copy of the program.
- The page menu on a link adds Open Link in New Tab and Bookmark Link. The
  link last under the pointer is used when riscos-gtk's Menu click reaches
  WebKit away from it.

**WebRTC.** `MEDIA=1 WEBRTC=1 build/build-webkit.sh` (after
`build/build-webrtc-deps.sh`; packaged with `MEDIA=1 WEBRTC=1
build/package-minibrowser.sh`) builds in `build/work/webkit-jit-build-media-rtc`
with `RTCPeerConnection` and data channels. Neither of WebKit's WebRTC
backends was usable (GStreamer's `webrtcbin` isn't ported; libwebrtc isn't
in WebKitGTK's source), so there's a third,
`Source/WebCore/Modules/mediastream/libdatachannel/`, on
[libdatachannel](https://github.com/paullouisageneau/libdatachannel) 0.23.2:
- ICE by its libjuice (STUN and TURN over UDP and TCP), DTLS by Mbed TLS
  3.6 (no OpenSSL), data channels by usrsctp, all static
  (`build/build-webrtc-deps.sh`, `patches/libdatachannel-riscos.diff`);
- `LDCConnection.cpp` is the only file that calls libdatachannel, built
  with `-fexceptions` (libdatachannel throws; WebKit is built without
  exceptions); `LDCPeerConnectionBackend.cpp` does offer/answer,
  candidates and states, `LDCDataChannelHandler.cpp` the channels,
  `LDCTransportBackends.cpp` the SCTP, DTLS and ICE transports (so
  `connectionState` and `pc.sctp` work);
- host candidates are given as they are, not as mDNS names (as WebKit's
  GStreamer backend does);
- audio and video (`LDCRtpBackends.cpp`): each transceiver is a
  libdatachannel track (an SDP section). Sent: H.264 from x264 (baseline,
  zero latency, 600 kbit/s, through FFmpeg), packetised by libdatachannel,
  with RTCP sender reports, NACK resends and a keyframe whenever the other
  side asks (PLI, FIR). Received: H.264 (libdatachannel's depacketiser) and
  VP8 (one of our own, RFC 7741), decoded by FFmpeg on a thread of their
  own; Opus decoded and played through SharedSoundBuffer while a `<video>`
  or `<audio>` shows the call. In an answer, each section is cut down to
  one codec (H.264 constrained baseline first, then VP8; Opus) with no
  RTX, FEC or transport-cc. `addTrack()` reuses the other side's
  transceivers (JSEP's rule), and `track` events carry the other side's
  streams;
- Strada is always the DTLS client (`setup:active`, also in its offers):
  Mbed TLS as a DTLS server can't take a ClientHello in fragments, and
  Chrome 157's comes in fragments (`patches/libdatachannel-riscos.diff`);
- capture (`platform/mediastream/riscos/`): a network camera when
  `MiniBrowser$Camera` is an http:// address (`*Set MiniBrowser$Camera
  http://192.168.1.20:8080/video` for IP Webcam on Android, port 4747 for
  DroidCam; `http://user:pass@host:port/video` with a login):
  `NetworkCameraSourceRISCOS` reads the MJPEG stream on a thread of its own
  (plain sockets, each JPEG found by the part's Content-Length or its
  markers, only the newest decoded), and it comes first, as the default
  (`tests/rtc/mjpeg-server.py` stands in for the phone); cameras are also Linux's V4L2
  webcams when RISC OS runs natively on Linux (`LinuxCameraSourceRISCOS`:
  YUYV or MJPEG through `IXSupport_LinuxSyscall`, as LinuxCodec does; QEMU
  doesn't pass the ioctls on, so it's untested here) and "RISC OS test
  pattern" (colour bars and a clock, 640 x 480 at 15 fps); the microphone
  is "Silence"; `getDisplayMedia()` gives "RISC OS screen", read from screen
  memory (OS_ReadVduVariables, 32 and 16 bits a pixel) 5 times a second at
  up to 1280 x 720. `<video>` shows a MediaStream with
  `MediaPlayerPrivateMediaStreamRISCOS`; pictures are BGRA
  (`VideoFrameRISCOS`, swscale for I420). Strada turns screen capture on
  (WebKit does only for Macs and GStreamer builds).

Tested (8 November 2026, the QEMU kit, ROM 5.31-18, NativeSupport 0.31):
`tests/rtc/loopback.html` passes (messages both ways in about 10 s under
QEMU), and so does `tests/rtc/peer.html` against Chromium 141 on the build
machine (Mbed TLS's DTLS with Chrome's BoringSSL; 3 pings and replies in
13 s). Video calls (`tests/rtc/call.html`, against Google Chrome 157 on
the build machine, whose fake camera is the other side): Strada calling
and Strada answering both pass (each side shows the other's 640 x 480
H.264; Strada's x264 manages about 1.5 pictures a second under QEMU's
emulation), VP8 from Chrome is shown, and sharing the RISC OS screen
(1152 x 720) passes. With `MiniBrowser$Camera` set to
`mjpeg-server.py`'s stream, Strada calls Chrome with that picture. `tests/rtc/camera.html` shows the test pattern in a
`<video>` and a canvas. `getUserMedia()` needs a secure page: http:// is
one only for localhost, so the kit opens the pages as files with
`&server=http://10.0.2.2:8000` (`signal-server.py` allows that). WebKit's GTK service-worker provider and `parseIceCandidateSDP`
assumed GStreamer: the first falls back to the plain `WebRTCProvider`, the
second is in `LDCPeerConnectionBackend.cpp`.

RISC OS changes in the libraries: Mbed TLS gets its random numbers from
CryptRandom (`/dev/urandom`) and a millisecond clock
(`build/rtc/mbedtls-riscos.c`); libjuice too, and lists the machine's
addresses with SIOCGIFCONF or, failing that, from the default route;
usrsctp uses BSD 4.4 `sockaddr`s (`sa_len`); libdatachannel starts 4
threads (UnixLib's processor count isn't one). `tests/rtc/dctest.cpp`
(`build/build-rtc-test.sh`) is two peers in one program, without WebKit.

**Web Audio** (on in every `MEDIA=1` build; `Source/WebCore/platform/audio/riscos/`):
- out through SharedSoundBuffer and StreamManager (John Duffell's, not
  included; `!Run` loads them, with SharedSound, if they're in
  System:Modules), 48 kHz, about 100 ms queued, from a thread of its own;
- `decodeAudioData()` and the HRTF panner's responses (`Composite.wav`) by
  FFmpeg from the riscos-ffmpeg devkit; FFTs by FFmpeg's `av_tx` (checked on
  RISC OS by `tests/rtc/fftcheck.c`);
- media-session D-Bus notifications are off on RISC OS
  (`MediaSessionManagerGLib.h`): looking for the session bus spawned
  `dbus-launch` and waited, and a page's first `AudioContext` never returned;
- `HRTFElevation.cpp` uses the concatenated responses (as Cocoa and
  GStreamer builds do), or the panner is silent.

`tests/rtc/webaudio.html` (QEMU kit): oscillator, analyser FFT, HRTF
panner, decodeAudioData with resampling, and a live context (from a click)
pass. Known: the convolver keeps the echo's total (0.5) but puts 0.375 at
the echo and the rest elsewhere, in both its direct and FFT stages: not yet
explained. Also known: Ctrl-A and triple-click don't select the address
bar's text (riscos-gtk's entry, to look at).

**A status bar.** MiniBrowser shows the address of the link under the
pointer (and what's loading) in a bar under the page, not over the page's
bottom-left corner as upstream does; it keeps its height when empty and
shortens long addresses in the middle (`Tools/MiniBrowser/gtk/BrowserTab.c`).

## The parts

- `patches/webkitgtk-2.44.0-riscos.diff`: WebKit for RISC OS. Every change
  is under `OS(RISCOS)` (or `__riscos__`) and says why. The main ones:
  - processes as Wimp tasks (`ProcessLauncherGLib.cpp`,
    `AuxiliaryProcessMain.cpp`): one program is all three; started with
    Wimp_StartTask through riscos-gtk's `g_spawn`; the socket's handle on
    the command line; each task's main thread gives way to its other
    threads before it waits for the Wimp (`riscosLetThreadsRunWhileWaiting`);
  - IPC (`ConnectionUnix.cpp`): attachments as handles in the message
    (sockets released and adopted, shared memory by name), messages sent
    whole with `send()`; `*Set WEBKIT_IPC_TRACE 1` logs every message;
  - `platform/graphics/riscos/PlatformDisplayRISCOS.h`: a display that
    starts EGL only where RISC3D has a GPU (see "The GPU, through RISC3D");
  - `*Set WEBKIT_LOG_LOADS 1` logs every load as it starts and ends,
    `*Set WEBKIT_LOG_FAILED_LOADS 1` just failed ones and why
    (`NetworkResourceLoader.cpp`);
  - the JIT (Thumb-2): `PlatformEnable.h` turns it on for RISC OS;
    `ARMv7Assembler.h`'s `cacheFlush` calls OS_SynchroniseCodeAreas
    through `_kernel_swi` (ARM code: RISC OS can't take a SWI from Thumb);
    no position-independent code (`WebKitCommon.cmake`: GCCSDK's PIC
    can't be assembled as Thumb), so the interpreter's assembly loads
    addresses with movw/movt (`offlineasm/arm.rb`); `InlineASM.h` treats
    RISC OS as ELF; `Options.cpp` compiles on the thread running the
    JavaScript (`useConcurrentJIT` off: a task's other threads hardly
    ever got a turn, so code never reached the DFG);
  - `ThunkGenerators.cpp`: WebKit's own fix for bug 284305 (after 2.44):
    on 32-bit ARM every call to a function with several possible
    targets took the slow path and made a new stub, until memory ran
    out;
  - `*Set WEBKIT_LOG_JS_STACK 1` logs the JavaScript stack every 10 s
    while a page's JavaScript runs (`WebProcessMainGtk.cpp`), and a
    failed allocation says its size and caller (`FastMalloc.cpp`);
  - one web content task for every site (`WebKitWebContext.cpp`: no
    process swap on navigation, no process cache), since each task is a
    whole copy of the program;
  - letting other tasks run (`Shared/RISCOSWimp.h`): while waiting for
    another task, and every 50 ms while JavaScript runs (a JavaScriptCore
    trap, `WebProcessMainGtk.cpp`); `*Set WEBKIT_LOG_BUSY 1` logs each time
    a task kept the processor for over half a second;
  - MiniBrowser: riscos-gtk's start-up, keeping web addresses given as
    arguments, AcornSSL registered first; the address bar adds https://
    (http:// for localhost and IP addresses) to typed names, and sends
    other words to a search (`BrowserTab.c`, `typedTextToURI`).
- `gio-acornssl/`: GIO's TLS backend (see the top of `gio-acornssl.c`).
  `tls-mbed.c` is Mbed TLS on a UnixLib socket, behind the same four calls
  as `acornssl.h`; `gio-acornssl.c` picks it unless `MiniBrowser$TLS` is
  `acornssl`. Each turn takes a handshake as far as it gets in 40 ms.
  With Mbed TLS a certificate that can't be verified is refused (no
  "accept anyway" yet); AcornSSL checks certificates itself and asks the
  user about ones it can't verify.
- `patches/libepoxy-riscos.diff`, `patches/icu-74.2-riscos.diff`.
- `package/minibrowser/`: the application's !Run etc. and the test page
  (`Test/`).

Tested with ARMEABISupport 1.05 (UnixLib detects 1.05 or 1.08 when it
runs; 1.05 is what Iris 1.0.29 needs too).

Each task's output goes to `<Wimp$ScrapDir>.MiniBrowser.Log`,
`<Wimp$ScrapDir>.WebKitWeb<n>` and `<Wimp$ScrapDir>.WebKitNet<n>`.

## Tests

- `tests/host/gio-acornssl/run.sh`: gio-acornssl on Linux, with a stand-in
  for AcornSSL, blocking and asynchronous, against a local web server.
- `tests/riscos/`: JavaScript tests (JSCTest.zip, `build/build-jsc.sh`,
  `build/package-jsctest.sh`; `JIT=1 build/build-jsc.sh` for the JIT).
- `tests/riscos/octane/`: Octane for jsc (`fetch.sh DIR` gets it from
  npm, checked; `run1` runs one benchmark).
- `tests/rtc/`: WebRTC. `dctest.cpp`, the libraries alone (two peers in
  one RISC OS program); `loopback.html`, two peers on one page;
  `peer.html`, a data channel to another browser through
  `signal-server.py` (`peer.html?role=offer` on RISC OS,
  `?role=answer` in, say, Chromium on the build machine); `call.html`, a
  video call (`?role=offer|answer`, `&screen=1` to share the screen,
  `&codec=vp8`); `camera.html`, `getUserMedia()` into a `<video>` and a
  canvas; `mjpeg-server.py`, an MJPEG stream as IP Webcam serves one.
- `package/minibrowser/Test/index.html`: the browser's own start page
  (layout, text, JavaScript checks, canvas, a form).
