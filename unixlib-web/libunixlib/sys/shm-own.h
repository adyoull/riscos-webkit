/* Shared memory in UnixLib's own area (riscos-unixlib-web W31,
   sys/shm-own.c).  Each returns -2 (or (void *) -2) where noted when the
   own area isn't to be used, for the caller to use ARMEABISupport.  */
#ifndef __SHM_OWN_H
#define __SHM_OWN_H

#include <sys/types.h>

/* Descriptors are SHM_FD_BASE and up: above UnixLib's own numbers and
   ARMEABISupport's (from 1000), below 1.05's handles (pointers, over
   &8000).  */
#define SHM_FD_BASE 0x7000

struct stat;
extern int __unixlib_shm_own_open (const char *name, int oflag, mode_t mode); /* -2 */
extern int __unixlib_shm_own_unlink (const char *name);	/* -2 */
extern int __unixlib_shm_own_is (int fd);
extern int __unixlib_shm_own_close (int fd);
extern int __unixlib_shm_own_dup (int fd);
extern int __unixlib_shm_own_ftruncate (int fd, long length);
extern int __unixlib_shm_own_fstat (int fd, struct stat *buf);
extern const char *__unixlib_shm_own_name (int fd);
extern void *__unixlib_shm_own_mmap (size_t len, int fd, unsigned long offset);
extern int __unixlib_shm_own_munmap (void *addr, size_t len, int *result);
extern int __unixlib_shm_own_holds (const void *addr);
extern void *__unixlib_shm_own_mapped_at (int fd, size_t *len);
extern void __unixlib_shm_own_exit (void);

#endif
