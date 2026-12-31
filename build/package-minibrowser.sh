#!/bin/sh -e
# Copyright (C) 2026 Andrew Youll. BSD-2-Clause: see LICENSE.
# !Strada: WebKitGTK's MiniBrowser as a RISC OS application (a web browser),
# for testing the engine on the Pi.
#
#   build/package-minibrowser.sh [version]   (default: package/minibrowser/VERSION)
#
# Makes build/out/!Strada and build/out/Strada-<version>.zip
# (RISC OS file types kept). Needs build/build-webkit.sh first.
#
# One program is all of WebKit's processes (riscos_webkit_process_main):
# the WebKitWebProcess and WebKitNetworkProcess Obey files run it as the
# web and network processes, each a Wimp task of its own. As
# riscos-gtk-package, with riscos-gtk's fonts, theme, icons and settings
# from the SDK, but with riscos-unixlib-web's elf2aif (the toolchain's
# can't convert a program this big) and its PThreadTicker.
cd "$(dirname "$0")/.."
. build/env.sh
HERE=$(pwd)
# The build number, w.x.y.z (package/minibrowser/VERSION; the last number
# goes up by one for each build handed out), shown in !Help and the Info box
VERSION=${1:-$(cat package/minibrowser/VERSION)}
# The JIT build (build-webkit.sh), or with JIT=0 the interpreter-only one.
if [ "${JIT:-1}" = 1 ]; then B=$WORK/webkit-jit-build; else B=$WORK/webkit-build; fi
# MEDIA=1: the build with <video>/<audio> by reelcore (build-webkit.sh)
if [ "${MEDIA:-0}" = 1 ]; then B=$B-media; REEL_DEVKIT=${REEL_DEVKIT:-$WORK/ffmpeg-devkit}; fi
# WEBRTC=1 (with MEDIA=1): the build with WebRTC by libdatachannel
if [ "${WEBRTC:-0}" = 1 ]; then B=$B-rtc; fi
if [ "${NEON:-0}" = 1 ]; then B=$B-neon; fi
if [ "${WASM:-0}" = 1 ]; then B=$B-wasm; fi
# BUILD_DIR: another build folder (link-split.sh's too); SHOWN_WEBKIT_VERSION: the
# WebKitGTK version !Help and the Info box give, if not the sources' one
[ -n "${BUILD_DIR:-}" ] && B=$BUILD_DIR
D=$GTK_SDK/share/riscos-gtk
ELF2AIF=$UNIXLIB_WEB/tools/elf2aif/elf2aif
PTHTICKER=$UNIXLIB_WEB/build/work/build/pthticker
OUT=$HERE/build/out
A=$OUT/!Strada

[ -f "$B/bin/MiniBrowser" ] || { echo "run build/build-webkit.sh first" >&2; exit 1; }
# The user agent style sheets are made with the cross compiler's
# preprocessor (tools/arm-riscos-gnueabihf-g++, which needs TC). Without it
# make-css-file-arrays.pl writes empty sheets and says nothing: pages then
# show the text of <style> and <script> and nothing is a block (0.0.0.204).
UAS=$B/WebCore/DerivedSources/UserAgentStyleSheetsData.cpp
if grep -q 'std::array<const char, 0> htmlUserAgentStyleSheet' "$UAS"; then
  echo "$UAS has empty style sheets: remove it and build again with TC exported (build/env.sh)" >&2; exit 1
fi
[ -x "$ELF2AIF" ] || make -C "$UNIXLIB_WEB/tools/elf2aif" >/dev/null
[ -f "$PTHTICKER" ] || { echo "no PThreadTicker in $UNIXLIB_WEB (build riscos-unixlib-web)" >&2; exit 1; }

rm -rf "$A"
mkdir -p "$A/fonts" "$A/share/themes/RISCOS" "$A/share/glib-2.0/schemas" "$A/Test" "$A/Licences"

