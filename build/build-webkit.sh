#!/bin/sh -e
# Copyright (C) 2026 Andrew Youll. BSD-2-Clause: see LICENSE.
# WebKitGTK (GTK 3) for RISC OS (WEBKIT=2.54 GCC16=1 for the version Strada
# is built from, 2.52 or unset for the older ports), on the riscos-gtk SDK, with a small
# feature set to start: no media (video, audio, WebRTC; see MEDIA and
# WEBRTC below), no WebGL, no
# sandbox, no spell-check. JavaScript through WebKit's JIT (baseline and
# DFG; WebKit's 32-bit ARM JIT needs the whole build to be Thumb-2), or with
# JIT=0 interpreted only (CLoop, ARM code), in a build folder of its own.
#
#   build/build-webkit.sh [configure|build|all]   (default: all)
#
# Needs build/build-icu.sh and build/build-deps.sh first.
cd "$(dirname "$0")/.."
. build/env.sh
export PKG_CONFIG=$HERE/tools/arm-riscos-gnueabihf-pkg-config
S=$WORK/webkit
if [ "${JIT:-1}" = 1 ]; then
  B=$WORK/webkit-jit-build
  ENGINE="-DENABLE_JIT=ON -DENABLE_C_LOOP=OFF -DENABLE_DFG_JIT=ON -DENABLE_FTL_JIT=OFF"
  # -mrestrict-it: no IT block longer than one 16-bit instruction. RISC OS
  # on Linux (1.0.0018) loses the IT state when it returns from a page
  # fault inside an IT block, so the block's later instructions would run
  # unconditionally; a lone instruction that faulted had its condition met.
  THUMB="-mthumb -mrestrict-it"
else
  B=$WORK/webkit-build
  ENGINE="-DENABLE_JIT=OFF -DENABLE_C_LOOP=ON -DENABLE_DFG_JIT=OFF -DENABLE_FTL_JIT=OFF"
  THUMB=
fi
# MEDIA=1: <video>, <audio> and Media Source Extensions played by
# reelcore (riscos-ffmpeg's player core: FFmpeg, VideoCore H.264, the Pi
# 4's HEVC block) instead of GStreamer, in a build folder of its own.
# Needs the riscos-ffmpeg devkit unpacked at $REEL_DEVKIT.
MEDIA_OPTS="-DENABLE_VIDEO=OFF -DENABLE_MEDIA_SOURCE=OFF"
MEDIA_LIBS=
if [ "${MEDIA:-0}" = 1 ]; then
  B=$B-media
  REEL_DEVKIT=${REEL_DEVKIT:-$WORK/ffmpeg-devkit}
  [ -f "$REEL_DEVKIT/lib/libreelcore.a" ] || { echo "no riscos-ffmpeg devkit in $REEL_DEVKIT" >&2; exit 1; }
  # Web Audio too: output through SharedSoundBuffer, decoding and FFTs by
  # FFmpeg (Source/WebCore/platform/audio/riscos)
  MEDIA_OPTS="-DENABLE_VIDEO=ON -DENABLE_MEDIA_SOURCE=ON -DENABLE_WEB_AUDIO=ON -DUSE_REEL=ON -DUSE_GSTREAMER_GL=OFF -DUSE_GSTREAMER_TEXT_SINK=OFF"
  INC_REEL="-isystem $REEL_DEVKIT/include"
  # reelcore's SDL2 audio calls, answered "no SDL" (build/reel/sdl-none.c)
  mkdir -p "$WORK"
  NOSDL=$WORK/reel-sdl-none.o
  [ "$NOSDL" -nt build/reel/sdl-none.c ] || arm-riscos-gnueabihf-gcc -O2 -c build/reel/sdl-none.c -o "$NOSDL" || exit 1
  MEDIA_LIBS="$NOSDL -L$REEL_DEVKIT/lib -lreelcore -lavformat -lrotls -lavfilter -lavcodec -lpostproc -lswscale -lswresample -lavutil -lhwvideo -lhevcdec -lvcdec -ldav1d -lopus -lvorbisenc -lvorbis -logg -lmp3lame -lx264 -lz"
fi
# WEBRTC=1 (with MEDIA=1): RTCPeerConnection and data channels by
# libdatachannel (build/build-webrtc-deps.sh: Mbed TLS, libjuice, usrsctp,
# libSRTP), in a build folder of its own. No capture devices yet.
RTC_OPTS="-DENABLE_MEDIA_STREAM=OFF -DENABLE_WEB_RTC=OFF"
RTC_LIBS=
if [ "${WEBRTC:-0}" = 1 ]; then
  [ "${MEDIA:-0}" = 1 ] || { echo "WEBRTC=1 needs MEDIA=1" >&2; exit 1; }
  [ -f "$P/lib/libdatachannel.a" ] || { echo "run build/build-webrtc-deps.sh first" >&2; exit 1; }
  B=$B-rtc
  RTC_OPTS="-DENABLE_MEDIA_STREAM=ON -DENABLE_WEB_RTC=ON -DUSE_LIBDATACHANNEL=ON -DUSE_GSTREAMER_WEBRTC=OFF -DLIBDATACHANNEL_INCLUDE_DIR=$P/include/libdatachannel"
  RTC_LIBS="-ldatachannel -ljuice -lusrsctp -lsrtp2 -lmbedtls -lmbedx509 -lmbedcrypto"
