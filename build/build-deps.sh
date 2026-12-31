#!/bin/sh -e
# Copyright (C) 2026 Andrew Youll. BSD-2-Clause: see LICENSE.
# The libraries WebKitGTK needs that the riscos-gtk SDK doesn't have,
# built static for RISC OS into the merged sysroot ($SYSROOT, prefix
# /riscos-gtk).  Each is compiled with riscos-unixlib-web's headers.
#
#   build/build-deps.sh [name ...]   (default: all, in order)
#
# Needs build/build-icu.sh first (HarfBuzz's ICU part, libpsl use ICU).
cd "$(dirname "$0")/.."
. build/env.sh
J=${JOBS:-$(nproc)}
D=$WORK/deps
mkdir -p "$D"
export PKG_CONFIG=$HERE/tools/arm-riscos-gnueabihf-pkg-config

# -fmacro-prefix-map: no build paths in the programs (assert's __FILE__)
CPPFLAGS_RO="-isystem $UL_INC -I$P/include -fmacro-prefix-map=$D=deps"
LDFLAGS_RO="-static -L$UL_LIB -L$P/lib"
HOSTARGS="--host=arm-riscos-gnueabihf --build=x86_64-pc-linux-gnu --prefix=$PREFIX --enable-static --disable-shared"

tarball () { echo "$DEPS" | awk -v n="$1" '$2 ~ "^"n"_" {print $2}'; }

# Unpack $1 (the tarball's name stem, as in sources.conf) into $D; print
# the directory.
unpack () {
  f=$(tarball "$1")
  [ -n "$f" ] || { echo "no tarball for $1" >&2; exit 1; }
  top=$(tar tf "$DL/$f" | head -1 | cut -d/ -f1)
  rm -rf "$D/$top"
  tar xf "$DL/$f" -C "$D"
  if [ -f "patches/$1-riscos.diff" ]; then
    patch -d "$D/$top" -p1 < "patches/$1-riscos.diff" >&2
  fi
  echo "$D/$top"
}

autotools () {   # dir, configure args...
  dir=$1; shift
  (cd "$dir" &&
   CC=arm-riscos-gnueabihf-gcc CXX=arm-riscos-gnueabihf-g++ \
   AR=arm-riscos-gnueabihf-ar RANLIB=arm-riscos-gnueabihf-ranlib \
   CFLAGS="$RO_CFLAGS" CXXFLAGS="$RO_CFLAGS" CPPFLAGS="$CPPFLAGS_RO" \
   LDFLAGS="$LDFLAGS_RO" \
   ./configure $HOSTARGS "$@" > configure.out 2>&1 || { tail -30 configure.out; exit 1; }
   make -j$J > make.out 2>&1 || { grep -E "error|Error" make.out | head -30; exit 1; }
   make install DESTDIR="$SYSROOT" > install.out 2>&1 || { tail -20 install.out; exit 1; })
}

cross_file () {
  q () { printf "'%s'" "$1"; }
  args=$(for f in $RO_CFLAGS $CPPFLAGS_RO; do printf "'%s', " "$f"; done)
  largs=$(for f in $LDFLAGS_RO; do printf "'%s', " "$f"; done)
  cat > "$WORK/meson-cross-$(basename "$SYSROOT").txt" <<EOT
[binaries]
c = $(q "$HERE/tools/arm-riscos-gnueabihf-gcc")
cpp = $(q "$HERE/tools/arm-riscos-gnueabihf-g++")
ar = $(q "$TC/bin/arm-riscos-gnueabihf-ar")
strip = $(q "$TC/bin/arm-riscos-gnueabihf-strip")
pkg-config = $(q "$HERE/tools/arm-riscos-gnueabihf-pkg-config")

[properties]
pkg_config_libdir = $(q "$PKG_CONFIG_LIBDIR")
sys_root = $(q "$SYSROOT")
needs_exe_wrapper = true

[built-in options]
c_args = [${args%, }]
cpp_args = [${args%, }]
c_link_args = [${largs%, }]
cpp_link_args = [${largs%, }]
default_library = 'static'
prefer_static = true

[host_machine]
system = 'riscos'
cpu_family = 'arm'
cpu = 'cortex-a8'
endian = 'little'
EOT
}

