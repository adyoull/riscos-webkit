#!/bin/sh -e
# Copyright (C) 2026 Andrew Youll. BSD-2-Clause: see LICENSE.
# The hybrid (mixed) Strada: the browser linked again with riscos-crossdev
# 1.11, so that GTK and the libraries under it come from !GTKLibs' shared
# libraries instead of being linked in (riscos-crossdev's docs/MIXED.md).
# UnixLib (riscos-unixlib-web 5.0.3.7-web7 or later), WebKit and
# everything else stay linked in. Nothing is compiled again: it takes the
# objects and libraries of the ordinary build (build/build-webkit.sh),
# and takes about a minute.
#   TC111    riscos-crossdev 1.11's toolchain (unpacked prebuilt tarball);
#            default /build/tc111/riscos-crossdev-toolchain-1.11-x86_64-linux
#   GTK_SO   the riscos-gtk devkit's shared libraries (RC18 or later:
#            sysroot/riscos-gtk/so); default under /build/gtk-rc18
# Output: $B/mixed/MiniBrowser (ELF, unstripped), packaged by
# MIXED=1 build/package-minibrowser.sh
#
# Why a shared-library build at all: on a Wimp task switch the slot is
# mapped out and in, and on RISC OS on Linux the program then takes a page
# fault on every page of its slot it touches. Code in a shared library is
# in SOManager's dynamic area, which stays where it is.
cd "$(dirname "$0")/.."
. build/env.sh
B=$WORK/webkit-jit-build${MEDIA:+-media}${WEBRTC:+-rtc}
TC111=${TC111:-/build/tc111/riscos-crossdev-toolchain-1.11-x86_64-linux}
GTK_SO=${GTK_SO:-/build/gtk-rc18/riscos-gtk-sdk-3.24.52-riscos1.0-rc18/sysroot/riscos-gtk/so}
[ -x "$TC111/bin/arm-riscos-gnueabihf-g++" ] || { echo "no riscos-crossdev 1.11 toolchain in $TC111" >&2; exit 1; }
[ -f "$GTK_SO/libgtk-3.so" ] || { echo "no riscos-gtk shared libraries in $GTK_SO" >&2; exit 1; }
[ -f "$B/build.ninja" ] || { echo "no build in $B (MEDIA and WEBRTC as for build-webkit.sh)" >&2; exit 1; }
grep -q __pthread_ticker_recheck "$UL_LIB/libunixlib.a" || { echo "riscos-unixlib-web isn't built" >&2; exit 1; }
O=$B/mixed
mkdir -p "$O"
# The libraries !GTKLibs holds: each must come from there and never be
# linked in as well (the program's copy would replace the shared one for
# every library, at a different version). libepoxy is the exception:
# !GTKLibs' has no EGL, which WebKit calls through it, so ours is linked
# in (and, being the program's, is the one GTK uses too).
PACK=$(cd "$GTK_SO" && ls lib*.so | sed 's/^lib//; s/\.so$//' | grep -v '^epoxy$' | tr '\n' ' ')
# The link line of the ordinary build, with those libraries by name
# (found in GTK_SO first) instead of by their .a files
python3 - "$B/build.ninja" "$P" "$O/MiniBrowser.rsp" $PACK <<'PY'
import sys, re
ninja, P, out, pack = sys.argv[1], sys.argv[2], sys.argv[3], set(sys.argv[4:])
objs = libs = None
lines = open(ninja).read().split('\n')
for i, l in enumerate(lines):
    if l.startswith('build bin/MiniBrowser:'):
        objs = re.sub(r' \|.*', '', l).split()[3:]
        for m in lines[i + 1:i + 40]:
            if m.strip().startswith('LINK_LIBRARIES ='):
                libs = m.split('=', 1)[1].split()
                break
        break
if not objs or not libs:
    sys.exit('link line of bin/MiniBrowser not found in ' + ninja)
res = list(objs)
for a in libs:
    if a.startswith(P + '/lib/lib') and a.endswith('.a'):
        n = a[len(P + '/lib/lib'):-2]
        if n == 'png':
            n = 'png16'
        if n in pack:
            a = '-l' + n
    elif a.endswith('/libm.a'):
        a = '-lm'
    elif a.endswith('/libstdc++.a'):
        a = '-lstdc++'
    elif a == '-Wl,--export-dynamic':
        continue
    res.append(a)
open(out, 'w').write(' '.join(res) + '\n')
PY
# -rdynamic makes the link dynamic (riscos-crossdev 1.11) but would also
# export every function of the program, and then --gc-sections could
# drop nothing: so no export of everything, only what the shared
# libraries on the line use (the linker sees to that) and Mesa's entry
# points, which libepoxy looks up by name.
cat > "$O/exports.list" <<'L'
{
  egl*; gl*; OSMesa*;
};
L
(cd "$B" && "$TC111/bin/arm-riscos-gnueabihf-g++" -mthumb -mrestrict-it -O3 \
  -rdynamic -Wl,--no-export-dynamic -Wl,--dynamic-list="$O/exports.list" \
  -Wl,-rpath-link="$TC111/arm-riscos-gnueabihf/lib/mixed-stubs" \
  -L"$UL_LIB" -L"$GTK_SO" -L"$P/lib" "$P/lib/icudata-stub.o" \
  -Wl,--gc-sections -Wl,-u,eglGetProcAddress -Wl,-u,riscos_mesa_gpu -Wl,--wrap=_kernel_swi -Wl,-u,WebKitResourcesGResourceBundle_get_resource -Wl,-u,InspectorGResourceBundle_get_resource \
  -Wl,--disable-new-dtags @"$O/MiniBrowser.rsp" -o "$O/MiniBrowser")
"$TC111/bin/arm-riscos-gnueabihf-size" "$O/MiniBrowser"
"$TC111/bin/arm-riscos-gnueabihf-readelf" -d "$O/MiniBrowser" | sed -n 's/.*NEEDED.*\[\(.*\)\]/\1/p' | tr '\n' ' '; echo
