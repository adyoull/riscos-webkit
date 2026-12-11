/* mmclean: remove "UnixLib mmap" areas left behind by riscos-unixlib-web
   programs that ended without UnixLib's exit (killed, or crashed in a way
   the exit code couldn't run). Only areas named exactly "UnixLib mmap" or
   "UnixLib mmap N" (programs without __dynamic_da_name) are touched, and
   only with the argument "remove"; without it they're listed.

   Run it only when no such program is running: a live one's area has the
   same name. The steps are W36's (sys/mman-pmp.c, __pmp_mmap_exit): every
   page mapped out (OS_DynamicArea 22, page -1), every physical page given
   back (21, page -1), the pool shrunk to nothing (23), then the area
   removed (1). Removing a PMP that still has pages doesn't give them back
   on RISC OS on Linux.  */

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <swis.h>

#ifndef OS_DynamicArea
#define OS_DynamicArea 0x66
#endif

/* Our own heap and mmap areas are named "MMClean ...", never touched.  */
const char * const __dynamic_da_name = "MMClean Heap";

static int
ours_to_clean (const char *n)
{
  if (!n || strncmp (n, "UnixLib mmap", 12))
    return 0;
  if (n[12] == '\0')
    return 1;
  if (n[12] != ' ')
    return 0;
  for (const char *p = n + 13; *p; p++)
    if (*p < '0' || *p > '9')
      return 0;
  return n[13] != '\0';
}

static void
one (int area, int mapped_pages, int pool)
{
  unsigned e[3];
  int unmapped = 0, given = 0;
  for (int i = 0; i < mapped_pages; i++)
    {
      e[0] = i; e[1] = (unsigned) -1; e[2] = 0;
      if (!_swix (OS_DynamicArea, _INR (0, 3), 22, area, e, 1))
	unmapped++;
    }
  for (int i = 0; i < pool; i++)
    {
      e[0] = i; e[1] = (unsigned) -1; e[2] = 0;
      if (!_swix (OS_DynamicArea, _INR (0, 3), 21, area, e, 1))
	given++;
    }
  _kernel_oserror *r = NULL, *d = NULL;
  if (pool)
    r = _swix (OS_DynamicArea, _INR (0, 2), 23, area, -pool);
  d = _swix (OS_DynamicArea, _INR (0, 1), 1, area);
  printf ("  area %d: %d pages mapped out, %d given back, pool %s, area %s\n",
	  area, unmapped, given, r ? r->errmess : "shrunk",
	  d ? d->errmess : "removed");
}

int
main (int argc, char **argv)
{
  int remove = argc > 1 && !strcmp (argv[1], "remove");
  int list[64], logical[64], pools[64], count = 0, a = -1;
  for (;;)
    {
      if (_swix (OS_DynamicArea, _INR (0, 1) | _OUT (1), 3, a, &a) || a == -1)
	break;
      int s, b, f, m, phys, pmax;
      const char *n;
      if (_swix (OS_DynamicArea, _INR (0, 1) | _OUTR (2, 8), 24, a,
		 &s, &b, &f, &m, &phys, &pmax, &n))
	continue;
      if (!ours_to_clean (n))
	continue;
      printf ("%d \"%s\": %d KB of address space, %d KB of memory, pool %d pages\n",
	      a, n, m / 1024, phys * 4, pmax);
      if (count < 64)
	{
	  list[count] = a;
	  logical[count] = m / 4096;
	  pools[count] = pmax;
	  count++;
	}
    }
  printf ("%d area(s)%s\n", count, remove ? ", removing" : " (list only: \"mmclean remove\" removes)");
  if (remove)
    for (int i = 0; i < count; i++)
      one (list[i], logical[i], pools[i]);
  return 0;
}
