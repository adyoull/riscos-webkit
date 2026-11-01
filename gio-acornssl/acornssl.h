/*
 * acornssl.h - the few things gio-acornssl needs from RISC OS's AcornSSL
 * module, behind plain C functions.
 *
 * AcornSSL (RISC OS 5.28 and later; mbedTLS inside) does TLS on an
 * Internet socket through SWIs that mirror the Internet module's (PRM:
 * AcornSSL_CreateSession, _Setsockopt, _Ioctl, _Recv, _Send, _Close). It
 * checks the server's certificate itself, against its own list of
 * authorities, and asks the user about one it can't verify.
 *
 * acornssl-swi.c is the RISC OS implementation; tests/host/gio-acornssl
 * has a stand-in, so that gio-acornssl.c can be tested on Linux.
 *
 * Copyright (c) 2026 Andrew Youll. LGPL-2.1-or-later, as WebKitGTK.
 */
#ifndef ACORNSSL_H
#define ACORNSSL_H

#include <stddef.h>

typedef enum {
    ACORNSSL_OK,            /* done */
    ACORNSSL_WOULD_BLOCK,   /* nothing to read, or no room to write, now */
    ACORNSSL_HANDSHAKING,   /* the handshake isn't over yet (it may be
                               waiting for the user to answer AcornSSL's
                               question about a certificate) */
    ACORNSSL_CLOSED,        /* the connection was reset or broken */
    ACORNSSL_FAILED         /* anything else: see the message */
} AcornsslStatus;

/* Room for an error message: what failed, and AcornSSL's own (up to 252). */
#define ACORNSSL_MESSAGE_SIZE 320

/* The RISC OS socket handle under a UnixLib file descriptor. */
int acornssl_socket_handle(int fd);

/* Start TLS on a connected socket: a session (*session) for it, the
   server's name (for SNI, and the certificate must be for that name;
   NULL for none) and non-blocking calls. The handshake happens in the
   first acornssl_receive / acornssl_send calls: they answer
   ACORNSSL_HANDSHAKING until it's over. */
AcornsslStatus acornssl_open(int socketHandle, const char* hostname, int* session, char* message);

/* Read up to size bytes (peek: leave them to be read again). *done is
   the number read; 0 with ACORNSSL_OK means the server closed the
   connection. */
AcornsslStatus acornssl_receive(int session, void* buffer, size_t size, int peek, size_t* done, char* message);

/* Write up to size bytes; *done is the number written. */
AcornsslStatus acornssl_send(int session, const void* buffer, size_t size, size_t* done, char* message);

/* End the session (TLS's close_notify). The socket itself stays open. */
void acornssl_close(int session);

#endif
