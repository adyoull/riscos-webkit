#!/bin/sh -e
# Copyright (C) 2026 Andrew Youll. BSD-2-Clause: see LICENSE.
# The split image: the browser linked statically as usual, but with its
# code (and read-only data) at an address of its own, away from its data,
# so that the loader (package/minibrowser/loader) can put one copy of the
# code in a dynamic area for all three tasks and only each task's data in
# its slot. Why: a Wimp task switch maps the slot out and in (and on RISC
# OS on Linux the task then faults in every page of it that it touches);
# a dynamic area stays put. A shared library would do the same, but
# GCCSDK's -fPIC can't be assembled as Thumb-2, which WebKit's JIT needs.
#
# Nothing is compiled: this links the ordinary build's objects
# (build/build-webkit.sh) three times, with the code at three addresses,
# and tools/mksplit.py works out from the differences every place that
# holds an address of code. About two minutes.
# Output: $B/split/Code and $B/split/Data, packaged by
# SPLIT=1 build/package-minibrowser.sh
cd "$(dirname "$0")/.."
. build/env.sh
B=$WORK/webkit-jit-build${MEDIA:+-media}${WEBRTC:+-rtc}
[ "${NEON:-0}" = 1 ] && B=$B-neon
[ "${WASM:-0}" = 1 ] && B=$B-wasm
# BUILD_DIR: another build folder (the 2.54 browser's, /build/w254b-build-media-rtc-neon)
[ -n "${BUILD_DIR:-}" ] && B=$BUILD_DIR
[ -f "$B/build.ninja" ] || { echo "no build in $B (MEDIA and WEBRTC as for build-webkit.sh)" >&2; exit 1; }
# Objects older than a header they were compiled with (a devkit swapped
# under the build, objects compiled one at a time): stop. 0.0.0.228-0.0.0.243
# linked reelcore's mwc22 library into objects compiled against mwc18's
# reelcore.h (ReelCoreStats 360 bytes, now 368): each reelcore_stats call
# wrote 8 bytes past the caller's struct on its stack, and the web task
# died a few seconds into every video. STALE_OK=1 links anyway.
if [ "${STALE_OK:-0}" != 1 ]; then
  stale=$(cd "$B" && ninja -t deps 2>/dev/null | awk '
    /^[^ ].*: #deps/ { obj = $1; sub(/:$/, "", obj); next }
    /^    \/.*(ffmpeg-devkit|mesadevkit)/ { print obj " " $1 }' | while read -r obj dep; do
      [ -e "$obj" ] && [ "$dep" -nt "$obj" ] && echo "$obj (older than $dep)"
    done | head -20)
  if [ -n "$stale" ]; then
    echo "link-split: objects older than headers they include; recompile them (ninja -t commands <obj>):" >&2
    echo "$stale" >&2
    exit 1
  fi
fi
# The UnixLib version Strada shows (main.c's STRADA_UNIXLIB) must be the
# library's own: 0.0.0.393 to 0.0.0.396 said web78 and had web79.
ulv=$(sed -n 's/^AC_INIT(\[[^]]*\], \([^,]*\),.*/\1/p' "$UNIXLIB_WEB/libunixlib/configure.ac")
grep -aqF "$ulv" "$B/Tools/MiniBrowser/gtk/CMakeFiles/MiniBrowser.dir/main.c.o" || {
  echo "link-split: main.c's STRADA_UNIXLIB isn't $ulv: correct it and recompile main.c" >&2; exit 1; }
