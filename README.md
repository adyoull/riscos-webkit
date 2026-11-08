# riscos-webkit

WebKit for RISC OS: a web browser port. WebKitGTK 2.44.0 on riscos-gtk
(GTK 3), built with riscos-crossdev (GCCSDK GCC 10.2,
`arm-riscos-gnueabihf`, static) and riscos-unixlib-web (an experimental
UnixLib for this port only). The program is GTK's MiniBrowser, packaged as
`!MiniBrowser`.

**Private, work in progress.** AI (Anthropic's Claude) has been used as a
coding assistant on this port.

## What works (RISC OS 5.31 on Linux test bed, November 2026)

- WebKit's three processes run as three Wimp tasks (the browser, web
  content, network), talking over loopback sockets, with shared memory
  passed by name.
- Pages are drawn in software into shared memory and shown by GTK.
- HTML, CSS (flexbox, grid, gradients, shadows), web fonts, JavaScript
  with the JIT (below), Intl, canvas, SVG; PNG, JPEG, GIF and WebP
  pictures; forms and typing; links, Back.
- http and https; https through RISC OS's AcornSSL module (`gio-acornssl/`).

- `<video>` and `<audio>` (a `MEDIA=1` build, below), played by reelcore,
  riscos-ffmpeg's player core.
- Tabs, bookmarks, history, address-bar suggestions, and a page menu with
  Open Link in New Tab and Bookmark Link (below).

Not yet: YouTube and other Media Source Extensions sites (they need a
reelcore that reads from the browser: asked of riscos-ffmpeg), a native
RISC OS front end, the Web Inspector, shared libraries (each task loads
its own copy of the program).

## The JIT

JavaScriptCore's JIT runs: the baseline JIT and the optimising one (DFG),
as on 32-bit ARM Linux. That JIT only makes Thumb-2 code, so all of
WebKit is built as Thumb (`-mthumb`). `build/build-webkit.sh` builds with
it (`JIT=0` builds the interpreter-only version, CLoop, as before; both
need riscos-unixlib-web 5.0.3.7-rc2-web5 or later). Every stack is mapped up front
(`__unixlib_commit_stacks`, `WTF/wtf/Threading.cpp`): on a Pi a Thumb-2
store to a stack page never used before stops the program.

On RISC OS on Linux, running natively (1.0.0018), the program is too big
(about 105 MB) for NativeSupport before 0.21 to patch its privileged
instructions, so UnixLib must not depend on that: riscos-unixlib's O1
(in riscos-unixlib-web from 5.0.3.6-web3) makes its mode changes through
the port's HAL device. Before that (W15, now dropped), the desktop
stopped as the browser started.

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
  `!MiniBrowser.ICUData` is loaded before `main` into one dynamic area,
  "WebKit ICU data", which the other tasks find and use. The last task to
  end removes it (`Tools/MiniBrowser/gtk/main.c`). If the area can't be
  made, a task loads its own copy. `<Wimp$ScrapDir>.MiniBrowser.ICU`
  says what each task did.
- **Unused code is left out** (`-ffunction-sections -fdata-sections`,
  `--gc-sections`): code 64.4 MB to 57.9 MB.
- **The C heap is a dynamic area of its own** ("MiniBrowser Heap",
  `__dynamic_da_name`), so the WimpSlot is just the program and 4 MB.

Each task's slot went from 139,280K to 73,536K; the heaps are 28 MB for all three.
- **Only the web task has a JIT, with a 16 MB pool.** JavaScriptCore
  reserves its JIT's pool (32 MB on 32-bit ARM) in every task that starts
  it, in ARMEABISupport's mmap#N areas. The browser and network tasks run
  no page's JavaScript, so they get the interpreter and a 64 KB pool
  (`JSC_useJIT`, `JSC_jitMemoryReservationSize` in each task's own
  environment, main.c). mmap areas: 105 MB to 25 MB.

In all, about 520 MB to about 300 MB for the three tasks.

## Building

```sh
build/fetch-sources.sh        # WebKitGTK, ICU and the libraries, from Ubuntu's archive (checked)
build/build-icu.sh            # ICU: host tools, then static RISC OS libraries
build/build-deps.sh           # libxml2, sqlite, libwebp, libsoup 3, HarfBuzz... into the sysroot
build/build-gio-acornssl.sh   # GIO's TLS on AcornSSL, into the sysroot
build/build-webkit.sh         # WebKitGTK and MiniBrowser with the JIT (hours; needs a 4 GB swap file)
build/package-minibrowser.sh  # build/out/!MiniBrowser and MiniBrowser-<commit>.zip
```

Settings in `build/env.sh`: `RCD_DIR` (riscos-crossdev with its
toolchain), `UNIXLIB_WEB` (riscos-unixlib-web, `make lib` done),
`GTK_SDK`, `MESA_DEVKIT`. After changing WebKit's sources in
`build/work/webkit`, `build/build-webkit.sh build` rebuilds (in
`build/work/webkit-jit-build`; `webkit-build` with `JIT=0`); regenerate the patch with
`cd build/work/webkit && diff -ruN orig/webkitgtk-2.44.0 webkitgtk-2.44.0`.

**Video and audio.** `MEDIA=1 build/build-webkit.sh` (and
`MEDIA=1 build/package-minibrowser.sh`) builds with `<video>`/`<audio>`
on, in `build/work/webkit-jit-build-media`, against the riscos-ffmpeg
devkit unpacked in `build/work/ffmpeg-devkit` (`REEL_DEVKIT`).
GStreamer is off; `Source/WebCore/platform/graphics/reel/MediaPlayerPrivateReel.cpp`
is the player:
- reelcore opens the address itself (`file:`, `http:`, `https:`), with the
  page's user agent and referrer;
- sound goes through SharedSoundBuffer and is the clock;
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
  - `platform/graphics/riscos/PlatformDisplayRISCOS.h`: a display with
    no EGL (drawing is in software);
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
- `gio-acornssl/`: GIO's TLS backend on AcornSSL (see the top of
  `gio-acornssl.c`); each turn takes a handshake as far as it gets in 40 ms. AcornSSL checks certificates itself and asks the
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
- `package/minibrowser/Test/index.html`: the browser's own start page
  (layout, text, JavaScript checks, canvas, a form).
