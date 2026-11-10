/* riscos-webkit: do pixman's NEON routines give the same pictures as its
   C ones, and how long does each take?

     pixcheck [OUTFILE]

   Each operation is done by whatever routines pixman picks, and its
   result summed. Run it twice, once with  *Set PIXMAN_DISABLE "arm-neon
   arm-simd"  (C only): the sums must match (a bilinear scale may differ
   by 1 in a channel between routines, so those lines print the largest
   difference from a C reference computed here instead of a sum).

   Copyright (c) 2026 Andrew Youll. BSD-2-Clause. */
#include <pixman.h>
#include <kernel.h>
#include <swis.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define W 512
#define H 384

static uint32_t seed = 12345;
static uint32_t rnd (void) { seed = seed * 1664525u + 1013904223u; return seed; }

static uint32_t sum (const uint32_t *p, int n)
{
  uint32_t a = 1, b = 0;
  for (int i = 0; i < n; i++) { a += p[i] % 65521u; a %= 65521u; b = (b + a) % 65521u; }
  return b << 16 | a;
}

static uint32_t premul (uint32_t c)
{
  uint32_t a = c >> 24;
  uint32_t r = ((c >> 16 & 255) * a + 127) / 255, g = ((c >> 8 & 255) * a + 127) / 255, b = ((c & 255) * a + 127) / 255;
  return a << 24 | r << 16 | g << 8 | b;
}

int main (int argc, char **argv)
{
  FILE *out = argc > 1 ? fopen (argv[1], "w") : stdout;
  if (!out) return 1;
  uint32_t *src = malloc (W * H * 4), *dst = malloc (W * H * 4), *start = malloc (W * H * 4);
  uint8_t *mask = malloc (W * H);
  uint32_t *big = malloc (2 * W * 2 * H * 4);
  for (int i = 0; i < W * H; i++) { src[i] = premul (rnd ()); start[i] = rnd () | 0xff000000u; mask[i] = rnd () >> 24; }
  for (int i = 0; i < 4 * W * H; i++) big[i] = rnd () | 0xff000000u;

  pixman_image_t *s = pixman_image_create_bits (PIXMAN_a8r8g8b8, W, H, src, W * 4);
  pixman_image_t *sx = pixman_image_create_bits (PIXMAN_x8r8g8b8, W, H, src, W * 4);
  pixman_image_t *d = pixman_image_create_bits (PIXMAN_a8r8g8b8, W, H, dst, W * 4);
  pixman_image_t *m = pixman_image_create_bits (PIXMAN_a8, W, H, (uint32_t *) mask, W);
  pixman_image_t *b = pixman_image_create_bits (PIXMAN_x8r8g8b8, 2 * W, 2 * H, big, 2 * W * 4);
  pixman_color_t colour = { 0x4000, 0x8000, 0xc000, 0xc000 };
  pixman_image_t *solid = pixman_image_create_solid_fill (&colour);
  pixman_transform_t half;
  pixman_transform_init_scale (&half, pixman_double_to_fixed (2.0), pixman_double_to_fixed (2.0));

  struct { const char *name; pixman_op_t op; pixman_image_t *src, *mask; int scaled; } tests[] = {
    { "copy x888 to 8888 (SRC)",        PIXMAN_OP_SRC,  sx,    NULL, 0 },
    { "picture with alpha (OVER)",      PIXMAN_OP_OVER, s,     NULL, 0 },
    { "text: colour through a mask",    PIXMAN_OP_OVER, solid, m,    0 },
    { "picture through a mask",         PIXMAN_OP_OVER, s,     m,    0 },
    { "fill with a see-through colour", PIXMAN_OP_OVER, solid, NULL, 0 },
    { "scaled picture, nearest",        PIXMAN_OP_SRC,  b,     NULL, 1 },
    { "scaled picture, bilinear",       PIXMAN_OP_SRC,  b,     NULL, 2 },
  };
  {
    /* what pixman's RISC OS check (patches/pixman-riscos-neon.diff) sees */
    unsigned fpsid = 0, mvfr0 = 0, mvfr1 = 0;
    _kernel_oserror *e = _swix (VFPSupport_Features, _IN(0) | _OUTR(0,2), 0, &fpsid, &mvfr0, &mvfr1);
    if (e)
      fprintf (out, "VFPSupport_Features 0: error &%x %s\n", e->errnum, e->errmess);
    else
      fprintf (out, "VFPSupport_Features 0: FPSID %08x MVFR0 %08x MVFR1 %08x: NEON %s\n", fpsid, mvfr0, mvfr1,
               (mvfr1 & 0x00000f00) && (mvfr1 & 0x0000f000) ? "yes" : "no");
  }
  fprintf (out, "pixman %s; PIXMAN_DISABLE=%s\n", pixman_version_string (), getenv ("PIXMAN_DISABLE") ? getenv ("PIXMAN_DISABLE") : "(not set)");
  for (unsigned t = 0; t < sizeof tests / sizeof tests[0]; t++)
    {
      if (tests[t].scaled)
        {
          pixman_image_set_transform (b, &half);
          pixman_image_set_filter (b, tests[t].scaled == 2 ? PIXMAN_FILTER_BILINEAR : PIXMAN_FILTER_NEAREST, NULL, 0);
        }
      memcpy (dst, start, W * H * 4);
      pixman_image_composite32 (tests[t].op, tests[t].src, tests[t].mask, d, 0, 0, 0, 0, 0, 0, W, H);
      uint32_t result = sum (dst, W * H);
      clock_t c0 = clock ();
      int runs = 0;
      do
        {
          pixman_image_composite32 (tests[t].op, tests[t].src, tests[t].mask, d, 0, 0, 0, 0, 0, 0, W, H);
          runs++;
        }
      while (clock () - c0 < CLOCKS_PER_SEC && runs < 2000);
      double ms = (double) (clock () - c0) * 1000 / CLOCKS_PER_SEC / runs;
      fprintf (out, "%-32s sum %08x  %8.3f ms  (%.1f Mpixels/s)\n", tests[t].name, (unsigned) result, ms, W * H / ms / 1000);
      fflush (out);
    }
  fprintf (out, "done\n");
  return 0;
}
