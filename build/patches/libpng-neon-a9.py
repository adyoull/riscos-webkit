#!/usr/bin/env python3
# Copyright (C) 2026 Andrew Youll. BSD-2-Clause: see LICENSE.
# Strada (0.0.0.268): libpng 1.6.37's NEON intrinsics made safe on a CPU
# that checks alignment (the ARMX6's Cortex-A9 runs with it on: an ARM
# word or NEON 32-bit element access at an address that isn't a multiple
# of 4 traps, and UnixLib can't redo a NEON one: Strada 0.0.0.262 crashed
# in png_read_filter_row_sub3_neon loading BBC News).
#
# A row starts one byte after its filter byte, so rows are rarely word
# aligned. What touched them with 32-bit elements:
#   - sub3/avg3/paeth3: vst1_lane_u32 of each pixel (a 3-byte stride);
#   - sub4/avg4/paeth4: vld4_u32 and vst4_lane_u32;
#   - palette expansion (RGBA): vst1q_u32 to the output row.
# Each becomes byte-element NEON (vld1q_u8 / vst1q_u8, no alignment
# needed) with a register shuffle, or a 4-byte memcpy, which libpng built
# with -mno-unaligned-access compiles to byte stores. Same results, NEON
# kept everywhere (the Pi too).
#
#   libpng-neon-a9.py <libpng source dir>
import sys, re

d = sys.argv[1]

def patch(path, edits):
    s = open(path).read()
    for old, new, count in edits:
        n = s.count(old)
        if n != count:
            sys.exit("libpng-neon-a9: %s: %r found %d times, expected %d" % (path, old[:60], n, count))
        s = s.replace(old, new)
    open(path, "w").write(s)

helpers = '''
/* Strada (riscos): row accesses with no alignment requirement
 * (build/patches/libpng-neon-a9.py) */
#include <string.h>

/* the low 4 bytes of v to p (any alignment) */
static inline void
png_st32_any(png_bytep p, uint8x8_t v)
{
   png_uint_32 t = vget_lane_u32(vreinterpret_u32_u8(v), 0);
   memcpy(p, &t, 4);
}

/* vld4_u32(p)'s lane 0s: val[k] holds bytes 4k..4k+3 in its low half */
static inline uint8x8x4_t
png_ld4x32_any(png_const_bytep p)
{
   uint8x16_t q = vld1q_u8(p);
   uint8x8_t lo = vget_low_u8(q), hi = vget_high_u8(q);
   uint8x8x4_t r;
   r.val[0] = lo;
   r.val[1] = vext_u8(lo, lo, 4);
   r.val[2] = hi;
   r.val[3] = vext_u8(hi, hi, 4);
   return r;
}

/* vst4_lane_u32(p, v, 0): the low 4 bytes of each of v's four, in order */
static inline void
png_st4x32_any(png_bytep p, uint8x8x4_t v)
{
   uint32x2_t a = vzip_u32(vreinterpret_u32_u8(v.val[0]), vreinterpret_u32_u8(v.val[1])).val[0];
   uint32x2_t b = vzip_u32(vreinterpret_u32_u8(v.val[2]), vreinterpret_u32_u8(v.val[3])).val[0];
   vst1q_u8(p, vreinterpretq_u8_u32(vcombine_u32(a, b)));
}
'''

f = d + "/arm/filter_neon_intrinsics.c"
s = open(f).read()
anchor = "#define png_ldr(type,pointer)\\\n   (temp_pointer = png_ptr(type,pointer), *temp_pointer)\n"
if s.count(anchor) != 1:
    sys.exit("libpng-neon-a9: png_ldr's definition not found")
s = s.replace(anchor, anchor + helpers)
# 3-byte pixels: 12 stores (sub3, avg3, paeth3: 4 each)
s, n = re.subn(r"vst1_lane_u32\(png_ptr\(uint32_t,rp\), png_ldr\(uint32x2_t,&vdest\.val\[(\d)\]\), 0\);",
               r"png_st32_any(rp, vdest.val[\1]);", s)
if n != 12:
    sys.exit("libpng-neon-a9: %d vst1_lane_u32 stores, expected 12" % n)
open(f, "w").write(s)

patch(f, [
    # sub4
    ('''      uint32x2x4_t vtmp = vld4_u32(png_ptr(uint32_t,rp));
      uint8x8x4_t *vrpt = png_ptr(uint8x8x4_t,&vtmp);
      uint8x8x4_t vrp = *vrpt;
''', '''      uint8x8x4_t vrp = png_ld4x32_any(rp);
''', 1),
    # avg4, paeth4
    ('''      vtmp = vld4_u32(png_ptr(uint32_t,rp));
      vrpt = png_ptr(uint8x8x4_t,&vtmp);
      vrp = *vrpt;
      vtmp = vld4_u32(png_ptrc(uint32_t,pp));
      vppt = png_ptr(uint8x8x4_t,&vtmp);
      vpp = *vppt;
''', '''      vrp = png_ld4x32_any(rp);
      vpp = png_ld4x32_any(pp);
      (void)vtmp; (void)vrpt; (void)vppt;
''', 2),
    # all three *4 stores
    ('''      vdest_val = png_ldr(uint32x2x4_t, &vdest);
      vst4_lane_u32(png_ptr(uint32_t,rp), vdest_val, 0);
''', '''      png_st4x32_any(rp, vdest);
      (void)vdest_val; (void)temp_pointer;
''', 3),
])
# nothing 32-bit left on rp/pp
s = open(f).read()
for bad in ("vld4_u32(png_", "vst4_lane_u32(png_", "vst1_lane_u32(png_"):
    if bad in s:
        sys.exit("libpng-neon-a9: %s still in %s" % (bad, f))

patch(d + "/arm/palette_neon_intrinsics.c", [
    ("      vst1q_u32((void *)dp, cur);\n",
     "      vst1q_u8(dp, vreinterpretq_u8_u32(cur)); /* Strada: any alignment */\n", 1),
])
print("libpng-neon-a9: patched")