T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
if [ "${SPLIT:-0}" = 1 ]; then
  # SPLIT=1: the split image (build/link-split.sh). Code is the program's
  # code, which the loader (package/minibrowser/split: MiniBrowser) puts
  # in a dynamic area once for all three tasks; Data is what each task
  # has in its slot.
  [ -f "$B/split/Code" ] || { echo "run build/link-split.sh first" >&2; exit 1; }
  [ "$B/split/Code" -nt "$B/bin/MiniBrowser" ] || { echo "$B/split/Code is older than the build: run build/link-split.sh" >&2; exit 1; }
  # (not for PGO=generate: the profile's .gcda names are build paths)
  if [ "${PGO:-}" != generate ] && strings "$B/split/Code" | grep -q -e "$HERE" -e /build/riscos-; then
    echo "build paths in the program" >&2; exit 1
  fi
  cp "$B/split/Code" "$A/Code,ffd"
  cp "$B/split/Data" "$A/Data,ffd"
  L=package/minibrowser/split
  "$TC/bin/arm-riscos-gnueabihf-gcc" -O2 -marm -mfloat-abi=soft -mfpu=vfp -ffreestanding -fno-builtin -nostdlib -fno-pic -Wall -Wextra -Werror ${LOADER_CFLAGS:-} -c "$L/loader.c" -o "$T/loader.o"
  "$TC/bin/arm-riscos-gnueabihf-as" -o "$T/head.o" "$L/head.s"
  "$TC/bin/arm-riscos-gnueabihf-ld" -T "$L/loader.ld" -o "$T/loader.elf" "$T/head.o" "$T/loader.o"
  "$TC/bin/arm-riscos-gnueabihf-objcopy" -O binary -j .text "$T/loader.elf" "$A/MiniBrowser,ff8"
  [ -s "$A/MiniBrowser,ff8" ] || { echo "the split image's loader wasn't made: no package" >&2; exit 1; }
  # In the slot: the loader's 64K, the data (Data's header: where it
  # loads, +16, and its size in memory, +24)
  size=$(python3 -c "import struct,sys; w=struct.unpack('<10I',open(sys.argv[1],'rb').read(40)); print(w[4]+w[6]-0x8000)" "$A/Data,ffd")
  MIXEDRUN='|'
elif [ "${MIXED:-0}" = 1 ]; then
  # MIXED=1: the hybrid build (build/link-mixed.sh). The program stays an
  # ELF file, which !SharedLibs runs (SOManager and ld-riscos/so/2), with
  # GTK and the libraries under it from !GTKLibs.
  TC111=${TC111:-/build/tc111/riscos-crossdev-toolchain-1.11-x86_64-linux}
  [ -f "$B/mixed/MiniBrowser" ] || { echo "run build/link-mixed.sh first" >&2; exit 1; }
  [ "$B/mixed/MiniBrowser" -nt "$B/bin/MiniBrowser" ] || { echo "$B/mixed/MiniBrowser is older than the build: run build/link-mixed.sh" >&2; exit 1; }
  "$TC111/bin/arm-riscos-gnueabihf-strip" -o "$A/MiniBrowser,e1f" "$B/mixed/MiniBrowser"
  if strings "$A/MiniBrowser,e1f" | grep -q -e "$HERE" -e /build/riscos-; then
    echo "build paths in the program" >&2; exit 1
  fi
  # Its size in memory: the end of its last loadable part, less &8000
  size=$("$TC111/bin/arm-riscos-gnueabihf-readelf" -lW "$A/MiniBrowser,e1f" | python3 -c "import sys; print(max(int(f[2],16)+int(f[5],16) for f in (l.split() for l in sys.stdin) if f and f[0]=='LOAD')-0x8000)")
  MIXEDRUN=
else
# The program: stripped, Absolute (AIF)
"$TC/bin/arm-riscos-gnueabihf-strip" -o "$T/MiniBrowser" "$B/bin/MiniBrowser"
if strings "$T/MiniBrowser" | grep -q -e "$HERE" -e /build/riscos-; then
  echo "build paths in the program" >&2; exit 1
