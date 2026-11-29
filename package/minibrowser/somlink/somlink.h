/* somlink: shared libraries (riscos-mesa's !MesaLibs) for a static
   program, through SOManager, without ld-riscos.

   The program stays a static image (Strada's split image, for one), so
   ld-riscos/so/2, which loads the program itself, can't be used. This does
   the part of its job a static program needs: SOManager loads each library
   once for every program (or finds it already loaded), and somlink gives
   this task its own copy of the library's data, relocates it, binds every
   import (from the program's export table or the other libraries) and runs
   the libraries' initialisers.

   Library code finds its data through the runtime workspace SOManager keeps
   in the task's application space, just after where an ELF header would be
   (&8034-&8047): the program must not use those 20 bytes once somlink_load
   has run.

   Copyright (c) 2026 Andrew Youll. BSD-2-Clause.  */
#ifndef SOMLINK_H
#define SOMLINK_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* A name the libraries may import, and its address in the program.  */
typedef struct somlink_export
{
  const char *name;
  void *addr;
} somlink_export;

/* Load the libraries named (RISC OS names, as SOManager keeps them: for
   example "MesaLibs:libOSMesa/so/8"), in order: a library's own imports
   are looked for first in EXPORTS, then in the libraries before and after
   it. Returns 0, or -1 with a message in ERR.  */
int somlink_load (const char *const *libs, int nlibs,
		  const somlink_export *exports, size_t nexports,
		  char *err, size_t errlen);

/* The address of a symbol the libraries define, or NULL.  */
void *somlink_sym (const char *name);

/* Point the generated stubs (somlink-stubs.S) at the libraries' functions,
   after somlink_load. Returns 0, or -1 with a message.  */
int somlink_bind_stubs (char *err, size_t errlen);

/* The generated export table (somlink-exports.c).  */
extern const somlink_export somlink_exports[];
extern const unsigned somlink_nexports;

/* Tell SOManager this task has finished with the libraries. Safe to call
   more than once, and from an at-any-exit function (no heap, no stdio).  */
void somlink_exit (void);

#ifdef __cplusplus
}
#endif

#endif
