/*
 * acornssl-swi.c - acornssl.h on RISC OS: AcornSSL's SWIs.
 *
 * What the module does, from the PRM and from using it (riscos-gtk's
 * Claws Mail, riscos-ffmpeg):
 *   - AcornSSL_CreateSession takes over an Internet socket's handle;
 *     AcornSSL_Close ends the session but leaves the socket open.
 *   - Setsockopt SOL_SOCKET / SO_ACORNSSL_HOSTNAME (&11E0) gives it the
 *     server's name, a pointer to the string.
 *   - The handshake is done a step at a time inside AcornSSL_Recv and
 *     _Send, which answer ENOTCONN (or EINPROGRESS) until it's over.
 *   - Errors are the Internet module's: &20E00 + a BSD errno.
 *
 * Copyright (c) 2026 Andrew Youll. LGPL-2.1-or-later, as WebKitGTK.
 */
#include "acornssl.h"

#include <kernel.h>
#include <stdint.h>
#include <stdio.h>
#include <unixlib/local.h>

#define XAcornSSL_Ioctl         (0x50F81 | 0x20000)
#define XAcornSSL_Close         (0x50F84 | 0x20000)
#define XAcornSSL_Recv          (0x50F87 | 0x20000)
#define XAcornSSL_CreateSession (0x50F88 | 0x20000)
#define XAcornSSL_Setsockopt    (0x50F8B | 0x20000)
#define XAcornSSL_Version       (0x50F8D | 0x20000)
#define XAcornSSL_Send          (0x50F8F | 0x20000)

#define SOL_SOCKET_RISCOS       0xFFFF
#define SO_ACORNSSL_HOSTNAME    0x11E0
#define FIONBIO_RISCOS          0x8004667E   /* _IOW('f', 126, int) */
#define MSG_PEEK_RISCOS         0x2

/* The Internet module's errors: &20E00 + a BSD errno. */
#define INTERNET_ERROR_BASE     0x20E00
#define BSD_EINTR               4
#define BSD_EPIPE               32
#define BSD_EWOULDBLOCK         35
#define BSD_EINPROGRESS         36
#define BSD_ECONNRESET          54
#define BSD_ENOTCONN            57
#define ERROR_SWI_NOT_KNOWN     0x1E6

int acornssl_socket_handle(int fd)
{
    return __get_ro_socket(fd);
}

static void copy_message(char* message, const char* what, const _kernel_oserror* e)
{
    if (message)
        snprintf(message, ACORNSSL_MESSAGE_SIZE, "%s: %s", what, e->errmess);
}

/* What an error from AcornSSL means for the caller. */
static AcornsslStatus status_of(const _kernel_oserror* e, const char* what, char* message)
{
    int bsdErrno = (e->errnum & ~0xFF) == INTERNET_ERROR_BASE ? (int)(e->errnum & 0xFF) : -1;
    switch (bsdErrno) {
    case BSD_EWOULDBLOCK:
    case BSD_EINTR:
        return ACORNSSL_WOULD_BLOCK;
    case BSD_ENOTCONN:
    case BSD_EINPROGRESS:
        return ACORNSSL_HANDSHAKING;
    case BSD_ECONNRESET:
    case BSD_EPIPE:
        copy_message(message, what, e);
        return ACORNSSL_CLOSED;
    }
    copy_message(message, what, e);
    return ACORNSSL_FAILED;
}

AcornsslStatus acornssl_open(int socketHandle, const char* hostname, int* session, char* message)
{
    _kernel_swi_regs r;
    _kernel_oserror* e;
    int nonBlocking = 1;

    *session = 0;
    e = _kernel_swi(XAcornSSL_Version, &r, &r);
    if (e) {
        if (e->errnum == ERROR_SWI_NOT_KNOWN)
            snprintf(message, ACORNSSL_MESSAGE_SIZE, "secure connections need RISC OS's AcornSSL module (RISC OS 5.28 or later)");
        else
            copy_message(message, "AcornSSL", e);
        return ACORNSSL_FAILED;
    }

    r.r[0] = socketHandle;
    r.r[1] = 0; /* reason 0: create */
    e = _kernel_swi(XAcornSSL_CreateSession, &r, &r);
    if (e) {
        copy_message(message, "AcornSSL_CreateSession", e);
        return ACORNSSL_FAILED;
    }
    *session = r.r[0];

    if (hostname) {
        r.r[0] = *session;
        r.r[1] = SOL_SOCKET_RISCOS;
        r.r[2] = SO_ACORNSSL_HOSTNAME;
        r.r[3] = (int)(intptr_t)hostname;
        r.r[4] = sizeof(const char*);
        e = _kernel_swi(XAcornSSL_Setsockopt, &r, &r);
        if (e) {
            copy_message(message, "AcornSSL: the server's name", e);
            acornssl_close(*session);
            *session = 0;
            return ACORNSSL_FAILED;
        }
    }

    r.r[0] = *session;
    r.r[1] = FIONBIO_RISCOS;
    r.r[2] = (int)(intptr_t)&nonBlocking;
    e = _kernel_swi(XAcornSSL_Ioctl, &r, &r);
    if (e) {
        copy_message(message, "AcornSSL: non-blocking", e);
        acornssl_close(*session);
        *session = 0;
        return ACORNSSL_FAILED;
    }
    return ACORNSSL_OK;
}

AcornsslStatus acornssl_receive(int session, void* buffer, size_t size, int peek, size_t* done, char* message)
{
    _kernel_swi_regs r;
    _kernel_oserror* e;

    *done = 0;
    r.r[0] = session;
    r.r[1] = (int)(intptr_t)buffer;
    r.r[2] = (int)size;
    r.r[3] = peek ? MSG_PEEK_RISCOS : 0;
    e = _kernel_swi(XAcornSSL_Recv, &r, &r);
    if (e)
        return status_of(e, "AcornSSL_Recv", message);
    *done = (size_t)r.r[0];
    return ACORNSSL_OK;
}

AcornsslStatus acornssl_send(int session, const void* buffer, size_t size, size_t* done, char* message)
{
    _kernel_swi_regs r;
    _kernel_oserror* e;

    *done = 0;
    r.r[0] = session;
    r.r[1] = (int)(intptr_t)buffer;
    r.r[2] = (int)size;
    r.r[3] = 0;
    e = _kernel_swi(XAcornSSL_Send, &r, &r);
    if (e)
        return status_of(e, "AcornSSL_Send", message);
    *done = (size_t)r.r[0];
    return ACORNSSL_OK;
}

void acornssl_close(int session)
{
    _kernel_swi_regs r;

    r.r[0] = session;
    _kernel_swi(XAcornSSL_Close, &r, &r);
}
