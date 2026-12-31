/* UnixLib internal function declarations.
   Copyright (c) 2002-2014 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.  */

#ifndef __UNIXLIB_LOCAL_H
#define __UNIXLIB_LOCAL_H 1

#ifndef __UNIXLIB_FEATURES_H
#include <features.h>
#endif

#ifndef __KERNEL_H
#include <kernel.h>
#endif

#define __need_size_t
#include <stddef.h>
#include <sys/select.h>

__BEGIN_DECLS

extern void __sfixinit (const char *list);

/* This bit map controls how riscosify[_std]() processes filenames.
   Flags value for internal conversions (in this thread?) of UnixLib.
   The default value is 0 unless user program overrules this by
   defining an explicit instance of __riscosify_control of its own.
     Conversion on
     Do perform suffix processing
     Don't create suffix dirs (open/rename functions DO create dirs).
     Don't look at/react on ",xyz" filetype extensions.
     Set filetype according to MimeMap.  */

extern int __riscosify_control; /* Note: this is a weak symbol.  */

/* Gets the __riscosify_control value which can be defined by
   the global variable __riscosify_control in the user program.
   Returns a copy of __riscosify_control_internal (with a default
   value of 0) when __riscosify_control is not defined.  */
extern int __get_riscosify_control (void);

/* Sets the __riscosify_control value when it's defined.
   Otherwise __riscosify_control_internal gets written.  */
extern void __set_riscosify_control (int __riscosify_flags);

/* Bits 1 - 5 (incl), 7 and 15 - 31 (incl) of __riscosify_control are not
   allocated.  */

/* When set, __riscosify[_std]() won't try to recognise RISC OS filenames
   but assume that all filenames are Unix based.  */
#define __RISCOSIFY_STRICT_UNIX_SPECS   0x0001
/* Don't actually process filenames, copy verbatim into the output buffer.
   When set, this has priority over all other bits.  */
#define __RISCOSIFY_NO_PROCESS		0x0040

/* Disable suffix swapping (suffix swapping is implicitly disabled for
   directories).  */
#define __RISCOSIFY_NO_SUFFIX		0x0100

/* Disable checking if section between two '/'s exists as directory.  */
#define __RISCOSIFY_DONT_CHECK_DIR	0x0200

/* accept only if dir found above is in the suffix list.  */
#define __RISCOSIFY_CHECK_DIR_IS_SUFFIX	0x0400

/* Disable reverse suffix swapping (RISC OS -> Unix).  */
#define __RISCOSIFY_NO_REVERSE_SUFFIX	0x0800

/* Support file type extensions: ",xyz" at the end of the Unix filename
   means that the file on creation gets the filetype xyz (3 hex nibbles).
   If the filetype extension is not specified or this option isn't set,
   the filetype for freshly created files is `Text' (0xfff).  */
#define __RISCOSIFY_FILETYPE_EXT    	0x1000

/* When set and __RISCOSIFY_FILETYPE_EXT is set, RISC OS text files
   will get a ",fff" extension when translated to their Unix form.  */
#define __RISCOSIFY_FILETYPE_FFF_EXT	0x2000

/* If the filename has a unix-style extension, look up the extension
   using RISC OS MimeMap SWIs and set a filetype.  If the filetype
   could not be found, use 0xFFF.
   This is turned on by default - set this bit to turn it off. */
#define __RISCOSIFY_FILETYPE_NOT_SET    0x4000

/* Mask of acceptable values. Keep other bits zero. Checks may be made.  */
#define __RISCOSIFY_MASK                0x7F41

/* Value indicating that __riscosify[_std] didn't see a filetype extension
   in its argument __name or that it wasn't instructed to look for one.  */
#define __RISCOSIFY_FILETYPE_NOTFOUND   -1

/* Value indicating for __unixify that there is no filetype (e.g. a
   directory) even when __RISCOSIFY_FILETYPE_EXT is specified as one of
   the flag bits.  */
#define __RISCOSIFY_FILETYPE_NOTSPECIFIED -1

/* Convert Unix filenames/pathnames to RISC OS format creating the final
   directory if necessary and __create_dir is non-zero.
   Pass RISC OS pathnames through unchanged (only when
   __RISCOSIFY_STRICT_UNIX_SPECS is clear).
   Returns pointer to terminating '\0' in buffer,
   or NULL if there was a problem.  */
extern char *__riscosify (const char *__name, int __create_dir,
			  int __riscosify_flags,
			  char *__buffer, size_t __buf_len,
			  int *__filetype);

/* Calls __riscosify() with __riscosify_flags equal to
   __riscosify_control.  */
extern char *__riscosify_std (const char *__name, int __create_dir,
			      char *__buffer, size_t __buf_len,
			      int *__filetype);

/* Convert __name into a Unix style pathname and store in __buffer.
   If buffer is non-NULL then it is at least __buf_len long.  If __buffer
   is NULL then a buffer is malloc'ed to store the Unix pathname.
   Return a pointer to the result or NULL on failure.  */
extern char *__unixify (const char *__name, int __unixify_flags,
			char *__buffer, size_t __buf_len, int __filetype);