meson_build () {   # dir, meson options...
  dir=$1; shift
  [ -f "$WORK/meson-cross-$(basename "$SYSROOT").txt" ] || cross_file
  (cd "$dir" &&
   meson setup _build --cross-file "$WORK/meson-cross-$(basename "$SYSROOT").txt" --prefix=$PREFIX \
     --buildtype=release "$@" > meson.out 2>&1 || { tail -40 meson.out; exit 1; }
   ninja -C _build -j$J > ninja.out 2>&1 || { grep -E "error|FAILED" ninja.out | head -30; exit 1; }
   DESTDIR="$SYSROOT" ninja -C _build install > install.out 2>&1 || { tail -20 install.out; exit 1; })
}

cmake_build () {   # dir, cmake options...
  dir=$1; shift
  (cd "$dir" &&
   cmake -G Ninja -S . -B _build \
     -DCMAKE_TOOLCHAIN_FILE="$RCD_DIR/cmake/riscos.cmake" -DRISCOS_TOOLCHAIN="$TC" \
     -DRISCOS_DEVKIT="$P" -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=$PREFIX \
     -DCMAKE_C_FLAGS="$CPPFLAGS_RO" -DCMAKE_CXX_FLAGS="$CPPFLAGS_RO" \
     -DCMAKE_EXE_LINKER_FLAGS="$LDFLAGS_RO" "$@" > cmake.out 2>&1 || { tail -40 cmake.out; exit 1; }
   ninja -C _build -j$J > ninja.out 2>&1 || { grep -E "error|FAILED" ninja.out | head -30; exit 1; }
   DESTDIR="$SYSROOT" ninja -C _build install > install.out 2>&1 || { tail -20 install.out; exit 1; })
}

b_libxml2 () {
  d=$(unpack libxml2)
  autotools "$d" --without-python --without-lzma --without-iconv --with-zlib \
    --without-http --without-ftp --without-debug
}

b_sqlite3 () {
  d=$(unpack sqlite3)
  # The full source tree: its amalgamation is made with the host's tclsh.
  autotools "$d" --disable-tcl --disable-readline --disable-editline \
    --enable-threadsafe --disable-load-extension TCLSH_CMD=tclsh
}

b_gtk () {
  # GTK and GDK from the riscos-gtk devkit $GTK_SDK (3.24.52-23 and later:
  # the function keys with Shift/Ctrl and Print, links dragged out saved as
  # URI files, Ctrl-U, the NEON copy to the screen, the Wimp message
  # filter) into the merged sysroot, which may have been made from an
  # older one (rc11: GTK 3.24.41). Only GTK and GDK: everything under them
  # is the same version in both, and ours are built for NEON or patched
  # (pixman, libjpeg, libpng, zlib-ng, HarfBuzz with ICU, libwebp). The old
  # files are kept with .old.
  S=$GTK_SDK/sysroot/riscos-gtk
  [ -f "$S/lib/libgtk-3.a" ] || { echo "no riscos-gtk devkit in $GTK_SDK" >&2; exit 1; }
  for f in libgtk-3.a libgdk-3.a libgailutil-3.a; do
    [ -f "$P/lib/$f.old" ] || cp "$P/lib/$f" "$P/lib/$f.old"
    cp "$S/lib/$f" "$P/lib/$f"
  done
  for d in gtk-3.0 gail-3.0; do
    [ -d "$P/include/$d.old" ] || cp -a "$P/include/$d" "$P/include/$d.old"
    rm -rf "$P/include/$d"; cp -a "$S/include/$d" "$P/include/$d"
  done
  for f in gtk+-3.0 gdk-3.0 gail-3.0 gdk-riscos-3.0 gtk+-riscos-3.0 gtk+-unix-print-3.0; do
    [ -f "$S/lib/pkgconfig/$f.pc" ] && sed "s|^prefix=.*|prefix=$PREFIX|" "$S/lib/pkgconfig/$f.pc" > "$P/lib/pkgconfig/$f.pc"
  done
  grep -q "^Version: 3.24.52" "$P/lib/pkgconfig/gtk+-3.0.pc" || { echo "gtk: the .pc files weren't replaced" >&2; exit 1; }
}

