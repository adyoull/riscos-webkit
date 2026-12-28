/*
 * tls-mbed.h - TLS by Mbed TLS inside the program (tls-mbed.c), with the
 * same calls and meanings as acornssl.h's, on a UnixLib socket descriptor.
 *
 * Copyright (c) 2026 Andrew Youll. LGPL-2.1-or-later, as WebKitGTK.
 */
#ifndef TLS_MBED_H
#define TLS_MBED_H

#include <stddef.h>

typedef enum {
    TLS_MBED_OK,
    TLS_MBED_WOULD_BLOCK,
    TLS_MBED_HANDSHAKING,
    TLS_MBED_CLOSED,
    TLS_MBED_FAILED,
    TLS_MBED_BAD_CERTIFICATE  /* the message says what was wrong with it */
} TlsMbedStatus;

#define TLS_MBED_MESSAGE_SIZE 320

/* What is offered to the server to talk over the connection (ALPN) */
typedef enum { TLS_MBED_OFFER_NOTHING, TLS_MBED_OFFER_HTTP1, TLS_MBED_OFFER_HTTP2, TLS_MBED_OFFERS } TlsMbedOffer;

/* fd: a connected, non-blocking socket. hostname: sent as SNI, and the
   certificate must be for it. */
TlsMbedStatus tls_mbed_open(int fd, const char* hostname, TlsMbedOffer offer, int* session, char* message);
TlsMbedStatus tls_mbed_receive(int session, void* buffer, size_t size, int peek, size_t* done, char* message);
TlsMbedStatus tls_mbed_send(int session, const void* buffer, size_t size, size_t* done, char* message);
void tls_mbed_close(int session);
/* The handshake may be calculated on another thread (MWC's worker cores):
   what that is doing. CALCULATED: the next step can be taken. */
typedef enum { TLS_MBED_NOT_CALCULATING, TLS_MBED_CALCULATING, TLS_MBED_CALCULATED } TlsMbedStage;
TlsMbedStage tls_mbed_stage(int session);
/* If any handshake is being calculated and none is waiting to be taken
   further: wait until one is, or this long. */
void tls_mbed_wait(int milliseconds);
/* Whether any handshake is waiting to be taken further. WebKit's main loop
   asks (AuxiliaryProcessMain.cpp), and does that before the Wimp's turn. */
int tls_mbed_results_waiting(void);
/* Whether there are bytes to read that the socket won't announce */
int tls_mbed_pending(int session);
/* The cipher suite's name once the handshake is over, or NULL */
const char* tls_mbed_cipher(int session);
/* What the server chose of what was offered ("h2", "http/1.1") once the
   handshake is over; NULL if it didn't say */
const char* tls_mbed_protocol(int session);
/* Once the handshake is over: the certificates the server sent (its own
   first, then the ones that vouch for it), as DER, at most max of them;
   the number. The bytes are the session's: copy them before closing it. */
int tls_mbed_peer_chain(int session, const unsigned char** der, size_t* length, int max);
/* Facts about one certificate (DER), for GTlsCertificate's properties:
   the subject's and issuer's names ("CN=..., O=...") and the dates it is
   good from and to (Unix time). 0 if it can't be read. */
int tls_mbed_certificate_facts(const unsigned char* der, size_t length,
                               char* subject, char* issuer, size_t nameSize,
                               long long* notBefore, long long* notAfter);

#endif