O=$B/split
mkdir -p "$O"
# The data's address in the slot: &8000 to &18000 is the loader's. On a
# 64 KB boundary: binutils 2.45 (GCC 16's) starts the data's segment on
# one (max-page-size), so &18000 came out as &10000, over the loader.
DATA=0x20000
# GTK_LIB: take GTK and the libraries under it from another riscos-gtk
# devkit's static libraries (its sysroot/riscos-gtk/lib) than the one the
# build was compiled against. RC18's work with objects compiled against
# RC11's headers, and have the NEON copy to the screen and the NEON
# pixman, libjpeg and libpng chosen at run time. The libraries taken are
# the ones that devkit also has as shared libraries (its "so" directory),
# less libepoxy (ours has EGL).
GTK_LIB=${GTK_LIB:-}
PACK=
if [ -n "$GTK_LIB" ]; then
  [ -f "$GTK_LIB/libgtk-3.a" ] && [ -d "$GTK_LIB/../so" ] || { echo "GTK_LIB: no riscos-gtk libraries in $GTK_LIB" >&2; exit 1; }
  PACK=$(cd "$GTK_LIB/../so" && ls lib*.so | sed 's/^lib//; s/\.so$//' | grep -v '^epoxy$' | tr '\n' ' ')
fi
python3 - "$B/build.ninja" "$O/MiniBrowser.rsp" "$P" "$GTK_LIB" $PACK <<'PY'
import sys, re, os
P, gtk_lib, pack = sys.argv[3], sys.argv[4], set(sys.argv[5:])
lines = open(sys.argv[1]).read().split('\n')
objs = libs = None
for i, l in enumerate(lines):
    if l.startswith('build bin/MiniBrowser:'):
        objs = re.sub(r' \|.*', '', l).split()[3:]
        for m in lines[i + 1:i + 40]:
            if m.strip().startswith('LINK_LIBRARIES ='):
                libs = m.split('=', 1)[1].split()
                break
        break
if not objs or not libs:
    sys.exit('link line of bin/MiniBrowser not found')
out = []
for a in libs:
    if gtk_lib and a.startswith(P + '/lib/lib') and a.endswith('.a'):
        n = a[len(P + '/lib/lib'):-2]
        if n == 'png':
            n = 'png16'
        if n in pack:
            b = gtk_lib + '/lib' + n + '.a'
            if not os.path.exists(b):
                sys.exit('GTK_LIB has no lib' + n + '.a')
            a = b
    elif gtk_lib and a.startswith('-l') and a[2:] in pack:
        a = gtk_lib + '/lib' + a[2:] + '.a'
    out.append(a)
open(sys.argv[2], 'w').write(' '.join(objs + out) + '\n')
PY
# Any --wrap options of the ordinary link (MiniBrowser's CMakeLists.txt)
# beyond _kernel_swi's, which is always there
WRAPS=$(sed -n '/^build bin\/MiniBrowser:/,/^$/p' "$B/build.ninja" | grep -o -- '-Wl,--wrap=[A-Za-z_0-9]*' | grep -v '=_kernel_swi$' | sort -u | tr '\n' ' ')
# the web task's own files, network and programs refused (0.0.0.366,
# wtf/StradaGuard.h); in CMakeLists.txt too, for a build.ninja made since
for w in open open64 unlink rename connect execve system; do
  case "$WRAPS" in *"--wrap=$w "*) ;; *) WRAPS="$WRAPS -Wl,--wrap=$w";; esac
done
# SOMLINK=1 (the default from 0.0.0.102): riscos-mesa's libraries aren't
# linked in. Each task loads them from !MesaLibs through SOManager at start
# (package/minibrowser/somlink): one copy of their code for every program
# using them, and about 20 MB less in the code area. The Mesa functions
# the browser calls become stubs (tools/gen-somlink.py), found by a first
# link that leaves them undefined; every libEGL function is stubbed too,
# for libepoxy's weak references. SOMLINK=0 links them in as before.
SOMLINK=${SOMLINK:-1}
MESA_U="-Wl,-u,eglGetProcAddress -Wl,-u,riscos_mesa_gpu"
SOM_OBJS=
if [ "$SOMLINK" = 1 ]; then
  SO=$MESA_DEVKIT/lib/shared
  SL=package/minibrowser/somlink
  [ -f "$SO/libEGL.so.1" ] || { echo "SOMLINK: no shared libraries in $SO (riscos-mesa 20.3.5-26 or later's devkit)" >&2; exit 1; }
  MESA_U=
  mkdir -p "$O/somlink"
  python3 - "$O/MiniBrowser.rsp" <<'PY2'