fi
# The program is Image (an AIF, typed Data so it isn't run by mistake);
# MiniBrowser is a small loader that reads it to &8000 and enters it
# (package/minibrowser/loader/loader.s: RISC OS on Linux's NativeSupport
# 0.21+ would otherwise patch the program's read-only data at start-up).
"$ELF2AIF" -e "$T/MiniBrowser" "$A/Image,ffd" > /dev/null
L=package/minibrowser/loader
"$TC/bin/arm-riscos-gnueabihf-as" -o "$T/loader.o" "$L/loader.s"
"$TC/bin/arm-riscos-gnueabihf-ld" -Ttext=0x8000 -o "$T/loader.elf" "$T/loader.o"
"$TC/bin/arm-riscos-gnueabihf-objcopy" -O binary "$T/loader.elf" "$A/MiniBrowser,ff8"
# The program's size: its read-only and read-write parts and its
# zero-initialised data, from the AIF header (+&14, +&18, +&20)
size=$(python3 -c "import struct,sys; w=struct.unpack('<9I',open(sys.argv[1],'rb').read(36)); print(w[5]+w[6]+w[8])" "$A/Image,ffd")
MIXEDRUN='|'
fi
# The program and 4 MB (the main stack, 1 MB of it mapped up front, and
# UnixLib's own): the C heap is a dynamic area of its own (MiniBrowser
# Heap, __dynamic_da_name in main.c), so the slot doesn't hold it
slot=$(( (size + 4 * 1024 * 1024 + 1023) / 1024 ))

