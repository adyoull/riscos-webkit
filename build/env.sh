# Copyright (C) 2026 Andrew Youll. BSD-2-Clause: see LICENSE.
# Settings shared by the build scripts (sourced).
#   RCD_DIR      riscos-crossdev checkout with its toolchain installed
#                (toolchain/env); default /build/crossdev
#   UNIXLIB_WEB  riscos-unixlib-web checkout, built (make lib); default
#                /build/riscos-unixlib-web.  Its headers come first and its
#                libunixlib.a is linked: never the toolchain's.
#   GTK_SDK      riscos-gtk SDK (unpacked release tarball); default
#                /build/gtksdk/riscos-gtk-sdk-3.24.41-riscos1.0-rc11
#   MESA_DEVKIT  riscos-mesa devkit (EGL, OpenGL ES 2.0, OSMesa); default
#                /build/mesadevkit21/riscos-mesa-devkit-20.3.5-21
#   SYSROOT      merged sysroot: the GTK SDK's libraries plus ICU and the
#                other libraries WebKit needs, all under PREFIX
#                (/riscos-gtk, as the SDK's .pc files say); default
#                build/sysroot
#   WORK         build trees; default build/work
HERE=$(cd "$(dirname "$0")/.." && pwd)
RCD_DIR=${RCD_DIR:-/build/crossdev}
UNIXLIB_WEB=${UNIXLIB_WEB:-/build/riscos-unixlib-web}
MESA_DEVKIT=${MESA_DEVKIT:-/build/mesadevkit29/riscos-mesa-devkit-20.3.5-29}
# (from 0.0.0.31: the devkit riscos-gtk made for Strada, GTK/dist/gtklibs-3.24.52-23;
#  was rc11, /build/gtksdk/riscos-gtk-sdk-3.24.41-riscos1.0-rc11)
GTK_SDK=${GTK_SDK:-/build/gtk-31/riscos-gtk-sdk-3.24.52-31}
SYSROOT=${SYSROOT:-$HERE/build/sysroot}
PREFIX=/riscos-gtk
P=$SYSROOT$PREFIX
export PKG_CONFIG_SYSROOT_DIR=$SYSROOT
export PKG_CONFIG_LIBDIR=$P/lib/pkgconfig:$P/share/pkgconfig
unset PKG_CONFIG_PATH
WORK=${WORK:-$HERE/build/work}
DL=${DL:-$HERE/build/dl}
# GCC16=1: riscos-crossdev's optional GCC 16.2 toolchain (needed by
# WebKit 2.46 and later), with a sysroot of its own (C++ libraries must be
# built by the compiler that links them). UnixLib-web is still built with
# GCC 10 and linked as it is (crossdev: same C ABI; UnixLib's sources
# aren't GCC 16-safe yet).
if [ "${GCC16:-0}" = 1 ]; then
  TC=${TC16:-/build/tc16/riscos-crossdev-toolchain-gcc16-1.13-test1-x86_64-linux}
  SYSROOT=${SYSROOT16:-$HERE/build/sysroot16}
  P=$SYSROOT$PREFIX
  export PKG_CONFIG_SYSROOT_DIR=$SYSROOT
  export PKG_CONFIG_LIBDIR=$P/lib/pkgconfig:$P/share/pkgconfig
else
  TC=$RCD_DIR/toolchain/env
fi
PATH=$HERE/tools:$TC/bin:$PATH
export TC
UL_INC=$UNIXLIB_WEB/libunixlib/include
UL_LIB=$UNIXLIB_WEB/build/work/build/.libs
[ -f "$UL_LIB/libunixlib.a" ] || { echo "no $UL_LIB/libunixlib.a: run make lib in $UNIXLIB_WEB" >&2; exit 1; }
grep -q __unixlib_commit_range "$UL_INC/unixlib/local.h" || { echo "$UNIXLIB_WEB is not riscos-unixlib-web (web2 or later)" >&2; exit 1; }
RO_CFLAGS="-O2 -mfpu=vfpv3 -mfloat-abi=hard -fstack-clash-protection"
. "$HERE/build/sources.conf"
export PATH

# The GTK SDK's libraries, copied into the merged sysroot once.
if [ ! -f "$P/lib/libgtk-3.a" ]; then
  [ -f "$GTK_SDK/sysroot/riscos-gtk/lib/libgtk-3.a" ] || { echo "no riscos-gtk SDK in $GTK_SDK" >&2; exit 1; }
  mkdir -p "$SYSROOT"
  cp -a "$GTK_SDK/sysroot/riscos-gtk" "$SYSROOT/"
fi
# GLib's build-time tools (glib-mkenums, glib-genmarshal,
# glib-compile-resources...) run on the build machine: the host's, which
# must be GLib 2.80 like the SDK's (Ubuntu 24.04: libglib2.0-dev-bin).
for t in glib-mkenums glib-genmarshal glib-compile-resources glib-compile-schemas gdbus-codegen; do
  if [ ! -e "$P/bin/$t" ] && command -v $t >/dev/null; then
    mkdir -p "$P/bin"; ln -sf "$(command -v $t)" "$P/bin/$t"
  fi
done
