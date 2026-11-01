/*
 * gio-acornssl.h - GIO's TLS (GTlsBackend) on RISC OS's AcornSSL module.
 *
 * Call gio_acornssl_register() once, early in main(), before anything
 * makes a TLS connection. From then on GIO's TLS (g_tls_client_connection_new,
 * GSocketClient's TLS, libsoup's https) goes through AcornSSL.
 *
 * Copyright (c) 2026 Andrew Youll. LGPL-2.1-or-later, as WebKitGTK.
 */
#ifndef GIO_ACORNSSL_H
#define GIO_ACORNSSL_H

#ifdef __cplusplus
extern "C" {
#endif

void gio_acornssl_register(void);

#ifdef __cplusplus
}
#endif

#endif