b_libwebp () {
  d=$(unpack libwebp)
  # With its NEON routines (decoding, upsampling, loop filter: plain C
  # before, seen in a Pi 4 profile of www.bbc.co.uk, which serves WebP):
  # -mfpu=neon makes libwebp assume NEON (dsp/dsp.h: __ARM_NEON__), as the
  # other picture libraries here; every machine Strada runs on has it.
  RO_CFLAGS="$RO_CFLAGS -mfpu=neon" autotools "$d" --enable-libwebpdemux --enable-libwebpmux \
    --disable-gl --disable-sdl --disable-png --disable-jpeg --disable-tiff \
    --disable-gif --disable-wic --enable-neon --disable-neon-rtcd
  arm-riscos-gnueabihf-nm "$P/lib/libwebp.a" | grep -q "_NEON\|Neon" \
    || { echo "libwebp: no NEON routines in the library" >&2; exit 1; }
}

b_libgpg_error () {
  d=$(unpack libgpg-error)
  # configure names RISC OS's lock header after the host's last part.
  "$HERE/tools/gen-gpgrt-lock-obj.sh" "$UL_INC" > "$d/src/syscfg/lock-obj-pub.gnueabihf.h"
  autotools "$d" --disable-nls --disable-doc --disable-tests --disable-languages
}

b_libgcrypt () {
  d=$(unpack libgcrypt20)
  # gpg-error-config for the sysroot's libgpg-error (libgcrypt's configure
  # would otherwise look in /riscos-gtk on the build machine).
  cat > "$WORK/gpg-error-config" <<EOW
#!/bin/sh
case "\$1" in --version) set -- --modversion;; esac
exec "$P/bin/gpgrt-config" --libdir="$P/lib" gpg-error "\$@"
EOW
  chmod +x "$WORK/gpg-error-config"
  autotools "$d" --disable-doc \
    --disable-asm --disable-jent-support --disable-padlock-support \
    --disable-drng-support --disable-neon-support --disable-arm-crypto-support \
    GPGRT_CONFIG=no GPG_ERROR_CONFIG="$WORK/gpg-error-config"
}

b_libtasn1 () {
  d=$(unpack libtasn1-6)
  autotools "$d" --disable-doc --disable-valgrind-tests
}

b_harfbuzz () {
  # HarfBuzz 8.3.0, the SDK's version, again with FreeType and ICU: the
  # SDK's is built without either, and WebKit's font code needs hb-ft
  # (hb_ft_face_create_cached...) and libharfbuzz-icu.  Ours replaces the
  # SDK's libharfbuzz.a in the merged sysroot only (a superset: the SDK's
  # has no GLib or other optional parts either); the SDK itself is untouched.
  d=$(unpack harfbuzz)
  meson_build "$d" -Dicu=enabled -Dfreetype=enabled -Dglib=disabled \
    -Dgobject=disabled -Dcairo=disabled -Dtests=disabled -Ddocs=disabled \
    -Dintrospection=disabled -Dutilities=disabled -Dbenchmark=disabled
  # meson_build installed everything; keep the SDK's other headers and
  # .pc files as they were, and replace only the libraries and our .pc's.
  sed "s|^prefix=.*|prefix=$PREFIX|" "$d/_build/meson-private/harfbuzz.pc" \
    > "$P/lib/pkgconfig/harfbuzz.pc"
  sed "s|^prefix=.*|prefix=$PREFIX|" "$d/_build/meson-private/harfbuzz-icu.pc" \
    > "$P/lib/pkgconfig/harfbuzz-icu.pc"
}

b_nghttp2 () {
  d=$(unpack nghttp2)
  # The orig tarball is a git snapshot: CMake, not configure.
  cmake_build "$d" -DENABLE_LIB_ONLY=ON -DENABLE_SHARED_LIB=OFF \
    -DENABLE_STATIC_LIB=ON -DBUILD_TESTING=OFF -DENABLE_DOC=OFF
}

b_libpsl () {
  d=$(unpack libpsl)
  ps=$(unpack publicsuffix)
  # The list's name is built into the library: just its leaf name.
  cp "$ps/public_suffix_list.dat" "$d/list/public_suffix_list.dat"
  sed -i 's/bytes(psl_input_file, \*\*codecs)/bytes(os.path.basename(psl_input_file), **codecs)/' \
    "$d/src/psl-make-dafsa"
  grep -q 'basename(psl_input_file)' "$d/src/psl-make-dafsa"
  meson_build "$d" -Druntime=libicu -Dbuiltin=true -Ddocs=false
}