fi
# NEON=1: compiled for NEON (GCC may then use it for loops: integers; not
# floating point, which NEON doesn't do to IEEE rules) and scheduled for
# the Pi 4's Cortex-A72 (-mtune: runs anywhere, best there), in a build
# folder of its own. Strada needs a NEON processor already (its picture and
# compression libraries are built for NEON outright).
# -mcpu=generic-armv7-a: with -mfpu=neon GCCSDK's driver adds -mcpu=cortex-a8,
# which only gives a "conflicts with -march=armv7-a" warning (-march and
# -mtune win: the code is the same, checked). Not -mcpu=cortex-a72: that
# makes ARMv8 code (ldaexd, sdiv), which an ARMX6's Cortex-A9 can't run.
CPU=
if [ "${NEON:-0}" = 1 ]; then
  B=$B-neon
  CPU="-mfpu=neon -mtune=cortex-a72 -mcpu=generic-armv7-a"
fi
# WebAssembly (JavaScriptCore's in-place interpreter and BBQ JIT on 32-bit
# ARM): on from 0.0.0.188, in the usual build folder. WASM=0 builds without
# it; WASM=1 is the 0.0.0.177 test build's own folder (-wasm).
WASM_OPTS="-DENABLE_WEBASSEMBLY=ON"
case "${WASM:-}" in
  0) WASM_OPTS="-DENABLE_WEBASSEMBLY=OFF" ;;
  1) B=$B-wasm ;;
esac
SRC=$S/webkitgtk-$WEBKIT_VERSION
# WebKitGTK 2.52 and 2.54 (GCC16=1): Skia draws pages (Cairo is gone
# from WebKit); it is in WebKit's own source tree. Media stays Reelcore's
# (USE_REEL replaces GStreamer as in 2.44).
V252=
case "$WEBKIT_VERSION" in 2.5?.*)
  V252="-DUSE_SKIA=ON -DUSE_SYSPROF_CAPTURE=OFF -DUSE_FLITE=OFF -DENABLE_WEBXR=OFF" ;;
esac
step=${1:-all}
[ -f "$P/lib/libsoup-3.0.a" ] || { echo "run build/build-deps.sh first" >&2; exit 1; }
[ -f "$P/lib/libgio-acornssl.a" ] || { echo "run build/build-gio-acornssl.sh first" >&2; exit 1; }
if [ ! -d "$SRC" ]; then
  mkdir -p "$S"
  tar xJf "$DL/$WEBKIT_TARBALL" -C "$S"
  patch -d "$SRC" -p1 < patches/webkitgtk-$WEBKIT_VERSION-riscos.diff
fi
# -u eglGetProcAddress: link riscos-mesa's EGL (and with it every core
# EGL function) into the programs. WebKit calls EGL only through libepoxy,
# which finds the functions at run time, so nothing else would pull Mesa
# in (riscos-gtk's devkit asks the same of GL programs). Without it,
# eglQueryString wasn't found on the Pi and the browser stopped.
# -u WebKitResourcesGResourceBundle_get_resource: WebKit's built-in files; -u InspectorGResourceBundle_get_resource: the Web Inspector's (0.0.0.237)
# (the missing-image picture, the text area's resize corner...) are a
# GResource bundle that registers itself from a constructor. Nothing calls
# into that object, so a static link left it out, and the web process
# reported "g_bytes_get_data: assertion 'bytes != NULL'" on bbc.co.uk.
# (The Web Inspector's bundle, InspectorGResourceBundle, is left out: no
# inspector yet, and it's several MB.)
# Static linking: CMake's Find modules link each library without the
# libraries it needs itself (GLib without PCRE2, libffi, libintl...), so
# every library's full --static list goes at the end of every link line.
PCS="gtk+-3.0 libsoup-3.0 libwoff2dec libbrotlidec libxml-2.0 sqlite3 libwebp libwebpdemux harfbuzz-icu icu-uc icu-i18n egl glesv2 epoxy libgcrypt libtasn1 libpsl libnghttp2 fontconfig freetype2 libpng libjpeg zlib"
# gio-acornssl (build/build-gio-acornssl.sh) first: it needs GIO.
STATIC_LIBS="$RTC_LIBS $MEDIA_LIBS -lgio-acornssl -lmbedtls -lmbedx509 -lmbedcrypto $($PKG_CONFIG --libs $PCS | sed "s/ -pthread//g") -lwoff2common -lbrotlicommon -lMesaGPU -lgpg-error -lstdc++ -lm"
MAP="-fmacro-prefix-map=$SRC=webkit-$WEBKIT_VERSION -fmacro-prefix-map=$B=build -ffile-prefix-map=$SRC=webkit-$WEBKIT_VERSION -ffile-prefix-map=$B=build"
INC="-isystem $UL_INC ${INC_REEL:-}"
# Each function and object in a section of its own, and the link keeps only
# the ones used: the three tasks are one program, but much of WebKit is in
# unified source files, so without this a file's every function came in
# with any one of them.
GC="-ffunction-sections -fdata-sections"
# PGO=generate: the training build (objects count where they go; each task
# writes its counts at exit, see riscos_webkit_process_main); PGO=use: built
# with those counts (build/pgo-merge.sh puts them back as .gcda files beside
# the objects). Either changes every compile's flags: reconfigure (step
# configure or all) and everything is compiled again.
case "${PGO:-}" in
  generate) PGOF="-fprofile-generate -fprofile-update=single -fprofile-info-section=gcov_info -DSTRADA_PGO_GENERATE=1"; PGOL="-fprofile-generate" ;;
  use) PGOF="-fprofile-use -fprofile-partial-training -fprofile-correction -Wno-missing-profile -Wno-coverage-mismatch"; PGOL= ;;
  "") PGOF=; PGOL= ;;
  *) echo "PGO is generate, use or empty" >&2; exit 1 ;;
