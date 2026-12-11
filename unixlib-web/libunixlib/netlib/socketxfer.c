/* Moving a socket to another program (riscos-unixlib-web W7).
   Copyright (c) 2026 riscos-unixlib-web.

   A RISC OS socket belongs to the Internet module, not to a program: its
   handle means the same in every task.  A descriptor here is UnixLib's
   own (an entry in this program's table pointing at the handle), so a
   descriptor number means nothing in another task, and closing one
   closes the socket for everybody.

   Unix programs hand a socket to a child (inherited across exec) or to
   another process (SCM_RIGHTS).  Between Wimp tasks, the sender takes
   the socket out of its table without closing it and sends the handle
   (on a command line, or in a message); the receiver makes a descriptor
   for it.  WebKit's processes (the browser's web and network tasks) are
   started and connected this way.  */

#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <sys/ioctl.h>
#include <sys/socket.h>

#include <internal/dev.h>
#include <internal/fd.h>
#include <internal/unix.h>
#include <unixlib/local.h>

/* Take socket FD out of this program's descriptor table without closing
   it.  Returns the socket's handle (valid in any task), or -1 (EBADF: not
   an open descriptor; ENOTSOCK: not a socket).  If FD was duplicated
   (dup, dup2), the other descriptors still use the socket.  */
int
__unixlib_socket_release (int fd)
{
  PTHREAD_UNSAFE

  if (BADF (fd))
    return __set_errno (EBADF);

  struct __unixlib_fd *file_desc = getfd (fd);
  struct __unixlib_fd_handle *h = file_desc->devicehandle;
  if (h->type != DEV_SOCKET)
    return __set_errno (ENOTSOCK);

  int sd = (int) h->handle;

  FD_CLR (fd, &__socket_fd_set);
  if (__atomic_modify (&h->refcount, -1) == 0)
    {
      /* The last descriptor: free the handle record, but don't call the
	 device's close (that would close the socket).  */
      struct __sul_process *sulproc = __ul_global.sulproc;
      sulproc->sul_free (sulproc->pid, h);
    }
  file_desc->devicehandle = NULL;

  return sd;
}

/* Make a descriptor for socket handle SD, from __unixlib_socket_release
   in this or another task.  Returns the descriptor, or -1 (EBADF: SD
   isn't an open socket; EMFILE, ENOMEM).  Closing the descriptor closes
   the socket.  */
int
__unixlib_socket_adopt (int sd)
{
  PTHREAD_UNSAFE

  /* Is it an open socket?  (FIONREAD fails for anything else.)  */
  int n;
  if (sd < 0 || _sioctl (sd, FIONREAD, &n) < 0)
    return __set_errno (EBADF);

  /* As socket (): in a task window, let blocking calls multitask.  */
  const struct ul_global *gbl = &__ul_global;
  if (gbl->taskwindow)
    {
      int arg = 1;
      int saved_errno = errno;
      if (_sioctl (sd, FIOSLEEPTW, &arg) < 0)
	(void) __set_errno (saved_errno);
    }

  int fd = __alloc_file_descriptor (0);
  if (fd == -1)
    return -1;

  struct __unixlib_fd *file_desc = getfd (fd);
  file_desc->fflag = O_RDWR;
  file_desc->dflag = 0;

  const struct __sul_process *sulproc = gbl->sulproc;
  file_desc->devicehandle = sulproc->sul_malloc (sulproc->pid,
						 sulproc->fdhandlesize);
  if (file_desc->devicehandle == NULL)
    return __set_errno (ENOMEM);

  file_desc->devicehandle->handle = (void *) sd;
  file_desc->devicehandle->type = DEV_SOCKET;
  file_desc->devicehandle->refcount = 1;
  FD_SET (fd, &__socket_fd_set);

  return fd;
}
