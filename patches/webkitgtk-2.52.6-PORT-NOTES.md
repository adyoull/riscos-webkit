# Porting the RISC OS changes from 2.44.0 to 2.52.6

**A record of November 2026's work.** Strada is built from 2.54.3 now
(`webkitgtk-2.54.3-riscos.diff`). "To do", "not compiled" and "open" below
mean at that date.

- ThunkGenerators.cpp: our backport of bug 284305 dropped: 2.52 has it (regT1 under JSVALUE32_64).
- BlockDirectory.cpp: `!OS(RISCOS)` added to 2.52's new mincore guard (now also excludes HAIKU).
- FastMalloc.cpp: riscosMallocFailed re-applied by hand (2.52 uses assertMallocRestrictionForCurrentThreadScope).
- File locks moved from FileSystemPOSIX.cpp (lockFile/unlockFile) to FileHandlePOSIX.cpp (FileHandle::lock); RISC OS returns true. No unlock function in 2.52.
- GPUDevice.cpp/.h: video-off fixes dropped (Strada always builds with ENABLE_VIDEO); stock 2.52 files.
- GStreamerChecks.cmake: 2.52 has a USE_GSTREAMER option (default ON). Our USE_REEL branch now sets USE_GSTREAMER FALSE; build-webkit.sh must also pass -DUSE_GSTREAMER=OFF.
- PlatformDisplaySurfaceless.cpp: EGL_DEFAULT_DISPLAY -> nullptr (riscos-mesa's int define), on 2.52's GLDisplay::create lines.
- GLContext.cpp: the 2.44 "no sharing context" change NOT carried: 2.52's Skia GPU painting shares textures between contexts. For Skia on RISC3D, riscos-mesa must give shared contexts on the GPU (handoff to MESA).
- MockRealtimeAudio/VideoSource.cpp: our stubs dropped: 2.52's port-independent versions are maintained again.
- SharedMemoryUnix.cpp: RISCOS_SHM_STAT/START and the map-failure log re-applied by hand (2.52 map() takes CopyOnWrite).
- Port method from here: git merge-file of 2.52 stock / 2.44 stock / our 2.44 (merged/, report in merged/report); patch fuzz results replaced by the merge. 2.52 has no WTFMove (WTF::move): convert ours.
- InlineASM.h: OS(RISCOS) added to 2.52's ELF list (now has OPENBSD).
- SelectorCheckerTestFunctions.h, InspectorDOMAgent.cpp: our video-off #else dropped (2.52 has its own).
- HTMLCanvasElement.cpp: USE(REEL) kept in the condition; 2.52 uses VideoFrame::createFromPixelBuffer for every port, so our #elif USE(REEL) branch dropped.
- GStreamer.cmake: 2.52's new GioUnix block kept, inside our `NOT USE_REEL` guard.
- MediaPlayer.cpp, CairoOperations.cpp: both sides kept (2.52's new includes/engines + ours).
- **PlatformDisplay.cpp: 2.52 taken whole.** 2.52 needs a real EGL display (GLDisplay) and the processes call setSharedDisplay(); our PlatformDisplayRISCOS (EGL never started) doesn't fit. To be decided with the Skia/RISC3D design: riscos-mesa EGL display (surfaceless/default) for every task, software when there is no RISC3D.
- Accessibility bus: 2.52 has it in WebProcessPoolGLib.cpp under USE(ATSPI): build with -DUSE_ATSPI=OFF instead of our early return.
- GLContext.cpp: 2.52 taken whole (no RISC OS changes): sharing context and the surfaceless->pbuffer fallback are for the Skia/RISC3D design.
- NetworkCacheStorage.cpp: 2.52 reads records with FileSystem::readEntireFile on the I/O queue (no IOChannel); our main-thread read dropped (re-measure on the Pi; may want the read on the main thread again). No-mtime-update on read kept.
- NetworkConnectionToWebProcess.cpp: our MESSAGE_CHECK logging on 2.52's macros (connection() by reference; MESSAGE_CHECK_WITH_RETURN_VALUE stays 2.52's).

## State (2026-11-19, 11:30): every file merged, no conflicts left; NOT compiled (no GCC 12+ yet)
123 files differ from stock 2.52.6 (patches/webkitgtk-2.52.6-riscos.diff, against `orig/webkitgtk-2.52.6`).
Kept from 0.0.0.34: run-time IDIV (CPU.cpp/CPUInlines.h/DFG/MathCommon), maximumOptimizationCandidateBytecodeCost 100000, the 32-bit JIT switches (PlatformEnable.h; DFG by -DENABLE_DFG_JIT=ON as before), Thumb-2 cache flush, MachineContext for UnixLib, mincore/flock/statvfs stand-ins, Reel media + MSE, libdatachannel WebRTC, RISC OS audio, capture sources, MiniBrowser front end, cache and IPC logging.

## Still to do before the first build
1. ~~**IPC on 2.52's GTK design.**~~ **Done 2026-11-19 12:40** (see "IPC" below). 2.52's GTK port builds Platform/IPC/glib/ConnectionGLib.cpp (GSocket, SOCK_SEQPACKET, GUnixFDMessage), not unix/ConnectionUnix.cpp (now for non-GLib ports). Our RISC OS IPC (handles instead of SCM_RIGHTS: shared memory by name with the "Strada acks" table, sockets released/adopted, the wake message, traces and stats; send() not sendmsg()) is merged into ConnectionUnix.cpp, which isn't compiled for GTK. Either move it into ConnectionGLib.cpp, or build ConnectionUnix.cpp on RISC OS with Connection.h's USE(GLIB) member block switched for OS(RISCOS). Also IPCUtilitiesUnix.cpp createPlatformConnection: AF_INET SOCK_STREAM + TCP_NODELAY on RISC OS (ProcessLauncherGLib asks for SOCK_SEQPACKET).
2. **Display and GPU (with Skia):** PlatformDisplay needs a real EGL display in 2.52 (riscos-mesa surfaceless/default, software when no RISC3D); our PlatformDisplayRISCOS.h, AcceleratedBackingStoreDMABuf.cpp and AcceleratedSurfaceDMABuf.cpp changes (2.52: CoordinatedGraphics/AcceleratedSurface.cpp, gtk/AcceleratedBackingStore.cpp) to be redone; Skia's GL contexts need sharing (riscos-mesa handoff).
3. **Our 43 new files** compile against 2.52's interfaces (MediaPlayerPrivate*, RealtimeMediaSource, PeerConnectionBackend, AudioDestination, VideoFrame...): fix as the compiler reports.
4. **build-webkit.sh for 2.52:** -DUSE_GSTREAMER=OFF, USE_SKIA (default ON), USE_LIBDATACHANNEL, -DUSE_ATSPI handled in OptionsGTK.cmake, new toolchain path; JPEG XL/AVIF/libbacktrace etc. off.
5. NetworkCacheStorage: re-measure reads on the Pi (our main-thread read is gone).
6. Dropped (video-off only): FullscreenManager, InjectedBundlePageFullScreenClient, GPUDevice, WebCoreArgumentCoders guards.

## Replies (2026-11-19, 11:44-11:50)
- **riscos-mesa** (`MESA/handoffs/2026-11-19-mesa-browser-skia-gpu-reply.md`, `...-shared-contexts-done-23test1.md`): test build **20.3.5-23test1** in `MESA/devkit/` (main a8f241a; RISC3D module 0.05+). Natively (V3DRender, GPU library): shared GPU contexts (Mesa's own sharing), a current context per thread (Mesa 26 glapi goes per-thread once a 2nd thread makes a context current), EGL_KHR_fence_sync/wait_sync (glFinish at creation), `eglGetPlatformDisplayEXT(EGL_PLATFORM_SURFACELESS_MESA, NULL, NULL)` (use the EXT entry: EGL is 1.4, no eglGetPlatformDisplay). Sharing is all-or-nothing (GPU sharer -> GPU context or EGL_BAD_MATCH). No MSAA configs (EGL_SAMPLES 0): set Skia not to use MSAA. GLES up to 3.1 natively (an ES 2 request gets the highest). Under ROL (Linux3D): sharing still EGL_BAD_MATCH and one GL thread until RISC3D changes its protocol (asked: `MESA/handoffs/2026-11-19-mesa-risc3d-shared-contexts-threads.md`); RISC3D trims GL_EXTENSIONS there. Untested on a real GPU: `mx-gpu-share` in `riscos-mesa-tests-mixed-20.3.5-23test1.zip`. Link mixed: `-lEGL -lOSMesa -lMesaGPU`.
  - So: **native** = Skia GPU painting with shared contexts; **ROL** = `WEBKIT_SKIA_ENABLE_CPU_RENDERING=1` (CPU Skia, compositor on the GPU, one GL thread) until RISC3D catches up. Choose at start from whether a shared context can be made.
  - In PlatformDisplaySurfaceless.cpp the eglGetPlatformDisplay (non-EXT) branch never applies; EXT path is the one.
- **riscos-crossdev** (`Crossdev-public/handoffs/2026-11-19-crossdev-browser-gcc16-reply.md`): GCC 16.2.0 + binutils 2.45.1 as a **second, optional toolchain** (`riscos-crossdev-toolchain-gcc16-<v>`; RISCOS_TOOLCHAIN/TC points at it; same triplet and env/ layout). Rob Heaton's compiler/binutils patches (credited), none of his UnixLib. Test tarball for us in days. It links 1.12's GCC 10-built libunixlib.a 5.0.3.9 (C ABI same). **Build riscos-unixlib-web with GCC 10** until UnixLib is GCC 16-safe (inline SWI register variables miscompiled by GCC 16; implicit declarations are errors). Rebuild every C++ library with GCC 16 (Skia is in-tree; ICU, HarfBuzz, libdatachannel, libsoup? (C), GTK (C)); C devkits link as they are; GCC 16's C default is gnu23: add -std=gnu17 / -Wno-error=implicit-function-declaration -Wno-error=int-conversion where old C needs it.

## IPC (2026-11-19, 12:40): RISC OS messaging moved into glib/ConnectionGLib.cpp
- unix/ConnectionUnix.cpp is stock again (GTK doesn't compile it in 2.52).
- ConnectionGLib.cpp, under OS(RISCOS): AttachmentInfo carries kind/handle/address/size; the 2.44 helper block (trace, "Strada acks" table, riscosCopyForPassingOn, riscosExportAttachments, riscosSendMessage, riscosImportAttachment, Message_StradaWake) moved in whole; reading = `riscosReadMessage` (stream into `m_riscosStream`, a whole message by MessageInfo's length into m_readBuffer; WOULD_BLOCK/closed as GLib's) + `riscosTakeAttachments` (sender task noted, handles imported into m_fileDescriptors in createMessageDecoder's order); sending = export once in sendOutgoingMessage, whole message by `riscosSendMessage` (send(), no sendmsg), EAGAIN -> 2.52's write monitor, then note activity + wake peer; invalidate forgets the peer task.
- Connection.h: `Vector<uint8_t> m_riscosStream` (OS(RISCOS)).
- unix/IPCUtilitiesUnix.cpp createPlatformConnection: AF_INET SOCK_STREAM + TCP_NODELAY on RISC OS whatever type is asked (SOCK_SEQPACKET in 2.52).
- ProcessLauncherGLib.cpp: RISC OS spawn uses webkitSocketPair (UnixFileDescriptor) and RunLoop::mainSingleton().
- Credentials (sendCredentials/remoteProcessID) are only for Linux flatpak/bubblewrap: not reached on RISC OS.
- 2.52 API in our files: RunLoop::main()/current() -> mainSingleton()/currentSingleton(); RunLoop::Timer takes a name (added in Reel, MSE, screen capture, test pattern).

## First build: jsc with the JIT, GCC 16 (2026-11-19, 14:35-16:00)
Built with riscos-crossdev's optional toolchain gcc16-1.13-test1 (GCC 16.2.0, binutils 2.45.1) and riscos-unixlib-web (built with GCC 10; linked, `__unixlib_commit_range` present):
`GCC16=1 WEBKIT=2.52 JIT=1 WORK=build/work16 build/build-jsc.sh` (ICU 74.2 rebuilt with GCC 16 into `build/sysroot16`). `ninja -j1` for DFGSpeculativeJIT.cpp: GCC 16's cc1plus needs more than the container's 7 GB with two jobs.
- **libatomic:** the test toolchain has none; `build/atomic/atomic.c` (one spin lock, sched_yield) built into `build/sysroot16/riscos-gtk/lib/libatomic.a` for GCC's generic `__atomic_*` calls (std::atomic of 12/16-byte types). Told crossdev.
- **Compile fixes** (all `riscos:` in the patch):
  - FastMalloc.cpp: `aligned_alloc` -> `memalign` (UnixLib has no C11 aligned_alloc).
  - FileSystemPOSIX.cpp: `mkstemp` instead of `mkostemp(O_CLOEXEC)` (not in UnixLib).
  - PCToCodeOriginMap.h: `Wasm::WasmOrigin` inside `#if ENABLE(WEBASSEMBLY)` (upstream slip: OpcodeOrigin only exists with WebAssembly).
  - MachineContext.h: `wasmInstancePointer` for RISC OS (gregs[10]).
  - MathCommon.cpp: RISC OS uses JSC's own roundeven/roundevenf (UnixLib lacks them).
  - JSCBytecodeCacheVersion.cpp: no link.h/dl_iterate_phdr on RISC OS: the timestamp hash fallback.
- **GC rate limiting off (Options.cpp, RISC OS defaults).** New since 2.46: after a few collections a second, the young generation may grow to 8 x 32 MB before the next. Blocks freed by eden collections stay with the task, so jsc grew to ~520 MB, the end of its application space on ROL; then UnixLib's malloc fell back to mmap, whose bookkeeping (pmp_add -> calloc) recursed into malloc -> mmap until the stack overflowed (Octane EarleyBoyer). JSC_logGC showed GCs requested at 32, 32, 120, 197, 236, 252 MB (2.44: every ~33 MB, 147 of them). `maxEdenSizeForRateLimitingMultiplier = 0`: EarleyBoyer 5181, task under 200 MB. (UnixLib-web's mmap-from-malloc recursion when the heap is full is a separate bug to fix there.)

### Octane on the Pi 4 (jsc shell, one benchmark per run, `tests/riscos/octane/run1`, in a TaskWindow)
| | 2.44 + GCC 10 (0.0.0.34 tree) | 2.52 + GCC 16 |
|---|---|---|
| Richards | 4245 | 4460, 4481 |
| DeltaBlue | 3419 | 3407, 3310 |
| Crypto | 4191 | 5096, 3826 |
| RayTrace | 5369 | 5092, 4282 |
| EarleyBoyer | 5728, 5712, 5929 | 4917, 5181, 4892 (rate limiting off; crashed with it on) |
| RegExp | **655** | **141**, 142, 144 |
| Splay (+Latency) | hung (jsc shell) | 2009 + 787 |
| NavierStokes | - | 3474, 3515 |
| Mandreel (+Latency) | - | 4079 + 3957 |
| Gameboy | - | 6597, 6775 |
| CodeLoad | - | 4170, 4190 |
| Box2D | - | 5948, 6104 |
| zlib | - | 9678, 9709 |
| TypeScript | - | 3379 once; printed nothing in the second suite run |
| PdfJS | hung (jsc shell) | crash (below) |

(2.44's run stopped in Splay; the 2.44 jsc shell also hangs in PdfJS. Strada 0.0.0.34 itself scores 3334 in the browser, every benchmark included.)

### Open (jsc 2.52)
1. **RegExp 4.6x slower than 2.44:** YARR_JIT is enabled; find out whether the patterns fall back to the interpreter on 32-bit ARM in 2.52 (JSC_dumpCompiledRegExpPatterns / useRegExpJIT).
2. **PdfJS:** data abort reported at a `tbh` in `DFG::SpeculativeJIT::compileArrayIndexOfOrArrayIncludes` (0x3ab56a), then "UnixLib detected stack overflow"; registers fit the code, the table read itself should be fine. 2.44's jsc shell hangs in PdfJS instead, so it may be the jsc shell on RISC OS rather than 2.52.
3. TypeScript once silent in a long run (check stderr next time).

## Fixes and findings (2026-11-19, 17:30-19:00)
- **The jsc shell's scattered crashes were NativeSupport 0.49 patching the program** (ROL): started by FileSwitch, the 51 MB Thumb-2 AIF was scanned as ARM code and 4,672 "privileged instructions" (pairs of Thumb halfwords, jump tables) overwritten with trap words (&E7F1xxxx): aborts at tbb/tbh, in stack probes, Illegal Instruction, values &E7F1.... in registers. Earlier Octane failures (PdfJS, TypeScript once, 2.44's hangs in Splay and PdfJS) were very likely this. Strada never had it (its loader). **`jscload`** (`tests/riscos/octane/loader/jscload.s`, built by build-jsc.sh): Strada's loader reading `<JSC$Image>`; NativeSupport then records only the loader and the 64-byte header. Handoff: `handoffs/2026-11-19-rol-nativesupport-0.49-patches-thumb2-programs.md`.
- jsc.cpp: `__wrap__kernel_swi` as MiniBrowser's (JIT cache flushes to Linux's cacheflush on RISC OS on Linux); shell/CMakeLists.txt links `-Wl,--wrap=_kernel_swi`.
- **YarrJIT.cpp (32-bit ARM): generateEnter worked the new sp out in regT0 = r4 before saving the callee saves (r4 first)**: every regexp run by the JIT returned with the caller's r4 changed. Now `sub sp, sp, #size` (sp == fp after the prologue). Probably why upstream turned the regexp JIT off on 32-bit (OptionsList.h: `useRegExpJIT = jitEnabledByDefault() && is64Bit()`, 2.44 had it on).
- **Options.cpp: `useRegExpJIT = true` on RISC OS.** Differential test (`tests/riscos/regexp/rxfuzz.js`, seeds 777 and 4242, 10,000 patterns each): identical on and off. Octane RegExp 141 -> 558 (2.44: 655).
- CPUTimePOSIX.cpp: UnixLib has no CLOCK_THREAD_CPUTIME_ID: falls back to CLOCK_MONOTONIC (JSC's watchdog and the shell's JSCTEST_timeout aborted).
- Through jscload, with the regexp JIT: PdfJS 3851 (crashed before), TypeScript 4418, EarleyBoyer 5119, Splay 1957 + 770.
- Seen: jsc runs ended from the Task Manager left their image file open (two handles on Oct.jsc252 after three ended runs; closed with BASIC CLOSE#); not found who opens it (not the loader, not jsc's code read here).

### Full Octane, both through jscload, back to back (Pi 4, 2026-11-19 19:13-19:20, owner's apps closed except Edit and small tools)
| | 2.52 + GCC 16 (build f: regexp JIT on) | 2.44 + GCC 10 (0.0.0.34 tree) |
|---|---|---|
| Richards | 4321 | 4083 |
| DeltaBlue | 3321 | 3247 |
| Crypto | 4152 | 3874 |
| RayTrace | 4625 | 4895 |
| EarleyBoyer | 4515 | 4972 |
| RegExp | 513 | 600 |
| Splay / Latency | 1744 / 652 | 1482 / 838 |
| NavierStokes | 3327 | 3710 |
| PdfJS | 3553 | 2845 |
| Mandreel / Latency | 4243 / 4807 | 3546 / 3823 |
| Gameboy | 7302 | 6647 |
| CodeLoad | 3925 | 3698 |
| Box2D | 7260 | 6417 |
| zlib | 9410 | 9151 |
| TypeScript | 4013 | 3336 |
| **Octane (geometric mean of 17)** | **3448** | **3297** |

2.52 is 4.6% ahead overall; behind on RayTrace, EarleyBoyer, RegExp, SplayLatency, NavierStokes (next places to look). Every benchmark finished on both (2.44's earlier hangs were NativeSupport's patching).

## The benchmarks 2.52 is behind on (2026-11-19, 20:00-22:30)
- **SplayLatency: 32-bit overflow in Heap.cpp's growthMode() (fixed).** `aggressiveHeapThresholdInMB (16384) * MB` in a 32-bit size_t is 2^34, which wraps to 0, so every 32-bit machine took the "16 GB or more" Aggressive growth: about four times the live heap between collections. JSC_logGC on Splay: 2.52 ran 85 MB edens with pauses of 860-970 ms (6 GCs); 2.44 about 57 MB and 270-360 ms (16 GCs). Worked out in 64 bits: Splay 2012 -> ~1750, SplayLatency 795 -> ~1010 (2.44: ~1740 / ~1010), a quarter of the heap. Checked first with `JSC_aggressiveHeapThresholdInMB=4095`. With Default growth the rate-limiting multiplier set to 0 above no longer applies (Aggressive only), but is kept.
- **JIT cache flushes are not it:** `JSC$Flush=count` (jsc.cpp) gives 326 (NavierStokes) to 4,741 (RegExp) per run; `JSC$Flush=swi` (OS_SynchroniseCodeAreas, scanned by NativeSupport) is slower than Linux's cacheflush (RegExp 519 against 546-559).
- **NavierStokes: same tiering on both.** JSC_reportDFGCompileTimes + JSC_printEachOSRExit: the same functions reach DFG on both, with the same exits (addFields BadCache once, lin_solve Overflow five times then recompiled).
- **Compiler flags are not it:** 2.44's jsc came from build-webkit.sh NEON=1 (`-mfpu=neon -mtune=cortex-a72 -ffunction-sections -fdata-sections`, --gc-sections, no stack-clash protection); build-jsc.sh gave 2.52 crossdev's `-mfpu=vfpv3 -fstack-clash-protection` and generic tuning. Rebuilt 2.52 with 2.44's flags (work16/jsc-jit-build-neon): no measurable change.
- By tier (one run each; JSC_useJIT=false / JSC_useDFGJIT=false), 2.52 against 2.44: interpreter only, EarleyBoyer -8%, NavierStokes -4%, RegExp +37% (others level); baseline only, RayTrace -17%, SplayLatency -20% (the heap growth), EarleyBoyer +16%, Splay +14%.

| two alternating runs each, Pi 4 | 2.52 + heap fix, 2.44's flags | 2.44 + GCC 10 |
|---|---|---|
| RayTrace | 5395 / 5133 | 5502 / 5139 |
| EarleyBoyer | 5050 / 5120 | 5736 / 5816 |
| RegExp | 588 / 582 | 668 / 663 |
| Splay / Latency | 1750 / 1001, 1769 / 1020 | 1750 / 1012, 1736 / 1013 |
| NavierStokes | 3364 / 3360 | 3894 / 3911 |

Still behind: EarleyBoyer -12%, RegExp -12%, NavierStokes -14%. Next: 2.44 built with GCC 16 (work16/jsc244-gcc16) to separate the compiler from WebKit's changes.

### Compiler, not WebKit (2026-11-19, 22:30-00:50)
2.44 built with GCC 16 (work16/jsc244-gcc16, same flags as 2.52's matched build) against the same 2.44 with GCC 10, two alternating runs each:

| | 2.44 + GCC 16 | 2.44 + GCC 10 | 2.52 + GCC 16 |
|---|---|---|---|
| RayTrace | 4615 / 4587 | 5685 / 5157 | 5395 / 5133 |
| EarleyBoyer | 5068 / 5243 | 5643 / 5774 | 5050 / 5120 |
| RegExp | 617 / 614 | 677 / 674 | 588 / 582 |
| Splay / Latency | 1731 / 1011, 1747 / 1014 | 1825 / 1056, 1843 / 1101 | 1750 / 1001, 1769 / 1020 |
| NavierStokes | 3900 / 3922 | 3963 / 3940 | 3364 / 3360 |

- **GCC 16 makes JSC's C++ 5-15% slower than GCC 10** (RayTrace -15%, EarleyBoyer -10%, RegExp -9%, Splay -5%). With the compiler the same, 2.52 is level with 2.44 on EarleyBoyer and Splay and ahead on RayTrace; RegExp -5%.
- **NavierStokes -14% is 2.52's own** (GCC 16 doesn't change it on 2.44).
- GCC 16's defaults against GCCSDK GCC 10 at -O3 (`-Q --help=optimizers,params,target`): `-fira-region` and `-ftree-cselim` give byte-identical code on a JSC unified source; `-frename-registers -fweb` (on in GCC 10, off in 16) change it.
- **`USE_CXX_STDLIB_ASSERTIONS=OFF` (no `_GLIBCXX_ASSERTIONS`, which 2.52's OptionsCommon.cmake turns on and 2.44 never had) makes jsc abort at start** in BuiltinExecutables::createExecutable (UnixLib reports "stack overflow"), with and without `-frename-registers -fweb` (work16/jsc-jit-build-na, -nx). WebKit's sources don't test the macro, so something behaves differently with the checks gone (undefined behaviour or a GCC 16 code generation problem); not followed up. Keep the assertions on.

## The JIT (2026-11-20): NavierStokes doubled, regexps, tools
All measured on the Pi 4 through jscload, jsc 2.52 JSCOnly built with crossdev GCC 16 test 3 (`-mfpu=neon -mcpu=generic-armv7-a -mtune=cortex-a72`, no stack-clash protection), alternating runs.

- **DFGArrayMode.cpp (refine): never-run accesses exit instead of going Generic.** NavierStokes' `project()` is compiled by OSR entry in its first loop on its first call, before its second loop has run. That loop's accesses are Unprofiled after parsing (JSC_dumpGraphAfterParsing), but their indexes have no int32 prediction either, so refine() returned Generic before reaching its "Unprofiled -> ForceExit" line. Generic never exits, so project was never recompiled: 6 GetByVal and 2 PutByVal per element through the by-val inline caches for the whole run (2.44 too). Now Unprofiled -> ForceExit there as well. project() 19.6 -> 8.6 ms per call (without its lin_solve call 10.8 -> 1.2-1.6 ms); **NavierStokes 3258 / 3203 -> 6345 / 6515** (2.44: ~3900; Iris 7272). Others level. Found by timing NavierStokes function by function (`tests/riscos/octane/nsparts.js`, `nsparts3.js`) and JSC_useOSREntryToDFG=false.
- **Regexp JIT: nested parentheses and back references on 32-bit ARM** (PlatformEnable.h `ENABLE_YARR_JIT_ALL_PARENS_EXPRESSIONS` / `ENABLE_YARR_JIT_BACKREFERENCES` for ARM_THUMB2 on RISC OS; not REGEXP_TEST_INLINE, which is 64-bit only). YarrJITRegisters.h: matching context in r9, match limit in r11 (callee saves, added to calleeSaveRegisters() when the pattern has nested subpatterns; the context is loaded from the 5th argument on the stack into r9), free list in the MatchingContextHolder as on x86-64. YarrJIT.cpp: subpattern start/end copied with two 32-bit moves; duplicate named groups in back references left to the interpreter (no register for the subpattern id). MacroAssemblerARMv7.h: `load16(ExtendedAddress)` (the Latin-1 case table). Octane RegExp's interpreted patterns 9 -> 1 (JSC_dumpCompiledRegExpPatterns; the one left can't be JIT'd on 64-bit either); RegExp 528 / 530 -> 550 / 547. `tests/riscos/regexp/rxfuzz.js` seeds 777, 4242, 31337 (26,346 valid patterns): output identical with the regexp JIT on and off.
- **YarrJIT.cpp's r4 fix (2026-11-19) was missing from the patch file**: it was only in the build trees (5ba67e9's message lists it, the diff didn't have YarrJIT.cpp). Now in, with the four files above: the patch was checked by applying it to the 2.52.6 tarball's files (all 135 identical to the tree).
- MacroAssemblerARMv7.h: double/float `BaseIndex` loads and stores work the address out in one `add rd, base, index, lsl #s` (was mov, lsl, add). No measurable change on its own (lin_solve 7.2 ms either way); kept (shorter, and right when the base is addressTempRegister).
- **Disassembler.cpp: "raw ADDRESS: hhhh ..." lines** after "disassembly not available" (no disassembler in our builds), and `tests/riscos/jit/annotate-dfg-dump.py`, which turns a JSC_dumpDFGDisassembly=true dump into per-node Thumb-2 disassembly with objdump. 2.44 and 2.52's lin_solve inner loop: instruction for instruction the same.
- Looked at: the DFG allocates only d0-d7 on ARMv7 (d16-d31 unused with NEON): the hot loops seen don't spill doubles, so left. DFG compile on 2.52 vs 2.44: same functions, same exits. NavierStokes before the fix was 2.52's slower generic by-val path (bigger IC code), not its JIT'd loops.
- **JSCOnly vs GTK:** the "2.44 + GCC 10" jsc compared so far came from build-webkit.sh (PORT=GTK, inspector on); all the GCC 16 builds are JSCOnly. MonotonicTime is 10 ms steps in JSCOnly builds (clock_gettime), microseconds in GTK ones (GLib). A JSCOnly 2.44 with GCC 10 (work16/g10-244) is being built for a like-for-like compiler comparison.

## Hardware divide on ROL, and an exit storm (2026-11-20, afternoon)
- **CPU.cpp: ROL's OS_PlatformFeatures 34 answers 0 for every feature** (0-64; -1 from 65), even 24 (MOVW, MOVT) and 18 (LDREX, STREX), so isARMv7IDIVSupportedAtRunTime() said no on the Pi 4's Cortex-A72 and every integer division and modulo in DFG code was a double one (`%` a C fmod call after flushRegisters): no Int32 ArithDiv/ArithMod anywhere in a full Octane dump. Now: if the OS denies feature 24 as well, it isn't really answering, and one `sdiv r0, r1, r2` (as `.inst.w 0xfb91f0f2`; the build's -march has no IDIV) runs under a SIGILL handler. Native RISC OS answers properly, so the probe only runs where the OS doesn't. Gameboy 7095 / 7192 -> 8605 / 8719 (+21%), zlib +6%, Crypto +2%, Mandreel level. Handoff: `handoffs/2026-11-20-rol-os-platformfeatures-34-answers-0.md`.
- **Finding, not fixed: Crypto's bnpFromString exits 26,000 times at one place** (bc#222, `this.t++`, kind Uncountable): its to_number became DoubleRep (it once produced a double, and 32-bit has no Int52 for AnyIntAsDouble), the ArithAdd after it speculates Int32 on that double (ValueRep), and fillSpeculateInt32Internal emits an unconditional uncountable exit; the same code comes back after each of 9 recompiles. A change in fixupToNumber (DoubleAsInt32 when the node's prediction is Int32) didn't apply: the node's prediction is AnyIntAsDouble. Costs a few percent of Crypto (the run is 11.5 s; the exits ~0.2-0.3 s).
- **Full Octane scan** (`JSC_dumpDFGDisassembly` + `JSC_printEachOSRExit`, every benchmark): generic by-val accesses are now rare (PdfJS's Type1 font parsing, a few in EarleyBoyer and RayTrace's initialisers). Exit counts per run: TypeScript 31,414, Crypto 27,430, Gameboy 22,588, PdfJS 9,512, Box2D 3,647; most are BadCache/BadType spread over many sites. Rounding (Math.floor etc.: no VRINT in ARMv7, so a C call after flushRegisters) is rare in Octane's hot code.
- **JSCOnly vs GTK, with the same compiler**: 2.44 JSCOnly with GCC 10 against 2.44 JSCOnly with GCC 16 test 3 is level (RegExp +4.6% for test 3); the GTK-port jsc (build-webkit.sh) is 10-15% faster than JSCOnly on RayTrace and EarleyBoyer with the same compiler. The earlier "GCC 16 is slower" was mostly that. Reply: `handoffs/2026-11-20-crossdev-gcc16-test3-results.md`.

### Full Octane, 2026-11-20 afternoon (Pi 4, back to back, one run each)
2.52 JSCOnly, crossdev GCC 16 test 3, d6682f6 (`work16/syms/jsc252-w.elf`) against 2.44 GTK GCC 10 (0.0.0.34 tree): **Octane 3659 against 3280 (+11.6%)**. NavierStokes 6437 / 3752, Gameboy 8719 / 6597, PdfJS 3542 / 2806, TypeScript 4185 / 3321, Mandreel 4250 / 3507 (latency 4793 / 3856), Box2D 7056 / 6293, zlib 9758 / 9037, CodeLoad 3947 / 3671, Crypto 4262 / 3991, Richards 4373 / 4147, DeltaBlue 3306 / 3193; behind: RayTrace 4630 / 4759, Splay 1448 / 1468 (latency 805 / 835), RegExp 553 / 595, EarleyBoyer 4468 / 4927 (the GTK jsc is 10-15% faster than JSCOnly on RayTrace and EarleyBoyer with the same compiler, and the browser is GTK).

## The JSCOnly "port gap" was the clock (2026-11-20, 14:00)
- **Found by profiling** EarleyBoyer and RayTrace on the Pi (UnixLib$Profile, `Oct.ProfL3`/`GoPr3`) under 2.44 GTK, 2.44 JSCOnly and 2.52 JSCOnly: `_kernel_osword` (OS_Word 14) was 11% of EarleyBoyer and 17-21% of RayTrace in both JSCOnly jscs, 1% in the GTK one, plus `__divdi3`/`__moddi3`. `WTF::MonotonicTime::now()` on RISC OS fell through to `currentTime()` (CLOCK_REALTIME: OS_Word 14 and 64-bit divisions in UnixLib); GLib builds use `g_get_monotonic_time`. Its busiest caller is `ApproximateTime::now()` (CodeBlock age checks at every collection; ApproximateTime falls back to MonotonicTime off Linux/Darwin).
- **Fix (`WTF/wtf/CurrentTime.cpp`):** OS(RISCOS) takes the CLOCK_MONOTONIC branch (UnixLib W32: one Linux call under ROL, HAL counter natively). Browser builds (GLib) weren't affected; jsc measurements were.
- **UnixLib-web W39** (same session): CLOCK_REALTIME/gettimeofday without OS_Word 14 each time (Linux's clock under ROL; monotonic + offset natively). `Date.now()` costs about the same under ROL (OS_Word 14 alone is 1.5 us there) but has nanosecond resolution; natively it saves a SWI and two divisions per read.
- **Pi 4, two runs each, interleaved (best shown):** 2.44 GTK / 2.52 before (jsc252w) / 2.52 with the fix (jsc252c, `work16/syms/jsc252-c.elf`): EarleyBoyer 4995 / 4479 / **4963**; RayTrace 4759 / 4723 / **5342**; Splay 1472 / 1482 / 1487 (latency 835 / 833 / 841); RegExp 603 / 567 / **591**. So 2.52 is level with or ahead of 2.44 GTK everywhere except RegExp (-2%).
- **Lesson:** compare jsc against jsc of the same port, or check that time functions don't show in the profile.

## Two 32-bit JIT bugs behind RegExp (2026-11-20, 15:00)
- **DFG `speculateNumber` on 32-bit exited on every Int32** (`dfg/DFGSpeculativeJIT.cpp`). Its JSVALUE32_64 branch made the Int32 tag test a failed type check instead of a jump past the "tag >= LowestTag" check (compileDoubleRep's NumberUse path has it right). Every Number check on a value carried as Int32 took a BadType OSR exit. `tests` (Pi, `Oct.numuse`): `Math.max(x)` (Phantom NumberUse) with alternating int/double x exited 102,310 times in 300,000 calls, with int x 1,504; after the fix 0. In Octane RegExp it was 2.52's new `Check(NumberUse)` on `lastIndex` before String.prototype.replace: lastIndex is the Int32 0, so each runBlockN exited once per call (1,598 exits a run against 2.44's 403) and the BadType exit site then stopped the DFG using the replace intrinsic (the profile showed the host `stringProtoFuncReplace` called from JIT code). The same code is in 2.44: today's Strada has it.
- **Yarr JIT on ARMv7 read its 5th argument (the MatchingContextHolder) from the wrong stack slot** (`yarr/YarrJIT.cpp`). 2.52 moved the load from sp (+ pushed registers, as 2.44) to the frame pointer + POKE_ARGUMENT_OFFSET (0), which after the prologue is the saved fp; the argument is sizeof(CallerFrameAndPC) higher. So the regexp JIT's stack limit came from a word in the caller's frame, and with nested parentheses (our ARMv7 change, r9) the free list was read from and written into it. Upstream 2.52 doesn't run the regexp JIT on 32-bit, so nobody saw it. Found once the first fix let the DFG fold `'const'.replace(/\s+/g, '')` at compile time (`RegExp::matchConcurrently`, MatchFrom::CompilerThread): the folding stopped after a few matches (Octane RegExp "Wrong checksum"; blocks 3, 5, 7 one or three characters long per iteration; `Oct.rep3`; correct with JSC_useRegExpJIT=false). Fixed: `fp + sizeof(CallerFrameAndPC)`.
- **Checks (Pi, jsc252n3, `work16/syms/jsc252-n3.elf`):** rxfuzz seeds 777, 4242, 31337 identical with the regexp JIT on and off; RegExp's per-block sums (`Oct.regexpd`) all as interpreted; `rep3` and `numuse` right with no exits.
- **Full Octane (one run, 14:50): 3829** (this morning 3659; 2.44 GTK 3280, +17%). RegExp 755 (553; 2.44 595; Iris 773), RayTrace 5313, EarleyBoyer 4960, Gameboy 8928, Box2D 7213, Typescript 4339, PdfJS 3646, zlib 9829, NavierStokes 6512, Crypto 4281, Richards 4362, DeltaBlue 3442, Splay 1476 / 837, Mandreel 4269 / 4780, CodeLoad 3886.
- Also in this commit: Skia treats RISC OS as Unix (`ThirdParty/skia/include/private/base/SkFeatures.h`: `__riscos__`; it chose SK_BUILD_FOR_MAC and wanted dispatch/dispatch.h).

## Our files on 2.52's interfaces (2026-11-20, 15:45)
140 files differ from stock (patch regenerated per notes/files.txt and checked: applies to stock 2.52.6 and gives the master tree byte for byte). Every RISC OS file the WebKitGTK build reached in stage 2 now compiles with GCC 16 test3; nothing dropped.
- Skia: SkMemory_malloc.cpp (no malloc_usable_size on RISC OS), SkOSFile_posix.cpp (no pread in UnixLib: lseek/read/lseek, not atomic; a real pread in UnixLib-web is a follow-up).
- RTCStatsReport.h: the 19 `!is_default_constructible` static_asserts off with USE(LIBDATACHANNEL) (GCC 16 rejects them inside the class).
- Reel players (plain and MSE): AbstractRefCounted ref/deref, mediaPlayerType, load(URL, LoadOptions, MediaSourcePrivateClient&), MediaTime getters, Skia frames (SkBitmap filled by reelcore_draw_pixels, BGRA opaque, NativeImage from sk_sp<SkImage>); MSE setPlayer/player, synchronous seekToTime.
- Audio: AudioDestination::create(CreationOptions), FFTFrame on spans.
- VideoFrameRISCOS: copyNativeImage (SkData over the frame, ref held), no paintInContext.
- Capture sources and centre: WTF_ABSTRACT_THREAD_SAFE_REF_COUNTED..., RunLoop::Timer(Ref<RunLoop>), Long/DoubleCapabilityRange, std::optional<PageIdentifier>; MediaStream player on MediaStreamPrivateObserver/MediaStreamTrackPrivateObserver.
- libdatachannel: factory takes MediaEndpointConfiguration (applied at creation, as GStreamer's); set*DescriptionSucceeded pass maxMessageSize (262144, as our SCTP transport reports, when there is an SCTP section); WeakRef peer connection; LDCRtpSenderBackend ref-counted (RTCRtpSenderBackend is AbstractRefCounted); addTransceiver(kind) honours IgnoreNegotiationNeededFlag; emulatePlatformEvent gone; transport client renames; requestKeyFrame.
- (16:45) AXCoreObject.h: GTK without AT-SPI (we build no D-Bus/AT-SPI) had no m_wrapper; RISC OS gets PlayStation's empty RefCounted wrapper. SelectorCheckerTestFunctions.h back to stock (a stray ENABLE(VIDEO) #if from the 2.44 video-off fix). 140 files.
- (17:50) InspectorDOMAgent.cpp stock again (same stray ENABLE(VIDEO) #if); DocumentLoader.cpp includes EventLoop.h (EventLoopTaskGroup incomplete in our unified grouping).

## Memory and GC (2026-11-20, 19:00)
Profiles (Pi 4, jsc252n3, UnixLib$Profile): Splay ~90% of its time in GC (15 collections of 340-400 ms marking ~28 MB: ~75 MB/s), EarleyBoyer ~75% (sweeping, 147 eden collections).
- **JSValue reads and writes plain on RISC OS** (JSCJSValue.h decodeConcurrent/updateEncodedJSValueConcurrent, WriteBarrier.h): the 32-bit "concurrent" forms (dmb; ldrexd; dmb per read, two dmb per write) only protect against a JIT compiler thread or concurrent GC, both always off here; Options.cpp now forces useConcurrentJIT/useConcurrentGC off after the JSC_ options are read. Splay 1465 -> 1613, SplayLatency 822 -> 943, EarleyBoyer 4950 -> 5048 (jsc252g1, two runs each, alternating).
- Heap.cpp resumeThePeriphery: no 40 x Thread::yield on RISC OS (the visitor left locked is the collector's own; upstream's fallback after the countdown).
- **jsc's C heap in a dynamic area** (`__dynamic_da_name` "JSC Heap" in jsc.cpp, as MiniBrowser has had since 0.0.0.14): on RISC OS on Linux the slot is mapped afresh at each task switch and every slot page refaults; the GC's blocks lived in the slot. Splay 1625 -> 2387, SplayLatency 959 -> 1529, EarleyBoyer 5092 -> 6765 (jsc252g2 vs g1). The browser already kept its heap in a dynamic area, so jsc-shell GC scores had understated it.
- (19:40) DFGFixupPhase ToNumber/ToNumeric on 32-bit: an Int32-predicted child with a double-result profile becomes DoubleAsInt32 (as the jpeg2000 case) instead of a DoubleRep that ValueRep re-boxed for an Int32 add which then failed every time (Crypto bnpFromString bc#222, 27,600 Uncountable exits). Crypto 4589 -> 4669 (two runs each, jsc252g3), results right.
- Full Octane, jsc252g3 (one run): 4558 (g2 4609; Crypto alone varies 4300-5100 between runs).
- Tried, not kept: DFG inlining limits 120/100 (Linux 32-bit tuning has 77/68): Richards +8%, Crypto +14%, Typescript -12%, RegExp -7%, total 4535 vs 4558.
- (19:40) SkOSFile_posix.cpp stock again: riscos-unixlib-web W41 has pread (atomic between threads; the lseek/read/lseek stand-in wasn't).
- (20:00) Measured (jsc252g4 = 555e39d + UnixLib W40/W41; Pi 4): a Math.floor/ceil loop 217 -> 80 ms with VRINT (identical results; 221 ms with JSC_noVRINT, so the check works); a register-hungry double loop 81 -> 66 ms from d0-d13 (66 with or without VRINT). Full Octane about the same (g3 4532, g4 4536, g4 without VRINT 4533): Octane's hot loops weren't short of registers or rounding. Kept (real code that floors or holds many doubles gains). One suite run lost RegExp's output; 4 runs of RegExp alone after it all fine.
- Profiles with UnixLib W40: Richards, NavierStokes, Crypto spend 93-95% of their samples in JIT code (before W40 these were invisible). Next: map the hot JIT pages to functions (DFG disassembly dump).

## Native RISC OS 5.31 on the same Pi 4 (2026-11-20, 21:30-22:05)
- **jsc crashes at random in a TaskWindow natively** (aborts, illegal instructions, segfaults in C++ code at run or exit), with the JIT on, with only the baseline JIT and **with no JIT at all** (JSC_useJIT false), so not the JIT: all of WebKit is Thumb-2, and a TaskWindow task is switched out at arbitrary points; the likely cause is VFPSupport's lazy context restore restarting a Thumb instruction 2 bytes early (found 2026-11-11 for Wimp_Poll; Strada's tasks reclaim VFP after their own polls, which a TaskWindow can't). ROL doesn't show it. **Run jsc single-tasking natively** (an Obey with WimpSlot, no TaskWindow): clean every time.
- **Full Octane natively, single-tasking, jsc252g4: 5774** (same jsc under ROL in a TaskWindow 4536). Richards 4809, DeltaBlue 4534, Crypto 5196, RayTrace 8430, EarleyBoyer 8556, RegExp 1178, Splay 3003 / 1760, NavierStokes 7489, PdfJS 6351, Mandreel 5759 / 6963, Gameboy 11198, CodeLoad 6379, Box2D 10167, zlib 12481, Typescript 10022. (Iris's 3263 was measured under ROL; not yet measured natively.)
- Tried, not kept: the megamorphic load cache on 32-bit (InlineCacheCompiler: LoadMegamorphic for GetById with a 32-bit lookup): Typescript 10013 / 9980, PdfJS 6344 / 6343, Richards 4830 / 4822 (without / with, two runs each natively): nothing; the given-up sites in these aren't plain GetById of cacheable shapes.

## The whole browser links (2026-11-21, 00:28)

GTK build (work16/webkit-jit-build-media-rtc-neon) complete: MiniBrowser, WebKitWebProcess and WebKitNetworkProcess link (about 205 MB each unstripped). Not yet packaged or run on RISC OS. Fixes on the way (stages 6-10):
- Stage 6: cc1plus killed by the OOM killer (jsc and GTK builds at once, no swap); swap on, rerun clean.
- ConnectionGLib.cpp: `<fcntl.h>` for shm_open's flags; `Vector::data()` is private in 2.52, send() goes through `span().subspan()`.
- WebPageProxy.cpp: our launch log used `m_process`/`process()`: 2.52 `m_legacyMainFrameProcess`/`legacyMainFrameProcess()`.
- DrawingAreaCoordinatedGraphics.cpp: `SharedMemory::data()` gone: `memsetSpan(mutableSpan().first(needed), 0)`.
- WebProcessMainGtk.cpp (WEBKIT_LOG_JS_STACK): VMInspector.h isn't a JSC private header in 2.52: added to JavaScriptCore/CMakeLists.txt (a new port file).
- AudioFileReaderRISCOS.cpp: `createBusFromInMemoryAudioFile` takes a `std::span<const uint8_t>` in 2.52.
- **accessibility/riscos/AccessibilityRISCOS.cpp (new):** with USE_ATSPI off, GTK has no platform accessibility code; ours keeps the tree (empty wrappers, as AXCoreObject.h for RISCOS) and posts nothing. Built when CMAKE_SYSTEM_NAME is RISCOS and USE_ATSPI is off.
- **platform/graphics/riscos/GPUModeRISCOS.cpp (new):** `riscos_webkit_gpu_mode()` (MiniBrowser$GPU) moved out of PlatformDisplayRISCOS.h, which nothing includes in 2.52; HardwareAccelerationManager.cpp needs it. (2.52 has no USE_EGL CMake variable: built for every RISCOS build.)
- PlatformDisplayRISCOS.h is now unused apart from its notes: the display/GPU design for 2.52 (above, "Display and GPU") is still to do.

## First runs on native RISC OS 5.31 (2026-11-21)
- **IPC crash (fixed):** 2.52's `Vector::grow()` release-asserts the new size isn't smaller; `riscosReadMessage` grew m_readBuffer (already at capacity) to the message length: every helper task aborted on its first message (and a dying helper could hang the desktop on exit). Now `resize(length)`. Found with a temporary `--wrap=abort` backtrace by the unwind tables.
- **Runs:** BBC Home draws (CPU Skia). Octane in the browser 4152-4445 (jsc standalone 5774, Iris on ROL 3263).
- **Split build for 2.52:** `link-split.sh` takes the build's extra `--wrap` options, links one at a time (2.5 GB each; SPLIT_JOBS=3 for parallel) and puts the data at &20000 (binutils 2.45 starts the data segment on a 64 KB boundary: &18000 became &10000, over the loader). Slots 14 MB each instead of 160 MB. Loader: Data/Code closed when it stops with an error.
- **Memory:** Octane took the web task to ~760 MB of malloc heap that never went back. Now: `RAMSize.cpp` (RISC OS: min(RAM, free/2, 512 MB), at least 64 MB) so JSC's heap grows less; `FastMalloc.cpp` JSC's 16 KB blocks from 256 KB mmap'd chunks (UnixLib-web's PMP area), unmapped when empty (2 spare kept); UnixLib-web W42 maps malloc blocks >= 64 KB. Octane: lowest free 379 -> 678 MB, afterwards 379 -> 851 MB; score 4200 -> 4337-4445.
- Mesa: linked with riscos-mesa 20.3.5-23test2 (shared contexts natively and RISC3D 0.12 on ROL); GPU path (2.52's SHM read-back) not tried yet.
- **TEMPORARY in the patch (to remove):** main.c `riscos_trace` (Trace file), AuxiliaryProcessMain.cpp `riscosAbortScan` and `__wrap_abort` (+ `--wrap=abort` in MiniBrowser's CMakeLists.txt).
- To do: text sits too high in boxes (font ascent?); GPU mode test.
- **Fonts (fixed 2026-11-21):** Skia's fontconfig manager only accepts the family asked for or a strong alias (weakly just "sans"/"serif"/"monospace"); RISC OS's fontconfig setups (UnixFC's, ours) give generic families as weak `<prefer>` aliases, so `sans-serif`, `serif`, `monospace`, `system-ui` gave Skia's empty typeface (ascent/descent 0; text drawn by per-character fallback, too high in its line, serif/mono shown in sans, bold ignored). FontCacheSkia.cpp: for a generic family that matches nothing, ask fontconfig (FcFontMatch) which family it picks and match that by name; last resort likewise via "sans-serif". Octane's boxes now right; bold shown.
- **GPU drawing (2026-11-21):** `MiniBrowser$GPU always` natively uses RISC3D/V3DRender through riscos-mesa. With 2.52's shared-memory transport (no dmabuf) it was slower than the CPU (38.7/15.7 fps boxes/scroll vs 50.2/24.8). Changes: compositor paints mirrored on RISC OS (AcceleratedSurface.h shouldPaintMirrored false) so buffers are top row first and the UI plots them without cairo's flip (AcceleratedBackingStore.cpp, which also redraws only the frame's damage); RenderTargetSHMImage uses riscos-mesa 20.3.5-23test4's `EGL_RISCOS_image_memory` (renderbuffer over the shared buffer itself, rows padded to 64 bytes; glFinish per frame, no read back) where listed, else reads back only the rows drawn. Result (Pi 4 native, V3DRender 2D off): **58.9 fps moving boxes, 44.4 fps scrolling** (CPU 50.2/24.8). With `*V3DRender 2D on` frames corrupt and render jobs hang/reset: V3DRender handoff `2026-11-21-v3drender-2d-with-3d-corrupts-gpu-drawing.md`. TEMPORARY timing log lines ("GPU finish/read back") in AcceleratedSurface.cpp; "GPU:" diagnostic in GPUModeRISCOS.cpp.
- **Corruption in GPU mode (2026-11-21, later):** happened with V3DRender's 2D off too: the cause was physical page moves of the imported shared memory under the GPU (V3DRender 0.23 handles Service_PagesUnsafe/Safe: 41,705 jobs, 0 timeouts). AcceleratedSurface.cpp also touches every page of a new buffer (memset) before importing it.
- **Cookies (2026-11-21):** WebKitGTK keeps cookies in memory unless the program sets a store; MiniBrowser's GTK3 code only did with `--cookies-file`. On RISC OS it now defaults to `<Choices$Write>.MiniBrowser.Cookies` (SQLite), not in private or automation mode.
- **Video drawing (2026-11-21):** YouTube used the VideoCore decoder but showed ~8 fps (GPU mode) or 1-2 (CPU): each frame repainted the page around the video, converted and scaled by swscale, then copied whole for Skia. Now: (1) reelcore draws into pooled SkData that the SkImage owns (no copy; both players); (2) when the page is composited the video is its own layer (`platformLayer()`, CoordinatedPlatformLayerBufferProxy): each frame goes to the compositor, the page isn't repainted; (3) that frame is 4:2:0 planes (`reelcore_draw_yuv420`, plain row copies) in three GL_LUMINANCE textures converted and scaled by TextureMapper's YUV shader (video range, BT.601/709); full-range video, or `WEBKIT_REEL_RGB_LAYER=1`, uses an RGB picture at the video's size instead. Plane textures are never deleted (the buffer may go on a thread without GL): freed ones are reused for the next frames.

## WebAssembly SIMD and 32-bit NEON paths (2026-12-11, Strada 0.0.0.204)
- **WebAssembly SIMD on 32-bit ARM (BBQ):** upstream's 32-bit BBQ had every SIMD operation as UNREACHABLE and Options turned SIMD off. Now (all `riscos:`):
  - a v128 never gets a register: temps, locals and arguments stay in their 16-byte stack slots (`allocateWithHint`, `loadIfNecessary`, block arguments and results); the wasm calling convention passes v128 arguments and results on the stack on 32-bit (WasmCallingConvention.h);
  - moves between slots, globals and the exception payload go through d18 (or a D-register pair: d16:d17 is the v128 temporary for move cycles); MacroAssemblerARMv7's vector moves are left as stubs (that header is in most of JSC);
  - wasm memory is reached alignment-fault safe: 8 and 16 bytes with VLD1.8/VST1.8 (emitted as raw T32 words, `riscosEmitNEONByteTransfer`), 1, 2 and 4 bytes a byte at a time;
  - constants, splat, extract/replace lane and the load/store variants are inline; the lane arithmetic is `wasmSIMD32Operation`, one C call per operation (VFP for floats: NEON flushes subnormals);
  - the 32-bit in-place interpreter's `argumINT _stack_vector` (an upstream `break`) copies the 16 bytes: every function passes through it on entry before the prologue OSR into BBQ;
  - Options: SIMD left on for `OS(RISCOS) && CPU(ARM_THUMB2)`, `forceAllFunctionsToUseSIMD` not forced on 32-bit, WasmThunks' FPR saves stay 64-bit.
  - Pi 4: wasm-feature-detect `simd` was the only engine-specific failure; `tests/riscos/js/simd` (every operation, unaligned memory, calls, blocks, globals) matches Node byte for byte (all 884 lines) after two fixes: splat had the result bound before the scalar was read; i64x2 comparisons are all signed (JSC calls 0xda/0xdb "I64x2LeU/GeU" with an unsigned sign mode, but they are le_s/ge_s).
- **WebKit's ARM64-only NEON paths on 32-bit NEON** (`WTF_SIMD_ARMV7_NEON`): SIMDHelpers' reductions (vmaxvq/vminvq/vaddlvq are AArch64-only and simde gave them as scalar loops through memory, in the lexer, JSON, HTML fast path, text layout and typed arrays) as ARMv7 sequences; StringCommon equality, Latin-1/UTF-16 equality, find8/16NonASCII, the 8-to-16 copy and charactersAreAllLatin1 enabled; ctz and reverseBits32 use ARMv7's rbit/clz. Not the float finds (NEON flushes subnormals) or the paths that read words from unaligned addresses (RISC OS has alignment faults on). `tests/riscos/js/strings` matches Node.
- **This patch was regenerated from a fresh tree:** 11 sections had been whole-file creations (`@@ -0,0`) of files stock 2.52.6 has (DataLog.cpp, AssemblyHelpers.h, JSCJSValue.cpp, ImageFrameWorkQueue.cpp, cssjit's RegisterAllocator.h, StackAllocator.h and SelectorCompiler.cpp, and four Skia files), which `patch` prepends to the stock file. They are now ordinary diffs against stock.
- **0.0.0.204 had empty user agent style sheets** (found on the Pi: wasm-feature-detect showed the text of its `<style>` and `<script>`, and nothing was a block). The build's ninja run had been started without `TC` exported, so `tools/arm-riscos-gnueabihf-g++ -E` (WebKit's CSS preprocessor here) failed and `make-css-file-arrays.pl` wrote zero-length arrays without an error. The bindings (same preprocessor) were made later with TC set and were fine. 0.0.0.205 is the same code with the sheets remade; the wrapper now stops with a message when TC isn't set and `package-minibrowser.sh` refuses empty sheets. SIMD itself passed on 0.0.0.204 (wasm-feature-detect's `simd` was ticked).
- **Colour emoji (0.0.0.206–207, packaging only).** wasm-feature-detect's marks (U+2714 U+FE0F, U+274C) were missing-glyph boxes: the package had only DejaVu Sans. 0.0.0.206 adds Noto Color Emoji (OFL 1.1, Licences.Emoji; 10.8 MB, CBDT bitmaps through FreeType's PNG support) and an `emoji` family alias. 0.0.0.207 also unmaps DejaVu Sans's ~98 black-and-white Emoji_Presentation characters (`tools/strip-emoji-cmap.py`): WebKit only skips a text font for emoji in families marked generic, which on Skia/GTK `sans-serif` isn't (only Cocoa's FontFamilyPlatformSpecification is), so 😀 ☕ ♈ ⚡ had come from DejaVu in black and white. Checked on the Pi: faces, skin tones, flags, ZWJ families, keycaps and ❤️ in colour; ✓ ✗ and ☕︎ (FE0E) stay text. `EMOJI_FONT=` packages without it.
- **neonbench and the equal() fix (0.0.0.208).** An A/B of the same WTF source with and without the ARMv7 NEON paths (`tests/riscos/neonbench`, `RISCOS_NO_ARMV7_NEON_PATHS` in SIMDHelpers.h) on the Pi: `find` in UTF-16 is 2.5-5x faster (40 chars 18 ns against 71; 64 KB 21-40 us against 109), `charactersAreAllLatin1` ~12%, but 0.0.0.204-207's `equal()` was 2-4x *slower* than the old memcmp at every length (16-bit 64 chars: 165 ns against 43), because GCC treats this target as strict-alignment and every `unalignedLoad<uint8x16_t>` became a `memcpy` call in a large stack frame. `riscosEqualBytes` (memcmp under 16 bytes, VLD1.8 from 16) replaces the 8-bit, 16-bit and mixed `equal()`s on ARMv7: now equal to or up to 2x faster than before (8-bit 24 chars 14 ns against 27), and 0 of 61,812 correctness checks wrong.
- **The window's own Wimp scroll bars scroll the page (0.0.0.208).** Owner: lose the GTK/WebKit scroll bar inside the canvas and use the Wimp's. riscos-gtk a7fc6cc (devkit `riscos-gtk-sdk-dev-a7fc6cc-mwc2`, libgtk/libgdk/libgailutil and gdkriscoswimp.h installed into sysroot16; the old ones kept as `.pre-a7fc6cc`) gives a toplevel program-driven scroll bars (`gdk_riscos_window_set_scroll_bars/_state/_func`); the work area never moves. BrowserRISCOS.c: a user style sheet hides the main frame's scroll bar only (`:root{scrollbar-width:none}`, `:root::-webkit-scrollbar{display:none}`); a top-frame script in world `strada-scroll` posts `stradaScroll` once a frame on scroll/resize/load/ResizeObserver; the UI then reads scrollX/Y, scrollWidth/Height, innerWidth/Height from the window's shown page and sets the state in GDK pixels with the toolbar/tab height added to total and visible (so the slider is the page's). A Wimp drag/click → `window.scrollTo(..., 'instant')` from an idle. Updated on tab switch and size-allocate. `Strada$WimpScroll off` gives the old look. Not yet run on the Pi.
- **0.0.0.209: video layer left over the next page; typed YouTube watch addresses; AV1 opt-in.** On the Pi (0.0.0.208) the YouTube picture stayed on the screen over Octane after the tab went on. (1) ReelOverlay.cpp: active routes are listed; after each composite a route whose video the last two composites didn't draw is stopped on the main thread (a paused player, or a page kept for back/forward, never re-checked before). (2) AcceleratedBackingStore::update: a new surface takes down the old one's overlay/GPU video (a suspended web task can't say). (3) BrowserBlocker.c: www.youtube.com is no longer sent to `?app=desktop&persist_app=1` on the session's first page (YouTube answered a typed watch address with its home page); only m.youtube.com pages come back. (4) MSE: `*Set MiniBrowser$AV1 on` offers av01 up to 1280x720, only with MWC worker cores (dav1d on the processor); decodingInfo says not smooth/power-efficient so sites keep to H.264 where offered.