# The application's own files (@SLOT@, @VERSION@, @WEBKIT_VERSION@ filled
# in; lines starting @MIXED@ are for the hybrid build only)
for f in package/minibrowser/app/*; do
  sed -e "s/@SLOT@/$slot/g" -e "s/@VERSION@/$VERSION/g" -e "s/@WEBKIT_VERSION@/${SHOWN_WEBKIT_VERSION:-$WEBKIT_VERSION}/g" \
      -e "$([ -n "$MIXEDRUN" ] && echo '/^@MIXED@/d' || echo 's/^@MIXED@//')" \
      "$f" > "$A/$(basename "$f")"
done
# Strada's icons (!strada, sm!strada: the Filer shows an application's icon
# by its directory's name), from package/minibrowser/icon/strada-1024.png:
# a road ("strada", in Spanish "estrada") running through a globe, the web
python3 package/minibrowser/icon/mksprites.py "$A"
cp package/minibrowser/Test/* "$A/Test/"
for f in "$A"/Test/*; do mv "$f" "$f,faf"; done
mv "$A/Test/style.css,faf" "$A/Test/style.css,f79"
mv "$A/Test/tests.js,faf" "$A/Test/tests.js,f81"
# the home page (it links to ../Guide)
mkdir -p "$A/Home"
cp package/minibrowser/Home/index.html "$A/Home/index.html,faf"
cp package/minibrowser/Home/Licence "$A/Home/Licence,fff"
# The User Guide (docs/guide): opened by the toolbar menu's "User guide"
if [ -f docs/guide/index.html ]; then
  mkdir -p "$A/Guide/images"
  sed "s/@VERSION@/$VERSION/g" docs/guide/index.html > "$A/Guide/index.html,faf"
  for f in docs/guide/images/*.png; do [ -f "$f" ] && cp "$f" "$A/Guide/images/$(basename "$f"),b60"; done
fi
cp "$PTHTICKER" "$A/PThrTicker,ffa"
# ARMEABISupport 1.08 (GCCSDK), for computers with none or an older one
cp module/armeabisupport/ARMEABISupport,ffa "$A/ARMEABISupport,ffa"
cp licences/ARMEABISupport "$A/Licences/ARMEABISupport,fff"
# StradaIPC (module/stradaipc): the video overlay's frames and waking
bash module/stradaipc/build.sh "$WORK/stradaipc" >/dev/null
cp "$WORK/stradaipc/StradaIPC,ffa" "$A/StradaIPC,ffa"
# HWVideoIPU 0.03 (riscos-reelhwaccel 0.2.58): the ARMX6's VPU interrupt
cp module/hwvideoipu/HWVideoIPU,ffa "$A/HWVideoIPU,ffa"
# ICU's data, which the program loads into a dynamic area its tasks share
cp "$P/share/icudt${ICU_VERSION%%.*}l.dat" "$A/ICUData,ffd"

# riscos-gtk's run-time files, as riscos-gtk-package gives them
# With the emoji font, DejaVu Sans's black-and-white emoji are unmapped so
# Noto Color Emoji draws them (tools/strip-emoji-cmap.py says why).
EMOJI_FONT=${EMOJI_FONT-/usr/share/fonts/truetype/noto/NotoColorEmoji.ttf}
for f in DejaVuSans.ttf DejaVuSans-Bold.ttf DejaVuSans-Oblique.ttf; do
  if [ -n "$EMOJI_FONT" ]; then
    python3 tools/strip-emoji-cmap.py "$WORK/webkit/webkitgtk-$WEBKIT_VERSION/Source/JavaScriptCore/ucd/emoji-data.txt" "$D/fonts/$f" "$A/fonts/$f" >/dev/null ||
      { echo "strip-emoji-cmap.py failed (python3 -m pip install fonttools)" >&2; exit 1; }
  else cp "$D/fonts/$f" "$A/fonts/"; fi
done
cp "$D/fonts/Licence,fff" "$A/fonts/"
# Emoji: Noto Color Emoji (SIL OFL 1.1; colour bitmaps that FreeType reads
# with its PNG support). Without it, emoji such as U+274C and U+2714 U+FE0F
# (wasm-feature-detect's marks) were drawn as missing-glyph boxes, since
# DejaVu Sans has no emoji. From the build machine's fonts-noto-color-emoji;
# EMOJI_FONT= (empty) leaves it out.
if [ -n "$EMOJI_FONT" ]; then
  [ -f "$EMOJI_FONT" ] || { echo "no $EMOJI_FONT (apt install fonts-noto-color-emoji, or EMOJI_FONT= to leave it out)" >&2; exit 1; }
  cp "$EMOJI_FONT" "$A/fonts/NotoColorEmoji.ttf"
  cp package/minibrowser/fonts/NotoColorEmoji-Licence "$A/Licences/Emoji,fff"
fi
"$D/mkfontsconf.sh" "/<Strada\$Dir>/fonts" "/<Wimp\$ScrapDir>/Strada/fontcache" |
  if [ -n "$EMOJI_FONT" ]; then
    sed 's|^  <config>|  <alias><family>emoji</family><prefer><family>Noto Color Emoji</family></prefer></alias>\
  <config>|'
  else cat; fi > "$A/fonts/fonts.conf"
cp -r "$D/theme/gtk-3.0" "$A/share/themes/RISCOS/"
cp -r "$D/icons" "$D/mime" "$A/share/"
# Strada's logo, for its about: pages (main.c, riscosAboutLogo)
mkdir -p "$A/share/strada"
cp package/minibrowser/branding/strada-logo-page.png "$A/share/strada/logo.png"
cp "$D/schemas/gschemas.compiled" "$A/share/glib-2.0/schemas/"
# '@' can't be in a RISC OS file name: the theme's @2 (double-size)
# pictures can't be unpacked there, and GTK only uses them at scale 2
find "$A/share" -name '*@*' -type f -delete

# Licences
S=$WORK/webkit/webkitgtk-$WEBKIT_VERSION/Source
cp "$S/WebCore/LICENSE-LGPL-2.1" "$A/Licences/WebKitLGPL,fff"
cp "$S/WebCore/LICENSE-APPLE" "$A/Licences/WebKitBSD,fff"
cp licences/ICU "$A/Licences/ICU,fff"
cp licences/ANGLE "$A/Licences/ANGLE,fff"
cp "$D/licences/LGPL-2.1.txt" "$A/Licences/GTK-LGPL,fff"
cp "$WORK/rtc/mbedtls/LICENSE" "$A/Licences/MbedTLS,fff"
[ -f "$MESA_DEVKIT/LICENCES.txt" ] && cp "$MESA_DEVKIT/LICENCES.txt" "$A/Licences/Mesa,fff"
cat > "$A/Licences/ReadMe,fff" <<EOT
Strada $VERSION for RISC OS: what's in it, and its licences
===========================================================

WebKitGTK ${SHOWN_WEBKIT_VERSION:-$WEBKIT_VERSION} (WebKit, WebCore, JavaScriptCore, MiniBrowser):
  LGPL 2.1 (WebKitLGPL) and BSD (WebKitBSD), as each file says.
GTK 3, GLib, pango, cairo, pixman, gdk-pixbuf, ATK, HarfBuzz, fontconfig,
  FreeType, libepoxy (riscos-gtk): LGPL 2.1 (GTK-LGPL) or MIT/FreeType
  licences.
ICU $ICU_VERSION: the Unicode licence (ICU).
libsoup 3 (LGPL 2.1), libxml2 (MIT), SQLite (public domain), libwebp
  (BSD), libgcrypt and libgpg-error (LGPL 2.1), libtasn1 (LGPL 2.1),
  nghttp2 (MIT), libpsl (MIT).
riscos-mesa (EGL, OpenGL ES, OSMesa, the GPU library): not included; it's
  loaded from !MesaLibs (MIT; Mesa's licences come with it) by somlink
  (BSD 2-clause, Andrew Youll) through GCCSDK's SOManager module.
UnixLib (riscos-unixlib-web): the UnixLib licences.
The ARMEABISupport module: GCCSDK's, MIT (ARMEABISupport).
Mbed TLS (https connections): Apache 2.0 (MbedTLS).
DejaVu Sans (fonts): the DejaVu/Bitstream Vera licence (fonts.Licence).
Noto Color Emoji (fonts): SIL Open Font License 1.1 (Emoji).

The LGPL libraries are linked statically. The source, with the scripts to
build and relink it, is at https://github.com/adyoull/riscos-webkit
EOT
if [ "${MEDIA:-0}" = 1 ]; then
  mkdir -p "$A/Licences/Media"
  for f in "$REEL_DEVKIT"/Licences/*,fff; do
    case $(basename "$f") in SDL2,fff|PThreadTicker,fff|DejaVu,fff) ;; *) cp "$f" "$A/Licences/Media/" ;; esac
  done
  cat >> "$A/Licences/ReadMe,fff" <<EOT

Video and sound (riscos-ffmpeg's reelcore, FFmpeg, x264, LAME, dav1d, Opus,
  Ogg, Vorbis, the VideoCore and HEVC decoders): see Licences.Media. Some
  of these are GPL (GPLv2): x264, and ReelHWAccel, which drives the video
  hardware and is under version 2 only. So Strada as a whole is under the
  GPL version 2 (Mbed TLS then under its GPL option). The source is at
  https://github.com/adyoull/riscos-webkit
EOT
fi

if [ "${WEBRTC:-0}" = 1 ]; then
  R=$WORK/rtc
  mkdir -p "$A/Licences/WebRTC"
  cp "$R/libdatachannel/LICENSE" "$A/Licences/WebRTC/libdatachnl,fff"
  cp "$R/libdatachannel/deps/libjuice/LICENSE" "$A/Licences/WebRTC/libjuice,fff"
  cp "$R/libdatachannel/deps/usrsctp/LICENSE.md" "$A/Licences/WebRTC/usrsctp,fff"
  cp "$R/libdatachannel/deps/libsrtp/LICENSE" "$A/Licences/WebRTC/libSRTP,fff"
  cp "$R/libdatachannel/deps/plog/LICENSE" "$A/Licences/WebRTC/plog,fff"
  cp "$R/mbedtls/LICENSE" "$A/Licences/WebRTC/MbedTLS,fff"
  cat >> "$A/Licences/ReadMe,fff" <<EOT

WebRTC (RTCPeerConnection, data channels, calls): libdatachannel and libjuice
  (MPL 2.0), usrsctp and libSRTP (BSD), plog (MIT), Mbed TLS (Apache 2.0):
  see Licences.WebRTC. libdatachannel's and libjuice's files changed for
  RISC OS are in riscos-webkit's patches/libdatachannel-riscos.diff; their
  source, as the MPL 2.0 asks, is at https://github.com/adyoull/riscos-webkit
  Calls' pictures are encoded by x264 (GPL 2) and decoded by FFmpeg, as in
  Licences.Media.
EOT
fi

rm -f "$OUT/Strada-$VERSION.zip"
python3 "$RCD_DIR/package/rozip.py" "$OUT/Strada-$VERSION.zip" -C "$OUT" "!Strada"
ls -l "$OUT/Strada-$VERSION.zip"
echo "WimpSlot ${slot}K for each of the three tasks"