b_mesa () {
  # riscos-mesa's EGL and OpenGL ES 2.0 (software, OSMesa): WebKitGTK
  # always uses EGL (USE_EGL), through libepoxy.  Headers, libraries and
  # .pc files into the sysroot; not its zlib (the SDK has one).
  [ -f "$MESA_DEVKIT/lib/libEGL.a" ] || { echo "no riscos-mesa devkit in $MESA_DEVKIT" >&2; exit 1; }
  for h in EGL KHR GLES GLES2 GL; do cp -r "$MESA_DEVKIT/include/$h" "$P/include/"; done
  for l in EGL OSMesa GLESv2 GLESv1_CM GLU; do cp "$MESA_DEVKIT/lib/lib$l.a" "$P/lib/"; done
  # The GPU library (riscos-mesa 20.3.5-20 and later): Mesa 26's driver
  # for a Pi 4's GPU on native RISC OS, which RISC3D reaches through
  # V3DRender. Linking it doesn't choose the GPU: RISC3D does.
  [ -f "$MESA_DEVKIT/lib/libMesaGPU.a" ] || { echo "$MESA_DEVKIT has no libMesaGPU.a: riscos-mesa 20.3.5-20 or later is needed" >&2; exit 1; }
  cp "$MESA_DEVKIT/lib/libMesaGPU.a" "$P/lib/"
  for pc in egl gl glesv2 glesv1_cm glu osmesa; do
    sed "s|^prefix=.*|prefix=$PREFIX|" "$MESA_DEVKIT/lib/pkgconfig/$pc.pc" > "$P/lib/pkgconfig/$pc.pc"
  done
  cp "$MESA_DEVKIT/LICENCES.txt" "$P/share/LICENCES-riscos-mesa.txt" 2>/dev/null || true
}

b_libepoxy () {
  # libepoxy again, as the SDK's but with EGL (WebKit includes
  # <epoxy/egl.h>).  patches/libepoxy-riscos.diff is riscos-gtk's: every
  # GL and EGL function comes from riscos-mesa's eglGetProcAddress (a weak
  # reference), as there's no dynamic loading.
  d=$(unpack libepoxy)
  meson_build "$d" -Ddocs=false -Dglx=no -Degl=yes -Dx11=false -Dtests=false
}

b_libsoup () {
  d=$(unpack libsoup3)
  # patches/libsoup3-riscos.diff: a stream reset, or a connection lost, while
  # a body is being read over HTTP/2: the reader is told (it waited for ever).
  meson_build "$d" -Dtests=false -Ddocs=disabled -Dintrospection=disabled \
    -Dvapi=disabled -Dgssapi=disabled -Dntlm=disabled -Dbrotli=enabled \
    -Dtls_check=false -Dsysprof=disabled -Dautobahn=disabled \
    -Dpkcs11_tests=disabled
}

b_pixman () {
  # pixman again, as the SDK's (0.42.2) but with its ARMv6 and NEON
  # assembler routines: the SDK's has none, and every fill, blend, scale
  # and copy cairo draws goes through pixman. patches/pixman-riscos-neon.diff
  # tells it whether the processor has NEON (pixman only knows how to ask
  # Linux, Android and iOS). Replaces the SDK's libpixman-1.a in the merged
  # sysroot (its copy is kept as libpixman-1.a.sdk).
  d=$(unpack pixman)
  (cd "$d" && patch -p1 -s < "$HERE/patches/pixman-riscos-neon.diff")
  # and gradients without 64-bit integer <-> double conversions per pixel
  # (libgcc calls on ARMv7: __fixdfdi, __floatdisf; ~10% of the web task
  # drawing the GPU test page on a Pi 4). The same pixels (2000 random
  # gradients compared on the host) and pixman's tests pass.
  (cd "$d" && patch -p1 -s < "$HERE/patches/pixman-riscos-gradient.diff")
  [ -f "$P/lib/libpixman-1.a.sdk" ] || cp "$P/lib/libpixman-1.a" "$P/lib/libpixman-1.a.sdk"
  autotools "$d" --disable-gtk --disable-libpng --disable-openmp \
    --enable-arm-simd --enable-arm-neon --disable-arm-iwmmxt --disable-arm-a64-neon
  arm-riscos-gnueabihf-nm "$P/lib/libpixman-1.a" | grep -q pixman_composite_over_8888_8888_asm_neon \
    || { echo "pixman: no NEON routines in the library" >&2; exit 1; }
}

