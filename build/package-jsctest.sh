#!/bin/sh -e
# Copyright (C) 2026 Andrew Youll. BSD-2-Clause: see LICENSE.
# JSCTest.zip for the Pi: jsc (from build/build-jsc.sh), the tests, the
# Obey files and the ReadMe.  -> out/JSCTest.zip
cd "$(dirname "$0")/.."
. build/env.sh
[ -f "$WORK/jsc,ff8" ] || { echo "run build/build-jsc.sh first" >&2; exit 1; }
O=out/JSCTest
rm -rf out; mkdir -p "$O/Tests"
cp "$WORK/jsc,ff8" "$O/"
for f in tests/riscos/js/*; do cp "$f" "$O/Tests/$(basename "$f"),fff"; done
cp tests/riscos/obey/*,feb "$O/"
cp tests/riscos/ReadMe "$O/ReadMe,fff"
# Licences: JavaScriptCore and WTF (LGPL 2 / BSD, see the source), ICU.
SRC=$WORK/webkit/webkitgtk-$WEBKIT_VERSION
cp "$SRC/Source/JavaScriptCore/COPYING.LIB" "$O/LicenceJSC,fff"
cp licences/ICU "$O/LicenceICU,fff"
python3 "$UNIXLIB_WEB/tools/mkrozip.py" out/JSCTest.zip "$O"
ls -l out/JSCTest.zip
