#!/bin/sh -e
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
[ -f "$B/build.ninja" ] || { echo "no build in $B (MEDIA and WEBRTC as for build-webkit.sh)" >&2; exit 1; }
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
    -Wl,--gc-sections -Wl,-u,eglGetProcAddress -Wl,-u,riscos_mesa_gpu -Wl,--wrap=_kernel_swi $WRAPS -Wl,-u,WebKitResourcesGResourceBundle_get_resource \
    ${SPLIT_LDFLAGS:-} -Wl,--disable-new-dtags -Wl,-T,"$O/split-$base.ld" @"$O/MiniBrowser.rsp" -o "$O/MiniBrowser-$base") &
  # SPLIT_LDFLAGS: more linker options (the PGO training build needs
  # -Wl,--no-keep-memory -Wl,--reduce-memory-overheads to fit in 6 GB)
  # 2.52's links take about 2.5 GB each: one at a time unless SPLIT_JOBS=3
  [ "${SPLIT_JOBS:-1}" -gt 1 ] || wait $! || { echo "link at $base failed" >&2; exit 1; }
done
wait
for base in 0x40000000 0x50000000 0x62340000; do [ -f "$O/MiniBrowser-$base" ] || { echo "link at $base failed" >&2; exit 1; }; done
python3 tools/mksplit.py "$O/MiniBrowser-0x40000000" "$O/MiniBrowser-0x50000000" "$O/MiniBrowser-0x62340000" "$O/Code" "$O/Data"
ls -l "$O/Code" "$O/Data"
