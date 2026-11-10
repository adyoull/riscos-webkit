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
[ -f "$B/build.ninja" ] || { echo "no build in $B (MEDIA and WEBRTC as for build-webkit.sh)" >&2; exit 1; }
O=$B/split
mkdir -p "$O"
# The data's address in the slot: &8000 to here is the loader's
DATA=0x18000
python3 - "$B/build.ninja" "$O/MiniBrowser.rsp" <<'PY'
import sys, re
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
open(sys.argv[2], 'w').write(' '.join(objs + libs) + '\n')
PY
# The linker's own script, with the code's base settable and the data at
# a fixed address
"$TC/bin/arm-riscos-gnueabihf-ld" --verbose | sed -n '/^======/,/^======/p' | grep -v '^=====' > "$O/default.ld"
for base in 0x40000000 0x50000000 0x62340000; do
  sed -e "s|SEGMENT_START(\"text-segment\", 0x8000)|SEGMENT_START(\"text-segment\", $base)|g" \
      -e "s|^  \. = DATA_SEGMENT_ALIGN (0x4, 0x4);|  . = $DATA;|" \
      -e 's|^  \. = DATA_SEGMENT_RELRO_END (0, \.);||' -e 's|^  \. = DATA_SEGMENT_END (\.);||' \
      "$O/default.ld" > "$O/split-$base.ld"
  grep -q "\. = $DATA;" "$O/split-$base.ld" || { echo "the linker's script has changed: see build/link-split.sh" >&2; exit 1; }
  (cd "$B" && "$TC/bin/arm-riscos-gnueabihf-g++" -mthumb -mrestrict-it -O3 \
    -L"$UL_LIB" -L"$P/lib" "$P/lib/icudata-stub.o" \
    -Wl,--gc-sections -Wl,-u,eglGetProcAddress -Wl,-u,WebKitResourcesGResourceBundle_get_resource \
    -Wl,--disable-new-dtags -Wl,-T,"$O/split-$base.ld" @"$O/MiniBrowser.rsp" -o "$O/MiniBrowser-$base") &
done
wait
for base in 0x40000000 0x50000000 0x62340000; do [ -f "$O/MiniBrowser-$base" ] || { echo "link at $base failed" >&2; exit 1; }; done
python3 tools/mksplit.py "$O/MiniBrowser-0x40000000" "$O/MiniBrowser-0x50000000" "$O/MiniBrowser-0x62340000" "$O/Code" "$O/Data"
ls -l "$O/Code" "$O/Data"
