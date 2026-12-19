/* Strada: riscos-mesa's !MesaLibs (EGL, OpenGL ES, OSMesa and the GPU
   library) through SOManager, with somlink, in every task, from main().
   Strada itself stays a static split image; the Mesa functions it calls
   are stubs (generated, somlink-stubs.S) bound here. Whether frames are
   drawn by the GPU or in software is RISC3D's choice, as before.

   Copyright (c) 2026 Andrew Youll. BSD-2-Clause.  */
#include <stdio.h>
#include <stdlib.h>
#include <kernel.h>
#include <swis.h>
#include <unixlib/local.h>
#include "somlink.h"

/* SOManager's names for them, as ld-riscos/so/2 gives them: the same names
   share one copy with every other program using !MesaLibs. Users first,
   what they use last (their initialisers run last to first).  */
static const char *mesalibs[] = {
  "MesaLibs:libEGL/so/1",
  "MesaLibs:libMesaGPU/so/1",
  "MesaLibs:libOSMesa/so/8",
};

void
riscos_mesalibs_load (void)
{
  static _kernel_oserror e;
  char err[200];

  /* Strada$MesaLibs <path>: the three from another build, to try one
     without installing it (e.g. "M32:", with M32$Path set). All three must
     come from the same build.  */
  static char alt[3][256];
  const char *prefix = getenv ("Strada$MesaLibs");
  if (prefix && *prefix)
    {
      static const char *const leaf[] = { "libEGL/so/1", "libMesaGPU/so/1", "libOSMesa/so/8" };
      for (int i = 0; i < 3; i++)
	{
	  snprintf (alt[i], sizeof (alt[i]), "%s%s", prefix, leaf[i]);
	  mesalibs[i] = alt[i];
	}
      fprintf (stderr, "Strada: Mesa from %s\n", prefix);
    }

  __unixlib_at_any_exit (somlink_exit);
  if (somlink_load (mesalibs, sizeof (mesalibs) / sizeof (mesalibs[0]),
		    somlink_exports, somlink_nexports, err, sizeof (err))
      || somlink_bind_stubs (err, sizeof (err)))
    {
      e.errnum = 0;
      snprintf (e.errmess, sizeof (e.errmess),
		"Strada needs !MesaLibs 20.3.5-26 or later and SOManager"
		" (in !Boot.Resources): %s", err);
      fprintf (stderr, "%s\n", e.errmess);
      _swix (OS_GenerateError, _IN (0), &e);
    }
}