import sys, re
f = sys.argv[1]
# (WebKit's own lib/libGLESv2.a is ANGLE's, for WebGL: it stays)
mesa = re.compile(r'^(?!lib/libGLESv2\.a$)(?:.*/)?lib(EGL|OSMesa|MesaGPU|GLESv2|GLESv1_CM|GLU)\.a$|^-l(EGL|OSMesa|MesaGPU|GLESv2|GLESv1_CM|GLU)$')
a = open(f).read().split()
open(f, 'w').write(' '.join(x for x in a if not mesa.search(x)) + '\n')
PY2
  SCC="$TC/bin/arm-riscos-gnueabihf-gcc -O2 -mthumb -march=armv7-a -mfpu=neon -mfloat-abi=hard -std=gnu11 -Wall -I$SL -I$UNIXLIB_WEB/libunixlib/include"
  $SCC -c "$SL/somlink.c" -o "$O/somlink/somlink.o"
  $SCC -c "$SL/strada-mesalibs.c" -o "$O/somlink/strada-mesalibs.o"
  # What the link leaves undefined without Mesa (warnings, not errors)
  (cd "$B" && "$TC/bin/arm-riscos-gnueabihf-g++" -mthumb -mrestrict-it -O3 \
    -L"$UL_LIB" -L"$P/lib" "$P/lib/icudata-stub.o" \
    -Wl,--gc-sections -Wl,--wrap=_kernel_swi $WRAPS -Wl,-u,WebKitResourcesGResourceBundle_get_resource -Wl,-u,InspectorGResourceBundle_get_resource -Wl,-u,ModernMediaControlsGResourceBundle_get_resource \
    ${SPLIT_LDFLAGS:-} -Wl,--disable-new-dtags -Wl,--warn-unresolved-symbols \
    @"$O/MiniBrowser.rsp" "$O/somlink/somlink.o" "$O/somlink/strada-mesalibs.o" -o "$O/probe") > "$O/probe.log" 2>&1 || true
  [ -f "$O/probe" ] || { tail -20 "$O/probe.log" >&2; echo "SOMLINK: the first link failed" >&2; exit 1; }
  rm -f "$O/probe"
  { grep -o "undefined reference to \`[^']*'" "$O/probe.log" | sed "s/.*\`//; s/'$//" | grep -v '^somlink_' ;
    "$TC/bin/arm-riscos-gnueabihf-readelf" --dyn-syms -W "$SO/libEGL.so.1" | awk '$7!="UND" && $4=="FUNC" && $8 ~ /^egl/ {print $8}' | sed 's/@.*//' ; } | sort -u > "$O/somlink/stub-names"
  echo "SOMLINK: $(wc -l < "$O/somlink/stub-names") Mesa functions stubbed"
  python3 tools/gen-somlink.py "$SO" "$O/somlink" libEGL.so.1 libMesaGPU.so.1 libOSMesa.so.8 -- --names "$O/somlink/stub-names"
  $SCC -c "$O/somlink/somlink-exports.c" -o "$O/somlink/somlink-exports.o"
  $SCC -c "$O/somlink/somlink-stubs.S" -o "$O/somlink/somlink-stubs.o"
  SOM_OBJS="$O/somlink/somlink.o $O/somlink/strada-mesalibs.o $O/somlink/somlink-exports.o $O/somlink/somlink-stubs.o"
fi
# libpng's NEON routines only where unaligned NEON stores work (not the
# ARMX6): package/minibrowser/pngneon/png-neon.c
"$TC/bin/arm-riscos-gnueabihf-gcc" -O2 -mthumb -march=armv7-a -mfpu=neon -mfloat-abi=hard -std=gnu11 -Wall -I"$UNIXLIB_WEB/libunixlib/include" \
  -c package/minibrowser/pngneon/png-neon.c -o "$O/png-neon.o" || exit 1
