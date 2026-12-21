/* Strada: libpng's NEON routines only where the processor lets them write
   to any byte address. libpng 1.6.37's NEON row filters and palette
   expansion store 32-bit lanes (vst1.32 {dN[0]}) to rows at odd addresses
   (a row starts after its filter byte). The ARMX6 (Cortex-A9) runs with
   alignment checking on: UnixLib fixes up ordinary loads and stores, but a
   NEON store faults ("abort on data transfer" in
   png_read_filter_row_sub3_neon: BBC's front page, 19 Dec 2026). Until
   0.0.0.267 libpng's C code was used where the CPU has no LPAE; from
   0.0.0.268 the NEON code itself is made safe (build/patches/
   libpng-neon-a9.py) and used everywhere. Strada$PNGNeon off: C.

   Linked with --wrap (build/link-split.sh).
   Copyright (c) 2026 Andrew Youll. BSD-2-Clause.  */
#include <stdlib.h>
#include <strings.h>


struct png_struct_def;
struct png_row_info_struct;

static int
png_neon_ok (void)
{
  static int ok = -1;
  if (ok < 0)
    {
      const char *v = getenv ("Strada$PNGNeon");
      if (!v)
	v = getenv ("MiniBrowser$PNGNeon"); /* the older name */
      if (v && !strcasecmp (v, "on"))
	ok = 1;
      else if (v && !strcasecmp (v, "off"))
	ok = 0;
      else
	ok = 1; /* 0.0.0.268: libpng's NEON code is alignment-safe now
		   (build/patches/libpng-neon-a9.py), so the A9 uses it too */
    }
  return ok;
}

void __real_png_init_filter_functions_neon (struct png_struct_def *, unsigned int);
int __real_png_do_expand_palette_rgba8_neon (struct png_struct_def *, struct png_row_info_struct *, const unsigned char *, unsigned char **, unsigned char **);
int __real_png_do_expand_palette_rgb8_neon (struct png_struct_def *, struct png_row_info_struct *, const unsigned char *, unsigned char **, unsigned char **);

/* Not set up: the C filters libpng already put in place stay.  */
void
__wrap_png_init_filter_functions_neon (struct png_struct_def *pp, unsigned int bpp)
{
  if (png_neon_ok ())
    __real_png_init_filter_functions_neon (pp, bpp);
}

/* 0 pixels done: libpng's C loop does the whole row.  */
int
__wrap_png_do_expand_palette_rgba8_neon (struct png_struct_def *p, struct png_row_info_struct *r, const unsigned char *row, unsigned char **ssp, unsigned char **ddp)
{
  return png_neon_ok () ? __real_png_do_expand_palette_rgba8_neon (p, r, row, ssp, ddp) : 0;
}

int
__wrap_png_do_expand_palette_rgb8_neon (struct png_struct_def *p, struct png_row_info_struct *r, const unsigned char *row, unsigned char **ssp, unsigned char **ddp)
{
  return png_neon_ok () ? __real_png_do_expand_palette_rgb8_neon (p, r, row, ssp, ddp) : 0;
}