esac

if [ "$step" = configure ] || [ "$step" = all ]; then
mkdir -p "$B"
# A fresh cache each time: given the compiler again, CMake throws an old
# cache away and configures without the -D options.  Objects are kept.
rm -f "$B/CMakeCache.txt"
cmake -G Ninja -S "$SRC" -B "$B" \
  -DCMAKE_TOOLCHAIN_FILE="$HERE/tools/riscos-webkit.cmake" -DRCD_DIR="$RCD_DIR" -DRISCOS_TOOLCHAIN="$TC" \
  -DRISCOS_DEVKIT="$P" -DCMAKE_FIND_ROOT_PATH="$SYSROOT;$P" \
  -DPKG_CONFIG_EXECUTABLE="$PKG_CONFIG" \
  -DCMAKE_BUILD_TYPE=Release -DPORT=GTK \
  -DUSE_GTK4=OFF -DUSE_SOUP2=OFF \
  -DENABLE_X11_TARGET=OFF -DENABLE_WAYLAND_TARGET=OFF -DENABLE_QUARTZ_TARGET=OFF \
  -DENABLE_INTROSPECTION=OFF -DENABLE_DOCUMENTATION=OFF -DENABLE_JOURNALD_LOG=OFF \
  -DUSE_GBM=OFF -DUSE_LIBDRM=OFF -DUSE_LCMS=OFF -DUSE_LIBBACKTRACE=OFF \
  -DUSE_LIBHYPHEN=OFF -DUSE_LIBSECRET=OFF -DUSE_WOFF2=ON -DUSE_AVIF=OFF \
  -DUSE_JPEGXL=OFF \
  -DENABLE_BUBBLEWRAP_SANDBOX=OFF -DENABLE_GAMEPAD=OFF -DENABLE_SPELLCHECK=OFF \
  -DENABLE_WEBDRIVER=OFF -DENABLE_PDFJS=OFF -DENABLE_MINIBROWSER=ON \
  -DENABLE_WEB_AUDIO=OFF $MEDIA_OPTS $RTC_OPTS \
  -DENABLE_WEB_CODECS=OFF -DENABLE_SPEECH_SYNTHESIS=OFF \
  -DENABLE_WEBGL=OFF -DENABLE_XSLT=OFF -DENABLE_GEOLOCATION=OFF \
  -DENABLE_ACCESSIBILITY=OFF \
  $ENGINE $V252 \
  $WASM_OPTS -DENABLE_SAMPLING_PROFILER=ON -DUSE_SYSTEM_MALLOC=ON \
  -DENABLE_API_TESTS=OFF -DDEVELOPER_MODE=OFF \
  -DCMAKE_C_FLAGS="$THUMB $CPU $GC $INC $MAP $PGOF" -DCMAKE_CXX_FLAGS="$THUMB $CPU $GC $INC $MAP $PGOF" \
  -DCMAKE_EXE_LINKER_FLAGS="$PGOL -L$UL_LIB -L$P/lib $P/lib/icudata-stub.o -Wl,--gc-sections -Wl,-u,eglGetProcAddress -Wl,-u,riscos_mesa_gpu -Wl,-u,WebKitResourcesGResourceBundle_get_resource -Wl,-u,InspectorGResourceBundle_get_resource" \
  -DCMAKE_CXX_STANDARD_LIBRARIES="$STATIC_LIBS" -DCMAKE_C_STANDARD_LIBRARIES="$STATIC_LIBS" \
  > "$B/../webkit-configure.log" 2>&1 || {
    grep -B2 -A8 "CMake Error" "$B/../webkit-configure.log" | head -60; exit 1; }
grep -A200 "Enabled features" "$B/../webkit-configure.log" | head -120
fi

if [ "$step" = build ] || [ "$step" = all ]; then
  # As many compiles as cores: some WebCore units need 2-3 GB each.
  ninja -C "$B" -k 0 -j${JOBS:-$(nproc)} ${TARGETS:-}
fi