SOM_OBJS="$SOM_OBJS $O/png-neon.o"
WRAPS="$WRAPS -Wl,-u,png_init_filter_functions_neon -Wl,-u,png_do_expand_palette_rgba8_neon -Wl,-u,png_do_expand_palette_rgb8_neon -Wl,--wrap=png_init_filter_functions_neon -Wl,--wrap=png_do_expand_palette_rgba8_neon -Wl,--wrap=png_do_expand_palette_rgb8_neon"
# The linker's own script, with the code's base settable and the data at
# a fixed address
"$TC/bin/arm-riscos-gnueabihf-ld" --verbose | sed -n '/^======/,/^======/p' | grep -v '^=====' > "$O/default.ld"
rm -f "$O"/MiniBrowser-0x*
for base in 0x40000000 0x50000000 0x62340000; do
  sed -e "s|SEGMENT_START(\"text-segment\", 0x8000)|SEGMENT_START(\"text-segment\", $base)|g" \
      -e "s|^  \. = DATA_SEGMENT_ALIGN (0x4, 0x4);|  . = $DATA;|" \
      -e 's|^  \. = DATA_SEGMENT_RELRO_END (0, \.);||' -e 's|^  \. = DATA_SEGMENT_END (\.);||' \
      "$O/default.ld" > "$O/split-$base.ld"
  grep -q "\. = $DATA;" "$O/split-$base.ld" || { echo "the linker's script has changed: see build/link-split.sh" >&2; exit 1; }
  # PGO=generate: libgcov too (riscos_webkit_process_main writes the counts)
  (cd "$B" && "$TC/bin/arm-riscos-gnueabihf-g++" -mthumb -mrestrict-it -O3 $([ "${PGO:-}" = generate ] && echo -fprofile-generate) \
    -L"$UL_LIB" -L"$P/lib" "$P/lib/icudata-stub.o" \
    -Wl,--gc-sections $MESA_U -Wl,--wrap=_kernel_swi $WRAPS -Wl,-u,WebKitResourcesGResourceBundle_get_resource -Wl,-u,InspectorGResourceBundle_get_resource -Wl,-u,ModernMediaControlsGResourceBundle_get_resource \
    ${SPLIT_LDFLAGS:-} -Wl,--disable-new-dtags -Wl,-T,"$O/split-$base.ld" @"$O/MiniBrowser.rsp" $SOM_OBJS -o "$O/MiniBrowser-$base") &
  # SPLIT_LDFLAGS: more linker options (the PGO training build needs
  # -Wl,--no-keep-memory -Wl,--reduce-memory-overheads to fit in 6 GB)
  # 2.52's links take about 2.5 GB each: one at a time unless SPLIT_JOBS=3
  [ "${SPLIT_JOBS:-1}" -gt 1 ] || wait $! || { echo "link at $base failed" >&2; exit 1; }
done
wait
for base in 0x40000000 0x50000000 0x62340000; do [ -f "$O/MiniBrowser-$base" ] || { echo "link at $base failed" >&2; exit 1; }; done
python3 tools/mksplit.py "$O/MiniBrowser-0x40000000" "$O/MiniBrowser-0x50000000" "$O/MiniBrowser-0x62340000" "$O/Code" "$O/Data"
ls -l "$O/Code" "$O/Data"
# How far the code area is from RISC OS 5's usual 128 MB limit (DALimit in the
# boot sequence). Only for the record: from 0.0.0.345 the loader lifts the
# limit while it makes the area.
python3 -c "
import struct,sys
n=struct.unpack('<9I',open(sys.argv[1],'rb').read(36))[4]
area=(4096+0x10000+n+0xfff)&~0xfff
print('code area: %d bytes, %.1f MB (no limit at 128: Starter and the loader lift DALimit for it)' % (area, area/1048576))" "$O/Code"