b_libjpeg_turbo () {
  # libjpeg-turbo again, as the SDK's (2.1.5) but with its NEON routines
  # (the SDK's is built without SIMD). Arm 32-bit code asks Linux's
  # /proc/cpuinfo for NEON; -mfpu=neon in the flags makes it assume NEON
  # instead (jsimd.c: __ARM_NEON__), which every machine the browser runs
  # on has. Replaces the SDK's libjpeg.a (kept as libjpeg.a.sdk).
  d=$(unpack libjpeg-turbo)
  [ -f "$P/lib/libjpeg.a.sdk" ] || cp "$P/lib/libjpeg.a" "$P/lib/libjpeg.a.sdk"
  cmake_build "$d" -DENABLE_SHARED=OFF -DENABLE_STATIC=ON -DWITH_TURBOJPEG=OFF \
    -DWITH_SIMD=ON -DREQUIRE_SIMD=ON -DWITH_JPEG8=OFF -DCMAKE_SYSTEM_PROCESSOR=arm \
    -DCMAKE_C_FLAGS="$CPPFLAGS_RO -mfpu=neon" -DCMAKE_ASM_FLAGS="-mfpu=neon"
  arm-riscos-gnueabihf-nm "$P/lib/libjpeg.a" | grep -qi neon \
    || { echo "libjpeg-turbo: no NEON routines in the library" >&2; exit 1; }
}

b_libpng () {
  # libpng again, as the SDK's (1.6.37) but with its NEON row filters and
  # palette expansion (the SDK's has PNG_ARM_NEON_OPT 0). "on": always
  # used, with no check of the processor (libpng's own check reads
  # Linux's /proc/cpuinfo). Replaces the SDK's libpng16.a (kept as .sdk).
  d=$(unpack libpng1.6)
  [ -f "$P/lib/libpng16.a.sdk" ] || cp "$P/lib/libpng16.a" "$P/lib/libpng16.a.sdk"
  # Strada 0.0.0.268: its NEON code made safe where alignment is checked
  # (the ARMX6), and built -mno-unaligned-access (build/patches/libpng-neon-a9.py)
  python3 build/patches/libpng-neon-a9.py "$d" || exit 1
  RO_CFLAGS="$RO_CFLAGS -mfpu=neon -mno-unaligned-access" autotools "$d" --enable-arm-neon=on --enable-hardware-optimizations=yes
  arm-riscos-gnueabihf-nm "$P/lib/libpng16.a" 2>/dev/null | grep -q png_read_filter_row_paeth4_neon \
    || { echo "libpng: no NEON routines in the library" >&2; exit 1; }
}

b_zlib_ng () {
  # zlib-ng in zlib-compatible mode in place of the SDK's zlib 1.3.1: the
  # same libz.a, zlib.h and functions, with NEON for inflate's copying,
  # Adler-32 and the deflate hash (the SDK's zlib is plain C). Every
  # compressed page and every PNG is unpacked by it. No run-time check of
  # the processor (zlib-ng's is for Linux): built for NEON outright.
  # Replaces libz.a (kept as libz.a.sdk) and zlib.h/zconf.h (kept as *.sdk).
  d=$WORK/deps/zlib-ng
  rm -rf "$d"; cp -a "$DL/git/zlib-ng" "$d"; rm -rf "$d/.git"
  for f in lib/libz.a include/zlib.h include/zconf.h; do
    [ -f "$P/$f.sdk" ] || cp "$P/$f" "$P/$f.sdk"
  done
  cmake_build "$d" -DZLIB_COMPAT=ON -DBUILD_SHARED_LIBS=OFF -DZLIB_ENABLE_TESTS=OFF \
    -DZLIBNG_ENABLE_TESTS=OFF -DWITH_GTEST=OFF -DWITH_RUNTIME_CPU_DETECTION=OFF \
    -DWITH_NEON=ON -DWITH_ARMV6=ON -DWITH_ACLE=OFF -DCMAKE_SYSTEM_PROCESSOR=armv7 \
    -DCMAKE_C_FLAGS="$CPPFLAGS_RO -mfpu=neon"
  arm-riscos-gnueabihf-nm "$P/lib/libz.a" | grep -q "neon" \
    || { echo "zlib-ng: no NEON routines in the library" >&2; exit 1; }
}

