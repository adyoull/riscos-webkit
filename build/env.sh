# Settings shared by the build scripts (sourced).
#   RCD_DIR      riscos-crossdev checkout with its toolchain installed
#                (toolchain/env); default /build/crossdev
#   UNIXLIB_WEB  riscos-unixlib-web checkout, built (make lib); default
#                /build/riscos-unixlib-web.  Its headers come first and its
#                libunixlib.a is linked: never the toolchain's.
#   SYSROOT      where ICU etc. are installed; default build/sysroot
#   WORK         build trees; default build/work
HERE=$(cd "$(dirname "$0")/.." && pwd)
RCD_DIR=${RCD_DIR:-/build/crossdev}
UNIXLIB_WEB=${UNIXLIB_WEB:-/build/riscos-unixlib-web}
SYSROOT=${SYSROOT:-$HERE/build/sysroot}
WORK=${WORK:-$HERE/build/work}
DL=${DL:-$HERE/build/dl}
TC=$RCD_DIR/toolchain/env
PATH=$TC/bin:$PATH
UL_INC=$UNIXLIB_WEB/libunixlib/include
UL_LIB=$UNIXLIB_WEB/build/work/build/.libs
[ -f "$UL_LIB/libunixlib.a" ] || { echo "no $UL_LIB/libunixlib.a: run make lib in $UNIXLIB_WEB" >&2; exit 1; }
grep -q __unixlib_commit_range "$UL_INC/unixlib/local.h" || { echo "$UNIXLIB_WEB is not riscos-unixlib-web (web2 or later)" >&2; exit 1; }
RO_CFLAGS="-O2 -mfpu=vfpv3 -mfloat-abi=hard -fstack-clash-protection"
. "$HERE/build/sources.conf"
export PATH
