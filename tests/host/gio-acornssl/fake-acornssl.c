/* Copyright (C) 2026 Andrew Youll. BSD-2-Clause: see LICENSE. */
/*
 * A stand-in for acornssl-swi.c on Linux, for testing gio-acornssl.c: no
 * encryption, the bytes go straight through the socket. As AcornSSL, the
 * "handshake" takes a few calls (HANDSHAKING until then), and calls never
 * block.
 */
#include "acornssl.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>

/* What the test checks afterwards. */
char fake_acornssl_hostname[256];
int fake_acornssl_closed;

static int handshake_calls_left;

int acornssl_socket_handle(int fd)
{
    return fd;
}

AcornsslStatus acornssl_open(int socketHandle, const char* hostname, int* session, char* message)
{
    snprintf(fake_acornssl_hostname, sizeof fake_acornssl_hostname, "%s", hostname ? hostname : "(none)");
    handshake_calls_left = 3;
    *session = socketHandle;
    return ACORNSSL_OK;
}

static AcornsslStatus status_of_errno(const char* what, char* message)
{
    if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)
        return ACORNSSL_WOULD_BLOCK;
    snprintf(message, ACORNSSL_MESSAGE_SIZE, "%s: %s", what, strerror(errno));
    return (errno == ECONNRESET || errno == EPIPE) ? ACORNSSL_CLOSED : ACORNSSL_FAILED;
}

AcornsslStatus acornssl_receive(int session, void* buffer, size_t size, int peek, size_t* done, char* message)
{
    *done = 0;
    if (handshake_calls_left > 0) {
        handshake_calls_left--;
        return ACORNSSL_HANDSHAKING;
    }
    ssize_t got = recv(session, buffer, size, MSG_DONTWAIT | (peek ? MSG_PEEK : 0));
    if (got < 0)
        return status_of_errno("recv", message);
    *done = got;
    return ACORNSSL_OK;
}

AcornsslStatus acornssl_send(int session, const void* buffer, size_t size, size_t* done, char* message)
{
    *done = 0;
    if (handshake_calls_left > 0) {
        handshake_calls_left--;
        return ACORNSSL_HANDSHAKING;
    }
    ssize_t sent = send(session, buffer, size, MSG_DONTWAIT | MSG_NOSIGNAL);
    if (sent < 0)
        return status_of_errno("send", message);
    *done = sent;
    return ACORNSSL_OK;
}

void acornssl_close(int session)
{
    fake_acornssl_closed++;
}