extern char *__unixify_std (const char *__name,
			    char *__buffer, size_t __buf_len,
			    int __filetype);
extern char *__unixify_ext (const char *name, char *buffer, size_t buflen,
                            int filetype, const char *ext);

extern int __set_customselect (int fd,
			       int (*cselect) (void *__fd, int __fd1,
					       fd_set *__read, fd_set *__write,
					       fd_set *__except));

/* Force writing a coredump in directory 'dir' when non-NULL.  Otherwise a
   previous specified non-NULL directory gets used, or the directory specified
   by OS system variables (in order) UnixEnv$<program name>$coredump and
   UnixEnv$coredump when defined.  */
extern const _kernel_oserror *__unixlib_write_coredump (const char *__dir);

/* Output detailed backtrace of current thread and all other threads via
   stderr. When a non zero signal number 'signo' is supplied, the corresponding
   signal name will be outputed as well.  */
extern void __write_backtrace (int __signo);

/* 2026: make the running thread's VFP context active now, not lazily.
   Call it straight after Wimp_Poll, Wimp_PollIdle or Wimp_StartTask
   returns, before any floating point, in a program built as Thumb code:
   VFPSupport restarts a Thumb instruction 2 bytes early after a lazy
   context switch.  Not needed for ARM code; harmless anywhere.  */
extern void __pthread_vfp_reclaim (void);

/* Return the RISC OS socket number given a socket handle returned by
   socket.  Is -1 when socket handle is not valid.  */
extern int __get_ro_socket (int __sockfd);

/* Return 1 if the SWP instruction is available, otherwise 0.  */
extern unsigned int __cpucap_have_swp (void);

/* Return 1 if the LDREX/STREX instructions are available, otherwise 0.  */
extern unsigned int __cpucap_have_rex (void);

/* Return 1 if the LDREX/STREX instructions that operate on bytes, half-words
   and double words are available, otherwise 0.  */
extern unsigned int __cpucap_have_rexbhd (void);

/* 2026 (riscos-unixlib-web W1): mapping stack pages up front, so that
   Thumb-2 code (a JIT's) never faults on a never-used stack page.
   Define  int __unixlib_commit_stacks = 1;  in the program to have every
   new thread's stack mapped when it's made, and (W14) the main thread's
   at start-up, before the program's constructors run.  */
extern int __unixlib_commit_stacks;

/* Map every page in [base, top) by touching it from ARM code.  */
extern void __unixlib_commit_range (void *__base, void *__top);

/* Map the calling thread's whole stack.  0, or -1 if it isn't known.  */
extern int __unixlib_stack_commit (void);

/* 2026 (riscos-unixlib-web W7): moving a socket to another Wimp task.
   A socket's handle (the Internet module's) means the same in every task;
   a descriptor doesn't.  The sender releases its descriptor without
   closing the socket and sends the handle; the receiver adopts it.  */

/* Take socket FD out of the descriptor table without closing it; returns
   the socket handle, or -1 (EBADF, ENOTSOCK).  */
/* 2026 (riscos-unixlib-web W10): is FD shared memory (ARMEABISupport's)?
   And the name it was opened by (kept with its dups), for another task to
   open the same object with shm_open: ARMEABISupport's fds belong to the
   program that has them.  NULL if not known.  */
extern int __unixlib_is_shm (int __fd);
extern const char *__unixlib_shm_name (int __fd);

/* 2026 (riscos-unixlib-web W21): shared memory mapped in more than one
   task.  With ARMEABISupport 1.07 and later only the first mapper may map
   it through ARMEABISupport (its munmap takes the reference from the
   first mapper's entry, whoever calls it: see sys/mman-armeabi.c).  The
   mapping is at the same address in every task, so a task passing the
   object on (by name) passes that address and length too, after touching
   every page if it is the first mapper; the receiver tells UnixLib, and
   its mmap of the fd (offset 0, up to that length) returns the address,
   holding a reference of its own until munmap.

   __unixlib_shm_mapped_at: where FD's object is mapped (by this program's
   mmap of FD, or as it was told), its length, and whether it was told
   (*FOREIGN: no need to touch the pages); NULL if not known.
   __unixlib_shm_set_mapped_at: 0, or -1 (EINVAL: FD isn't named shared
   memory).  Does nothing with ARMEABISupport 1.05.  */
extern void *__unixlib_shm_mapped_at (int __fd, size_t *__len, int *__foreign);
extern int __unixlib_shm_set_mapped_at (int __fd, void *__addr, size_t __len);

extern int __unixlib_socket_release (int __fd);

/* A new descriptor for socket handle SD (from __unixlib_socket_release in
   any task); returns it, or -1 (EBADF if SD isn't an open socket).  */
extern int __unixlib_socket_adopt (int __sd);

/* riscos-unixlib-web W35: FN is called when the program ends, however it
   ends: exit, _exit, or a fatal signal (where atexit's functions are not
   called).  For releasing things other programs share, such as a
   dynamic area with a count of its users.  Called last first, once each,
   before the heap goes; keep them short and safe after a crash.  Up to
   8; returns 0, or -1 if there's no room.  */
extern int __unixlib_at_any_exit (void (*__fn) (void));

__END_DECLS

#endif