b_brotli () {
  # Brotli 1.1.0 (static): WOFF2 fonts are Brotli-compressed (woff2 below),
  # and libsoup takes "br" content encoding with it too.
  d=$WORK/deps/brotli
  rm -rf "$d"; cp -a "$DL/git/brotli" "$d"; rm -rf "$d/.git"
  cmake_build "$d" -DBUILD_SHARED_LIBS=OFF -DBROTLI_DISABLE_TESTS=ON -DBROTLI_BUNDLED_MODE=OFF
  [ -f "$P/lib/libbrotlidec.a" ] || { echo "brotli: no libbrotlidec.a" >&2; exit 1; }
}

b_woff2 () {
  # WOFF2 1.0.2 (static, decoder for WebKit's USE_WOFF2): most web fonts
  # are served as WOFF2 (Google Fonts, icon fonts).
  d=$WORK/deps/woff2
  rm -rf "$d"; cp -a "$DL/git/woff2" "$d"; rm -rf "$d/.git"
  # 1.0.2's output.h uses uint8_t without <cstdint> (GCC 13 and later)
  sed -i 's|#include <string>|#include <cstdint>\n#include <string>|' "$d/include/woff2/output.h"
  # Strada 0.0.0.267: ComputeULongSum read font tables as uint32_t through a
  # cast, and Store16 wrote uint16_t, at addresses that aren't aligned. The
  # ARMX6 (Cortex-A9) runs with alignment checking on, so each trapped and
  # UnixLib redid it a byte at a time: 50,407 + 1,231 times loading BBC
  # News. Built -mno-unaligned-access (GCC then doesn't merge byte loads
  # into word loads either; fonts only, no measurable cost on the Pi).
  # port.h takes every ARMv7 to allow unaligned word loads: only with
  # __ARM_FEATURE_UNALIGNED now (off with -mno-unaligned-access), so the
  # byte-by-byte paths of ComputeULongSum and Store16 are used.
  sed -i 's|(defined(__ARM_ARCH) \&\& (__ARM_ARCH == 7))|(defined(__ARM_ARCH) \&\& (__ARM_ARCH == 7) \&\& defined(__ARM_FEATURE_UNALIGNED))|' "$d/src/port.h"
  grep -q '__ARM_FEATURE_UNALIGNED' "$d/src/port.h" || { echo "woff2: port.h patch failed" >&2; exit 1; }
  cmake_build "$d" -DBUILD_SHARED_LIBS=OFF -DNOISY_LOGGING=OFF -DCANONICAL_PREFIXES=ON \
    -DCMAKE_C_FLAGS="$CPPFLAGS_RO -mno-unaligned-access" -DCMAKE_CXX_FLAGS="$CPPFLAGS_RO -mno-unaligned-access" \
    -DBROTLIDEC_INCLUDE_DIRS="$P/include" -DBROTLIDEC_LIBRARIES="$P/lib/libbrotlidec.a;$P/lib/libbrotlicommon.a" \
    -DBROTLIENC_INCLUDE_DIRS="$P/include" -DBROTLIENC_LIBRARIES="$P/lib/libbrotlienc.a;$P/lib/libbrotlicommon.a"
  [ -f "$P/lib/libwoff2dec.a" ] || { echo "woff2: no libwoff2dec.a" >&2; exit 1; }
}

ALL="libxml2 sqlite3 libwebp libgpg_error libgcrypt libtasn1 harfbuzz nghttp2 libpsl brotli libsoup mesa libepoxy pixman libjpeg_turbo libpng zlib_ng woff2"
for n in ${*:-$ALL}; do
  echo "== $n"
  "b_$n"
done
echo "deps installed in $P"
