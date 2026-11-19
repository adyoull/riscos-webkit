# Porting the RISC OS changes from 2.44.0 to 2.52.6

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
1. **IPC on 2.52's GTK design.** 2.52's GTK port builds Platform/IPC/glib/ConnectionGLib.cpp (GSocket, SOCK_SEQPACKET, GUnixFDMessage), not unix/ConnectionUnix.cpp (now for non-GLib ports). Our RISC OS IPC (handles instead of SCM_RIGHTS: shared memory by name with the "Strada acks" table, sockets released/adopted, the wake message, traces and stats; send() not sendmsg()) is merged into ConnectionUnix.cpp, which isn't compiled for GTK. Either move it into ConnectionGLib.cpp, or build ConnectionUnix.cpp on RISC OS with Connection.h's USE(GLIB) member block switched for OS(RISCOS). Also IPCUtilitiesUnix.cpp createPlatformConnection: AF_INET SOCK_STREAM + TCP_NODELAY on RISC OS (ProcessLauncherGLib asks for SOCK_SEQPACKET).
2. **Display and GPU (with Skia):** PlatformDisplay needs a real EGL display in 2.52 (riscos-mesa surfaceless/default, software when no RISC3D); our PlatformDisplayRISCOS.h, AcceleratedBackingStoreDMABuf.cpp and AcceleratedSurfaceDMABuf.cpp changes (2.52: CoordinatedGraphics/AcceleratedSurface.cpp, gtk/AcceleratedBackingStore.cpp) to be redone; Skia's GL contexts need sharing (riscos-mesa handoff).
3. **Our 43 new files** compile against 2.52's interfaces (MediaPlayerPrivate*, RealtimeMediaSource, PeerConnectionBackend, AudioDestination, VideoFrame...): fix as the compiler reports.
4. **build-webkit.sh for 2.52:** -DUSE_GSTREAMER=OFF, USE_SKIA (default ON), USE_LIBDATACHANNEL, -DUSE_ATSPI handled in OptionsGTK.cmake, new toolchain path; JPEG XL/AVIF/libbacktrace etc. off.
5. NetworkCacheStorage: re-measure reads on the Pi (our main-thread read is gone).
6. Dropped (video-off only): FullscreenManager, InjectedBundlePageFullScreenClient, GPUDevice, WebCoreArgumentCoders guards.
