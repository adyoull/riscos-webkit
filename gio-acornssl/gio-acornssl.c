/*
 * gio-acornssl.c - GIO's TLS (GTlsBackend) on RISC OS's AcornSSL module.
 *
 * libsoup (and anything else using GIO) makes TLS connections with
 * g_tls_client_connection_new(): GIO asks its TLS backend for a
 * GTlsClientConnection type. On Linux that's glib-networking (GnuTLS or
 * OpenSSL); here it's this file, which hands the connection's socket to
 * AcornSSL (acornssl.h).
 *
 * What it provides:
 *   - GioAcornsslBackend: the GTlsBackend; client connections only.
 *   - GioAcornsslConnection: a GTlsClientConnection (a GIOStream) over a
 *     connected GSocketConnection. The handshake is AcornSSL's; reads and
 *     writes go through AcornSSL_Recv / _Send on the socket.
 *   - GioAcornsslInputStream / GioAcornsslOutputStream: the connection's
 *     streams, pollable (non-blocking reads and writes, and GSources that
 *     say when to try again), as libsoup needs.
 *
 * What AcornSSL does itself, so GIO's settings for it are kept but have
 * no effect: checking the server's certificate (against AcornSSL's own
 * list of authorities; it asks the user, in its own window, about a
 * certificate it can't verify), choosing the TLS version and ciphers.
 * AcornSSL doesn't give the certificate out, so with it a connection's
 * peer-certificate is NULL; with Mbed TLS (tls-mbed.c, the default) it is
 * the server's chain (GioAcornsslCertificate). peer-certificate-errors is
 * 0 once the handshake succeeds (a bad certificate fails the handshake).
 * ALPN (HTTP/2) with Mbed TLS only, no client certificates, no server side, no
 * DTLS.
 *
 * Copyright (c) 2026 Andrew Youll. LGPL-2.1-or-later, as WebKitGTK.
 */
#include "gio-acornssl.h"

#include "acornssl.h"
#include <gio/gio.h>
#include <string.h>
#ifdef GIO_TLS_MBED
#include "tls-mbed.h"
#endif

/* How long a handshake may take, including the user answering AcornSSL's
   question about a certificate. */
#define HANDSHAKE_TIMEOUT_SECONDS 180
/* How often an asynchronous handshake is taken further. */
#define HANDSHAKE_STEP_MS 10
/* How long each go at the handshake may last. AcornSSL does one stage of
   the handshake per call, and this task only runs when the other tasks
   let it (Wimp_Poll): the web task can be busy with a page's JavaScript
   for a second or more. One stage per go made a handshake take 10-20 s
   on bbc.co.uk (emulated, on RISC OS on Linux), longer than its servers
   wait; as many stages as fit in this time take it a turn or two. */
#define HANDSHAKE_BURST_MS 40
/* With Mbed TLS one go takes the handshake as far as it can go; then the
   server's answer or a finished calculation says when to go on, and this
   is only a fallback. (Up to 0.0.0.346 it had AcornSSL's bursts too, and
   asked the socket again and again for up to 40 ms in every 50 while it
   waited for the server.) */
#define HANDSHAKE_FALLBACK_MS 100
/* and how long the main loop waits at a time for one (longer than most
   take on an ARMX6; the desktop has its turn in between) */
#define CALCULATION_WAIT_MS 20

/* ===================================================================== */
/* Certificates                                                           */
/* ===================================================================== */

/* A certificate as GIO sees it: its DER bytes and the certificate that
   issued it. Made for a connection's peer-certificate (the server's
   chain, as Mbed TLS received it), and by WebKit when a certificate is
   passed between its tasks (g_initable_new of the backend's certificate
   type with "certificate" or "certificate-pem"). It can't check itself
   (verify gives GENERIC_ERROR): the TLS code checked the chain during the
   handshake. Names and dates are read with Mbed TLS where built with it. */
#define GIO_ACORNSSL_TYPE_CERTIFICATE (gio_acornssl_certificate_get_type())
G_DECLARE_FINAL_TYPE(GioAcornsslCertificate, gio_acornssl_certificate, GIO_ACORNSSL, CERTIFICATE, GTlsCertificate)

struct _GioAcornsslCertificate {
    GTlsCertificate parent;
    GByteArray* der;
    GTlsCertificate* issuer;
};

static void gio_acornssl_certificate_initable_iface_init(GInitableIface*);

G_DEFINE_TYPE_WITH_CODE(GioAcornsslCertificate, gio_acornssl_certificate, G_TYPE_TLS_CERTIFICATE,
    G_IMPLEMENT_INTERFACE(G_TYPE_INITABLE, gio_acornssl_certificate_initable_iface_init))

/* GTlsCertificate's properties (those this GLib has are taken over) */
enum {
    CERT_PROP_0,
    CERT_PROP_CERTIFICATE,
    CERT_PROP_CERTIFICATE_PEM,
    CERT_PROP_PRIVATE_KEY,
    CERT_PROP_PRIVATE_KEY_PEM,
    CERT_PROP_ISSUER,
    CERT_PROP_PKCS11_URI,
    CERT_PROP_PRIVATE_KEY_PKCS11_URI,
    CERT_PROP_NOT_VALID_BEFORE,
    CERT_PROP_NOT_VALID_AFTER,
    CERT_PROP_SUBJECT_NAME,
    CERT_PROP_ISSUER_NAME,
    CERT_PROP_DNS_NAMES,
    CERT_PROP_IP_ADDRESSES,
    CERT_PROP_PASSWORD,
};

static const char* const certificatePropertyNames[] = {
    NULL, "certificate", "certificate-pem", "private-key", "private-key-pem", "issuer",
    "pkcs11-uri", "private-key-pkcs11-uri", "not-valid-before", "not-valid-after",
    "subject-name", "issuer-name", "dns-names", "ip-addresses", "password",
};

static char* certificate_pem(GByteArray* der)
{
    if (!der)
        return NULL;
    char* base64 = g_base64_encode(der->data, der->len);
    GString* pem = g_string_new("-----BEGIN CERTIFICATE-----\n");
    for (size_t i = 0, n = strlen(base64); i < n; i += 64) {
        g_string_append_len(pem, base64 + i, MIN(64, n - i));
        g_string_append_c(pem, '\n');
    }
    g_string_append(pem, "-----END CERTIFICATE-----\n");
    g_free(base64);
    return g_string_free(pem, FALSE);
}

/* The first certificate in PEM text, as DER, or NULL */
static GByteArray* certificate_from_pem(const char* pem)
{
    const char* begin = pem ? strstr(pem, "-----BEGIN CERTIFICATE-----") : NULL;
    const char* end = begin ? strstr(begin, "-----END CERTIFICATE-----") : NULL;
    if (!end)
        return NULL;
    begin += strlen("-----BEGIN CERTIFICATE-----");
    char* base64 = g_strndup(begin, end - begin);
    gsize length = 0;
    guchar* bytes = g_base64_decode(base64, &length);
    g_free(base64);
    if (!length) {
        g_free(bytes);
        return NULL;
    }
    return g_byte_array_new_take(bytes, length);
}

#ifdef GIO_TLS_MBED
static gboolean certificate_facts(GioAcornsslCertificate* self, char* subject, char* issuer, size_t size, long long* from, long long* to)
{
    return self->der && tls_mbed_certificate_facts(self->der->data, self->der->len, subject, issuer, size, from, to);
}
#endif

static void certificate_get_property(GObject* object, guint id, GValue* value, GParamSpec* pspec)
{
    GioAcornsslCertificate* self = GIO_ACORNSSL_CERTIFICATE(object);
    switch (id) {
    case CERT_PROP_CERTIFICATE: g_value_set_boxed(value, self->der); break;
    case CERT_PROP_CERTIFICATE_PEM: g_value_take_string(value, certificate_pem(self->der)); break;
    case CERT_PROP_ISSUER: g_value_set_object(value, self->issuer); break;
    case CERT_PROP_NOT_VALID_BEFORE:
    case CERT_PROP_NOT_VALID_AFTER: {
#ifdef GIO_TLS_MBED
        long long from, to;
        if (certificate_facts(self, NULL, NULL, 0, &from, &to)) {
            g_value_take_boxed(value, g_date_time_new_from_unix_utc(id == CERT_PROP_NOT_VALID_BEFORE ? from : to));
            break;
        }
#endif
        g_value_set_boxed(value, NULL);
        break;
    }
    case CERT_PROP_SUBJECT_NAME:
    case CERT_PROP_ISSUER_NAME: {
#ifdef GIO_TLS_MBED
        char subject[512], issuer[512];
        if (certificate_facts(self, subject, issuer, sizeof subject, NULL, NULL)) {
            g_value_set_string(value, id == CERT_PROP_SUBJECT_NAME ? subject : issuer);
            break;
        }
#endif
        g_value_set_string(value, NULL);
        break;
    }
    case CERT_PROP_PRIVATE_KEY:
    case CERT_PROP_DNS_NAMES:
    case CERT_PROP_IP_ADDRESSES:
        g_value_set_boxed(value, NULL); /* no private keys: a client's view of servers */
        break;
    case CERT_PROP_PRIVATE_KEY_PEM:
    case CERT_PROP_PKCS11_URI:
    case CERT_PROP_PRIVATE_KEY_PKCS11_URI:
    case CERT_PROP_PASSWORD:
        g_value_set_string(value, NULL);
        break;
    default: G_OBJECT_WARN_INVALID_PROPERTY_ID(object, id, pspec); break;
    }
}

static void certificate_set_property(GObject* object, guint id, const GValue* value, GParamSpec* pspec)
{
    GioAcornsslCertificate* self = GIO_ACORNSSL_CERTIFICATE(object);
    switch (id) {
    case CERT_PROP_CERTIFICATE: {
        GByteArray* der = g_value_get_boxed(value);
        if (der && !self->der) {
            self->der = g_byte_array_sized_new(der->len);
            g_byte_array_append(self->der, der->data, der->len);
        }
        break;
    }
    case CERT_PROP_CERTIFICATE_PEM:
        if (!self->der)
            self->der = certificate_from_pem(g_value_get_string(value));
        break;
    case CERT_PROP_ISSUER: g_set_object(&self->issuer, g_value_get_object(value)); break;
    case CERT_PROP_PRIVATE_KEY:
    case CERT_PROP_PRIVATE_KEY_PEM:
    case CERT_PROP_PKCS11_URI:
    case CERT_PROP_PRIVATE_KEY_PKCS11_URI:
    case CERT_PROP_PASSWORD:
        break; /* (WebKit passes NULLs for these) */
    default: G_OBJECT_WARN_INVALID_PROPERTY_ID(object, id, pspec); break;
    }
}

static gboolean certificate_initable_init(GInitable* initable, GCancellable* cancellable, GError** error)
{
    if (!GIO_ACORNSSL_CERTIFICATE(initable)->der) {
        g_set_error_literal(error, G_TLS_ERROR, G_TLS_ERROR_BAD_CERTIFICATE, "No certificate data");
        return FALSE;
    }
    return TRUE;
}

static GTlsCertificateFlags certificate_verify(GTlsCertificate* certificate, GSocketConnectable* identity, GTlsCertificate* trusted)
{
    return G_TLS_CERTIFICATE_GENERIC_ERROR; /* (see above) */
}

static void certificate_finalize(GObject* object)
{
    GioAcornsslCertificate* self = GIO_ACORNSSL_CERTIFICATE(object);
    if (self->der)
        g_byte_array_unref(self->der);
    g_clear_object(&self->issuer);
    G_OBJECT_CLASS(gio_acornssl_certificate_parent_class)->finalize(object);
}

static void gio_acornssl_certificate_class_init(GioAcornsslCertificateClass* klass)
{
    GObjectClass* objectClass = G_OBJECT_CLASS(klass);
    objectClass->get_property = certificate_get_property;
    objectClass->set_property = certificate_set_property;
    objectClass->finalize = certificate_finalize;
    G_TLS_CERTIFICATE_CLASS(klass)->verify = certificate_verify;
    for (guint i = 1; i < G_N_ELEMENTS(certificatePropertyNames); i++) {
        if (g_object_class_find_property(objectClass, certificatePropertyNames[i]))
            g_object_class_override_property(objectClass, i, certificatePropertyNames[i]);
    }
}

static void gio_acornssl_certificate_initable_iface_init(GInitableIface* iface)
{
    iface->init = certificate_initable_init;
}

static void gio_acornssl_certificate_init(GioAcornsslCertificate* self)
{
}

/* ===================================================================== */
/* The connection                                                         */
/* ===================================================================== */

#define GIO_ACORNSSL_TYPE_CONNECTION (gio_acornssl_connection_get_type())
G_DECLARE_FINAL_TYPE(GioAcornsslConnection, gio_acornssl_connection, GIO_ACORNSSL, CONNECTION, GTlsConnection)

struct _GioAcornsslConnection {
    GTlsConnection parent;

    GIOStream* baseIOStream;      /* the plain connection (a GSocketConnection) */
    GInputStream* input;          /* ours: reads through AcornSSL */
    GOutputStream* output;        /* ours: writes through AcornSSL */
    int session;                  /* AcornSSL's handle; 0 before the handshake starts */
    gboolean handshakeDone;
    char message[ACORNSSL_MESSAGE_SIZE]; /* AcornSSL's last error */

    /* GIO's settings, kept and reported (see the top of the file) */
    GSocketConnectable* serverIdentity;
    GTlsCertificateFlags validationFlags;
    gboolean requireCloseNotify;
    int rehandshakeMode;          /* a GTlsRehandshakeMode (deprecated in GIO) */
    gboolean useSystemCertdb;
    gboolean useSSL3;
    GTlsDatabase* database;
    GTlsInteraction* interaction;
    GTlsCertificate* certificate;
    char** advertisedProtocols;

    GTlsCertificate* peerCertificate; /* the server's, with its issuers (Mbed TLS only) */
};

static void gio_acornssl_connection_client_iface_init(GTlsClientConnectionInterface*);
static void gio_acornssl_connection_initable_iface_init(GInitableIface*);

G_DEFINE_TYPE_WITH_CODE(GioAcornsslConnection, gio_acornssl_connection, G_TYPE_TLS_CONNECTION,
    G_IMPLEMENT_INTERFACE(G_TYPE_TLS_CLIENT_CONNECTION, gio_acornssl_connection_client_iface_init)
    G_IMPLEMENT_INTERFACE(G_TYPE_INITABLE, gio_acornssl_connection_initable_iface_init))

/* Which TLS: Mbed TLS inside the program (tls-mbed.c) when built with
   GIO_TLS_MBED, unless Strada$TLS is "acornssl"; otherwise the
   AcornSSL module. The two have the same four calls. */
#ifdef GIO_TLS_MBED
#include "tls-mbed.h"
#include <stdlib.h>
#include <string.h>
static gboolean use_mbed(void)
{
    static int choice = -1;
    if (choice < 0) {
        const char* which = getenv("Strada$TLS");
        if (!which)
            which = getenv("MiniBrowser$TLS"); /* the older name */
        choice = !(which && !strcmp(which, "acornssl"));
    }
    return choice;
}
static AcornsslStatus from_mbed(TlsMbedStatus status)
{
    switch (status) {
    case TLS_MBED_OK: return ACORNSSL_OK;
    case TLS_MBED_WOULD_BLOCK: return ACORNSSL_WOULD_BLOCK;
    case TLS_MBED_HANDSHAKING: return ACORNSSL_HANDSHAKING;
    case TLS_MBED_CLOSED: return ACORNSSL_CLOSED;
    default: return ACORNSSL_FAILED;
    }
}
#else
#define use_mbed() FALSE
#endif

#ifdef GIO_TLS_MBED
/* (Strada 0.0.0.456) What libsoup advertises: HTTP/2 and 1.1, or 1.1 alone
   (WebSockets). *Set Strada$HTTP2 off: 1.1 alone, always. */
static TlsMbedOffer offer_of(char** protocols)
{
    static int http2 = -1;
    if (!protocols || !protocols[0])
        return TLS_MBED_OFFER_NOTHING;
    if (http2 < 0) {
        const char* which = getenv("Strada$HTTP2");
        http2 = !(which && !g_ascii_strncasecmp(which, "off", 3));
    }
    return http2 && g_strv_contains((const char* const*)protocols, "h2") ? TLS_MBED_OFFER_HTTP2 : TLS_MBED_OFFER_HTTP1;
}
#endif

static AcornsslStatus tls_open(int fd, const char* hostname, char** protocols, int* session, char* message)
{
#ifdef GIO_TLS_MBED
    if (use_mbed())
        return from_mbed(tls_mbed_open(fd, hostname, offer_of(protocols), session, message));
#endif
    return acornssl_open(acornssl_socket_handle(fd), hostname, session, message);
}

/* *badCertificate (may be NULL): the failure was the server's certificate */
static AcornsslStatus tls_receive(int session, void* buffer, size_t size, int peek, size_t* done, char* message, gboolean* badCertificate)
{
    if (badCertificate)
        *badCertificate = FALSE;
#ifdef GIO_TLS_MBED
    if (use_mbed()) {
        TlsMbedStatus status = tls_mbed_receive(session, buffer, size, peek, done, message);
        if (badCertificate && status == TLS_MBED_BAD_CERTIFICATE)
            *badCertificate = TRUE;
        return from_mbed(status);
    }
#endif
    return acornssl_receive(session, buffer, size, peek, done, message);
}

static AcornsslStatus tls_send(int session, const void* buffer, size_t size, size_t* done, char* message)
{
#ifdef GIO_TLS_MBED
    if (use_mbed())
        return from_mbed(tls_mbed_send(session, buffer, size, done, message));
#endif
    return acornssl_send(session, buffer, size, done, message);
}

static void tls_close(int session)
{
#ifdef GIO_TLS_MBED
    if (use_mbed()) {
        tls_mbed_close(session);
        return;
    }
#endif
    acornssl_close(session);
}

/* The plain socket under the connection, or NULL. */
static GSocket* connection_socket(GioAcornsslConnection* self)
{
    if (!G_IS_SOCKET_CONNECTION(self->baseIOStream))
        return NULL;
    return g_socket_connection_get_socket(G_SOCKET_CONNECTION(self->baseIOStream));
}

/* The name to check the server's certificate against (and send as SNI):
   the host of server-identity, if it has one that isn't an IP address. */
static char* server_name(GioAcornsslConnection* self)
{
    const char* host = NULL;
    if (G_IS_NETWORK_ADDRESS(self->serverIdentity))
        host = g_network_address_get_hostname(G_NETWORK_ADDRESS(self->serverIdentity));
    else if (G_IS_NETWORK_SERVICE(self->serverIdentity))
        host = g_network_service_get_domain(G_NETWORK_SERVICE(self->serverIdentity));
    if (!host || g_hostname_is_ip_address(host))
        return NULL;
    return g_strdup(host);
}

/* A GError for an AcornSSL status that isn't OK. */
static void set_error(GioAcornsslConnection* self, AcornsslStatus status, GError** error)
{
    switch (status) {
    case ACORNSSL_WOULD_BLOCK:
    case ACORNSSL_HANDSHAKING:
        g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_WOULD_BLOCK, "Operation would block");
        break;
    case ACORNSSL_CLOSED:
        g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_CONNECTION_CLOSED, self->message);
        break;
    default:
        g_set_error_literal(error, G_TLS_ERROR, G_TLS_ERROR_MISC, self->message);
        break;
    }
}

/* Start the AcornSSL session, if it hasn't been. */
static gboolean start_session(GioAcornsslConnection* self, GError** error)
{
    if (self->session)
        return TRUE;

    GSocket* socket = connection_socket(self);
    if (!socket) {
        g_set_error_literal(error, G_TLS_ERROR, G_TLS_ERROR_MISC,
            "AcornSSL: TLS needs a socket connection underneath");
        return FALSE;
    }
    char* hostname = server_name(self);
    AcornsslStatus status = tls_open(g_socket_get_fd(socket), hostname, self->advertisedProtocols, &self->session, self->message);
    g_free(hostname);
    if (status != ACORNSSL_OK) {
        g_set_error_literal(error, G_TLS_ERROR, G_TLS_ERROR_UNAVAILABLE, self->message);
        return FALSE;
    }
    return TRUE;
}

/* The server's certificates, once the handshake is over, as GIO's
   peer-certificate (the server's own, whose issuer is the next, and so
   on). Without them WebKit takes an https page's security as unknown, and
   the browser can't show a padlock. AcornSSL doesn't give them out. */
static void take_peer_certificate(GioAcornsslConnection* self)
{
#ifdef GIO_TLS_MBED
    const unsigned char* der[16];
    size_t length[16];
    int n = use_mbed() ? tls_mbed_peer_chain(self->session, der, length, G_N_ELEMENTS(der)) : 0;
    GTlsCertificate* issuer = NULL;
    for (int i = n - 1; i >= 0; i--) {
        GByteArray* bytes = g_byte_array_sized_new(length[i]);
        g_byte_array_append(bytes, der[i], length[i]);
        GTlsCertificate* certificate = g_initable_new(GIO_ACORNSSL_TYPE_CERTIFICATE, NULL, NULL,
            "certificate", bytes, "issuer", issuer, NULL);
        g_byte_array_unref(bytes);
        g_clear_object(&issuer);
        issuer = certificate;
    }
    g_clear_object(&self->peerCertificate);
    self->peerCertificate = issuer;
#endif
}

/* One step of the handshake: TRUE and *finished when it's over; FALSE
   with error if it failed. AcornSSL takes the handshake a step further
   on each call; a 1-byte peek is the simplest call that does nothing
   else. */
static gboolean handshake_step(GioAcornsslConnection* self, gboolean* finished, GError** error)
{
    unsigned char byte;
    size_t got;

    *finished = FALSE;
    if (!start_session(self, error))
        return FALSE;
    gboolean badCertificate;
    AcornsslStatus status = tls_receive(self->session, &byte, 1, TRUE, &got, self->message, &badCertificate);
    if (badCertificate) {
        g_set_error(error, G_TLS_ERROR, G_TLS_ERROR_BAD_CERTIFICATE, "Unacceptable TLS certificate: %s", self->message);
        return FALSE;
    }
    switch (status) {
    case ACORNSSL_OK:          /* data waiting, or the server closed: either way, over */
    case ACORNSSL_WOULD_BLOCK: /* nothing to read yet: over */
        self->handshakeDone = TRUE;
        *finished = TRUE;
        take_peer_certificate(self);
        g_object_notify(G_OBJECT(self), "peer-certificate");
        g_object_notify(G_OBJECT(self), "peer-certificate-errors");
        return TRUE;
    case ACORNSSL_HANDSHAKING:
        return TRUE;
    default:
        g_set_error(error, G_TLS_ERROR, G_TLS_ERROR_HANDSHAKE, "TLS handshake: %s", self->message);
        return FALSE;
    }
}

/* As many handshake steps as fit in HANDSHAKE_BURST_MS (or until it's
   over, or failed). */
static gboolean handshake_burst(GioAcornsslConnection* self, gboolean* finished, GError** error)
{
    if (use_mbed())
        return handshake_step(self, finished, error);
    gint64 end = g_get_monotonic_time() + HANDSHAKE_BURST_MS * 1000;
    do {
        if (!handshake_step(self, finished, error))
            return FALSE;
    } while (!*finished && g_get_monotonic_time() < end);
    return TRUE;
}

/* ---- GTlsConnection's handshake ---- */

static gboolean connection_handshake(GTlsConnection* connection, GCancellable* cancellable, GError** error)
{
    GioAcornsslConnection* self = GIO_ACORNSSL_CONNECTION(connection);
    gint64 deadline = g_get_monotonic_time() + (gint64)HANDSHAKE_TIMEOUT_SECONDS * G_USEC_PER_SEC;

    /* A blocking handshake stops this thread until it's over; on RISC OS's
       main thread that stops the desktop, and with it AcornSSL's question
       about a certificate. libsoup uses the asynchronous one. */
    while (!self->handshakeDone) {
        gboolean finished;
        if (g_cancellable_set_error_if_cancelled(cancellable, error))
            return FALSE;
        if (!handshake_burst(self, &finished, error))
            return FALSE;
        if (finished)
            break;
        if (g_get_monotonic_time() > deadline) {
            g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_TIMED_OUT, "TLS handshake: timed out");
            return FALSE;
        }
        g_usleep(HANDSHAKE_STEP_MS * 1000);
    }
    return TRUE;
}

/* The asynchronous handshake: a step every HANDSHAKE_STEP_MS from the
   caller's main context, so the program (and the desktop) keeps going. */
typedef struct {
    gint64 deadline;
    GSource* timer;
    /* With Mbed TLS the handshake is all in this program, so the next step
       can be taken the moment the server's answer arrives rather than at
       the next tick (a 1-RTT handshake waited up to two ticks, 20 ms, a
       connection; a page opens dozens). The timer stays as the fallback
       (a step that wants to write, or one that used its 40 ms). */
    GSource* readable;
    /* A step calculated on another thread (tls-mbed.c): ready when it's
       over. `readable` isn't there meanwhile: what has arrived can't be
       used yet, and would wake us for nothing. */
    GSource* calculated;
} HandshakeData;

typedef struct {
    GSource source;
    GioAcornsslConnection* connection; /* the task holds it, and this source the task */
} CalculatedSource;

/* (see tls-mbed.c on why the thread doesn't wake the main loop, and why
   that waits here, once each time round, rather than in the Wimp) */
static gboolean calculated_prepare(GSource* source, int* timeout)
{
    *timeout = -1;
#ifdef GIO_TLS_MBED
    switch (tls_mbed_stage(((CalculatedSource*)source)->connection->session)) {
    case TLS_MBED_CALCULATED: *timeout = 0; return TRUE;
    case TLS_MBED_CALCULATING:
        tls_mbed_wait(CALCULATION_WAIT_MS);
        if (tls_mbed_stage(((CalculatedSource*)source)->connection->session) == TLS_MBED_CALCULATED) {
            *timeout = 0;
            return TRUE;
        }
        *timeout = 1;
        break;
    default: break;
    }
#endif
    return FALSE;
}

static gboolean calculated_check(GSource* source)
{
#ifdef GIO_TLS_MBED
    return tls_mbed_stage(((CalculatedSource*)source)->connection->session) == TLS_MBED_CALCULATED;
#else
    return FALSE;
#endif
}

static gboolean calculated_dispatch(GSource* source, GSourceFunc callback, gpointer userData)
{
    return callback(userData);
}

static void handshake_unwatch(HandshakeData* data)
{
    if (data->readable) {
        g_source_destroy(data->readable);
        g_source_unref(data->readable);
        data->readable = NULL;
    }
}

static void handshake_data_stop(HandshakeData* data)
{
    if (data->calculated) {
        g_source_destroy(data->calculated);
        g_source_unref(data->calculated);
        data->calculated = NULL;
    }
    if (data->timer) {
        g_source_destroy(data->timer);
        g_source_unref(data->timer);
        data->timer = NULL;
    }
    handshake_unwatch(data);
}

static void handshake_data_free(HandshakeData* data)
{
    handshake_data_stop(data);
    g_free(data);
}

static gboolean handshake_async_step(GTask* task)
{
    GioAcornsslConnection* self = GIO_ACORNSSL_CONNECTION(g_task_get_source_object(task));
    HandshakeData* data = g_task_get_task_data(task);
    GError* error = NULL;
    gboolean finished;

    if (g_task_return_error_if_cancelled(task))
        return G_SOURCE_REMOVE;
    if (!handshake_burst(self, &finished, &error)) {
        g_task_return_error(task, error);
        return G_SOURCE_REMOVE;
    }
    if (finished) {
        g_task_return_boolean(task, TRUE);
        return G_SOURCE_REMOVE;
    }
    if (g_get_monotonic_time() > data->deadline) {
        g_task_return_new_error(task, G_IO_ERROR, G_IO_ERROR_TIMED_OUT, "TLS handshake: timed out");
        return G_SOURCE_REMOVE;
    }
    return G_SOURCE_CONTINUE;
}

#ifdef GIO_TLS_MBED
static gboolean handshake_readable(GSocket* socket, GIOCondition condition, gpointer userData);
#endif

/* After a step that didn't finish: wait for the calculation, or for the
   server. */
static void handshake_watch(GTask* task)
{
#ifdef GIO_TLS_MBED
    GioAcornsslConnection* self = GIO_ACORNSSL_CONNECTION(g_task_get_source_object(task));
    HandshakeData* data = g_task_get_task_data(task);
    if (!use_mbed() || !data->calculated)
        return;
    if (tls_mbed_stage(self->session) != TLS_MBED_NOT_CALCULATING) {
        handshake_unwatch(data);
        return;
    }
    GSocket* socket = connection_socket(self);
    if (data->readable || !socket)
        return;
    data->readable = g_socket_create_source(socket, G_IO_IN, g_task_get_cancellable(task));
    g_source_set_priority(data->readable, g_task_get_priority(task));
    g_source_set_callback(data->readable, G_SOURCE_FUNC(handshake_readable), g_object_ref(task), g_object_unref);
    g_source_attach(data->readable, g_task_get_context(task));
#endif
}

/* Both sources hold the task; when the handshake is over (either way) both
   go, from whichever one saw it. */
static gboolean handshake_timer(gpointer userData)
{
    GTask* task = G_TASK(g_object_ref(userData));
    HandshakeData* data = g_task_get_task_data(task);
    if (g_task_get_completed(task)) { /* another source saw the end */
        g_object_unref(task);
        return G_SOURCE_REMOVE;
    }
    gboolean again = handshake_async_step(task);
    if (again == G_SOURCE_REMOVE)
        handshake_data_stop(data);
    else
        handshake_watch(task);
    g_object_unref(task);
    return again;
}

#ifdef GIO_TLS_MBED
/* (its source may have been taken away by the step) */
static gboolean handshake_readable(GSocket* socket, GIOCondition condition, gpointer userData)
{
    return handshake_timer(userData);
}
#endif

static void connection_handshake_async(GTlsConnection* connection, int priority, GCancellable* cancellable,
    GAsyncReadyCallback callback, gpointer userData)
{
    GTask* task = g_task_new(connection, cancellable, callback, userData);
    g_task_set_source_tag(task, connection_handshake_async);
    g_task_set_priority(task, priority);

    HandshakeData* data = g_new0(HandshakeData, 1);
    data->deadline = g_get_monotonic_time() + (gint64)HANDSHAKE_TIMEOUT_SECONDS * G_USEC_PER_SEC;
    data->timer = g_timeout_source_new(use_mbed() ? HANDSHAKE_FALLBACK_MS : HANDSHAKE_STEP_MS);
    g_source_set_priority(data->timer, priority);
    /* the task (and so the connection) lives until the timer is gone */
    g_source_set_callback(data->timer, handshake_timer, g_object_ref(task), g_object_unref);
    g_task_set_task_data(task, data, (GDestroyNotify)handshake_data_free);
    g_source_attach(data->timer, g_task_get_context(task));
    if (use_mbed()) {
        static GSourceFuncs functions = { .prepare = calculated_prepare, .check = calculated_check, .dispatch = calculated_dispatch };
        data->calculated = g_source_new(&functions, sizeof(CalculatedSource));
        ((CalculatedSource*)data->calculated)->connection = GIO_ACORNSSL_CONNECTION(connection);
        g_source_set_priority(data->calculated, priority);
        g_source_set_callback(data->calculated, handshake_timer, g_object_ref(task), g_object_unref);
        g_source_attach(data->calculated, g_task_get_context(task));
    }
    /* Start at once rather than at the first tick: the server is waiting,
       and this task may not get another turn for a while. */
    handshake_timer(task);
    g_object_unref(task);
}

static gboolean connection_handshake_finish(GTlsConnection* connection, GAsyncResult* result, GError** error)
{
    g_return_val_if_fail(g_task_is_valid(result, connection), FALSE);
    return g_task_propagate_boolean(G_TASK(result), error);
}

/* ---- reading and writing (used by the streams below) ---- */

/* Read without waiting: bytes read, 0 at the end, or -1 with error
   (G_IO_ERROR_WOULD_BLOCK: nothing yet). */
static gssize connection_receive(GioAcornsslConnection* self, void* buffer, gsize size, gboolean peek, GError** error)
{
    size_t got;
    if (!self->handshakeDone) {
        /* (libsoup always handshakes first; a read before that just
           takes the handshake a step further) */
        gboolean finished;
        if (!handshake_step(self, &finished, error))
            return -1;
        if (!finished) {
            set_error(self, ACORNSSL_HANDSHAKING, error);
            return -1;
        }
    }
    AcornsslStatus status = tls_receive(self->session, buffer, size, peek, &got, self->message, NULL);
    if (status != ACORNSSL_OK) {
        set_error(self, status, error);
        return -1;
    }
    return got;
}

/* Write without waiting: bytes written, or -1 with error. */
static gssize connection_send(GioAcornsslConnection* self, const void* buffer, gsize size, GError** error)
{
    size_t done;
    if (!self->handshakeDone) {
        gboolean finished;
        if (!handshake_step(self, &finished, error))
            return -1;
        if (!finished) {
            set_error(self, ACORNSSL_HANDSHAKING, error);
            return -1;
        }
    }
    AcornsslStatus status = tls_send(self->session, buffer, size, &done, self->message);
    if (status != ACORNSSL_OK) {
        set_error(self, status, error);
        return -1;
    }
    return done;
}

/* Wait until the socket may be readable (or writable), or cancelled. */
static gboolean connection_wait(GioAcornsslConnection* self, GIOCondition condition, GCancellable* cancellable, GError** error)
{
    GSocket* socket = connection_socket(self);
    if (!socket) {
        g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_NOT_CONNECTED, "Not connected");
        return FALSE;
    }
    if (!self->handshakeDone) {
        /* the handshake goes on at its own pace (see connection_handshake) */
        g_usleep(HANDSHAKE_STEP_MS * 1000);
        return !g_cancellable_set_error_if_cancelled(cancellable, error);
    }
    return g_socket_condition_wait(socket, condition, cancellable, error);
}

/* ===================================================================== */
/* The streams                                                            */
/* ===================================================================== */

/* Each stream refers to its connection weakly: the connection owns the
   streams, and a stream outliving it just reports "closed". */

#define GIO_ACORNSSL_TYPE_INPUT_STREAM (gio_acornssl_input_stream_get_type())
G_DECLARE_FINAL_TYPE(GioAcornsslInputStream, gio_acornssl_input_stream, GIO_ACORNSSL, INPUT_STREAM, GInputStream)

struct _GioAcornsslInputStream {
    GInputStream parent;
    GWeakRef connection;
};

static void gio_acornssl_input_stream_pollable_iface_init(GPollableInputStreamInterface*);

G_DEFINE_TYPE_WITH_CODE(GioAcornsslInputStream, gio_acornssl_input_stream, G_TYPE_INPUT_STREAM,
    G_IMPLEMENT_INTERFACE(G_TYPE_POLLABLE_INPUT_STREAM, gio_acornssl_input_stream_pollable_iface_init))

/* The stream's connection (a new reference), or NULL with error. */
static GioAcornsslConnection* stream_connection(GWeakRef* ref, GError** error)
{
    GioAcornsslConnection* connection = g_weak_ref_get(ref);
    if (!connection)
        g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_CLOSED, "Connection is closed");
    return connection;
}

static gssize input_stream_read(GInputStream* stream, void* buffer, gsize count, GCancellable* cancellable, GError** error)
{
    GioAcornsslInputStream* self = GIO_ACORNSSL_INPUT_STREAM(stream);
    GioAcornsslConnection* connection = stream_connection(&self->connection, error);
    gssize result = -1;
    if (!connection)
        return -1;
    for (;;) {
        GError* local = NULL;
        result = connection_receive(connection, buffer, count, FALSE, &local);
        if (result >= 0 || !g_error_matches(local, G_IO_ERROR, G_IO_ERROR_WOULD_BLOCK)) {
            if (local)
                g_propagate_error(error, local);
            break;
        }
        g_error_free(local);
        if (!connection_wait(connection, G_IO_IN, cancellable, error))
            break;
    }
    g_object_unref(connection);
    return result;
}

static gboolean input_stream_close(GInputStream* stream, GCancellable* cancellable, GError** error)
{
    return TRUE; /* closing the connection (the GIOStream) closes the socket */
}

static gboolean input_stream_is_readable(GPollableInputStream* stream)
{
    GioAcornsslInputStream* self = GIO_ACORNSSL_INPUT_STREAM(stream);
    GioAcornsslConnection* connection = g_weak_ref_get(&self->connection);
    if (!connection)
        return TRUE; /* a read will say why */
    unsigned char byte;
    GError* error = NULL;
    gssize got = connection_receive(connection, &byte, 1, TRUE, &error);
    /* readable if there's data, the end, or an error to report */
    gboolean readable = got >= 0 || !g_error_matches(error, G_IO_ERROR, G_IO_ERROR_WOULD_BLOCK);
    g_clear_error(&error);
    g_object_unref(connection);
    return readable;
}

/* "There may be something to read", for as long as the source lives:
   libsoup makes one per HTTP/2 connection, straight after the handshake,
   and keeps it. So it asks each time round: ready when bytes are held here
   already (Mbed TLS may have taken them from the socket with something
   else, the end of the handshake for one), and else when the socket is (its
   child source). AcornSSL holds no bytes it could give: it only says "would
   block" when it has no complete TLS record. */
typedef struct {
    GSource source;
    GWeakRef connection;
} ReadableSource;

static gboolean readable_source_held(GSource* source)
{
#ifdef GIO_TLS_MBED
    GioAcornsslConnection* connection = g_weak_ref_get(&((ReadableSource*)source)->connection);
    gboolean held = !connection || (use_mbed() && tls_mbed_pending(connection->session));
    g_clear_object(&connection);
    return held;
#else
    return FALSE;
#endif
}

static gboolean readable_source_prepare(GSource* source, gint* timeout)
{
    *timeout = -1;
    return readable_source_held(source);
}

static gboolean readable_source_dispatch(GSource* source, GSourceFunc callback, gpointer data)
{
    return G_SOURCE_CONTINUE; /* its parent, the stream's source, does the calling */
}

/* (GIO gives every child source a do-nothing closure, which needs this) */
static gboolean readable_source_closure(gpointer data)
{
    return G_SOURCE_CONTINUE;
}

static void readable_source_finalize(GSource* source)
{
    g_weak_ref_clear(&((ReadableSource*)source)->connection);
}

static GSource* readable_source_new(GioAcornsslConnection* connection)
{
    static GSourceFuncs functions = { readable_source_prepare, readable_source_held, readable_source_dispatch, readable_source_finalize, readable_source_closure, NULL };
    GSource* source = g_source_new(&functions, sizeof(ReadableSource));
    GSource* child = g_socket_create_source(connection_socket(connection), G_IO_IN, NULL);
    g_weak_ref_init(&((ReadableSource*)source)->connection, connection);
    g_source_set_dummy_callback(child);
    g_source_add_child_source(source, child);
    g_source_unref(child);
    return source;
}

static GSource* input_stream_create_source(GPollableInputStream* stream, GCancellable* cancellable)
{
    GioAcornsslInputStream* self = GIO_ACORNSSL_INPUT_STREAM(stream);
    GioAcornsslConnection* connection = g_weak_ref_get(&self->connection);
    GSource* child;
    if (connection && connection->handshakeDone && connection_socket(connection))
        child = readable_source_new(connection);
    else
        child = g_timeout_source_new(HANDSHAKE_STEP_MS); /* handshaking, or closed: try again soon */
    g_clear_object(&connection);
    GSource* source = g_pollable_source_new_full(stream, child, cancellable);
    g_source_unref(child);
    return source;
}

static gssize input_stream_read_nonblocking(GPollableInputStream* stream, void* buffer, gsize count, GError** error)
{
    GioAcornsslInputStream* self = GIO_ACORNSSL_INPUT_STREAM(stream);
    GioAcornsslConnection* connection = stream_connection(&self->connection, error);
    if (!connection)
        return -1;
    gssize result = connection_receive(connection, buffer, count, FALSE, error);
    g_object_unref(connection);
    return result;
}

static void gio_acornssl_input_stream_finalize(GObject* object)
{
    g_weak_ref_clear(&GIO_ACORNSSL_INPUT_STREAM(object)->connection);
    G_OBJECT_CLASS(gio_acornssl_input_stream_parent_class)->finalize(object);
}

static void gio_acornssl_input_stream_class_init(GioAcornsslInputStreamClass* klass)
{
    G_OBJECT_CLASS(klass)->finalize = gio_acornssl_input_stream_finalize;
    G_INPUT_STREAM_CLASS(klass)->read_fn = input_stream_read;
    G_INPUT_STREAM_CLASS(klass)->close_fn = input_stream_close;
}

static void gio_acornssl_input_stream_pollable_iface_init(GPollableInputStreamInterface* iface)
{
    iface->is_readable = input_stream_is_readable;
    iface->create_source = input_stream_create_source;
    iface->read_nonblocking = input_stream_read_nonblocking;
}

static void gio_acornssl_input_stream_init(GioAcornsslInputStream* self)
{
}

#define GIO_ACORNSSL_TYPE_OUTPUT_STREAM (gio_acornssl_output_stream_get_type())
G_DECLARE_FINAL_TYPE(GioAcornsslOutputStream, gio_acornssl_output_stream, GIO_ACORNSSL, OUTPUT_STREAM, GOutputStream)

struct _GioAcornsslOutputStream {
    GOutputStream parent;
    GWeakRef connection;
};

static void gio_acornssl_output_stream_pollable_iface_init(GPollableOutputStreamInterface*);

G_DEFINE_TYPE_WITH_CODE(GioAcornsslOutputStream, gio_acornssl_output_stream, G_TYPE_OUTPUT_STREAM,
    G_IMPLEMENT_INTERFACE(G_TYPE_POLLABLE_OUTPUT_STREAM, gio_acornssl_output_stream_pollable_iface_init))

static gssize output_stream_write(GOutputStream* stream, const void* buffer, gsize count, GCancellable* cancellable, GError** error)
{
    GioAcornsslOutputStream* self = GIO_ACORNSSL_OUTPUT_STREAM(stream);
    GioAcornsslConnection* connection = stream_connection(&self->connection, error);
    gssize result = -1;
    if (!connection)
        return -1;
    for (;;) {
        GError* local = NULL;
        result = connection_send(connection, buffer, count, &local);
        if (result >= 0 || !g_error_matches(local, G_IO_ERROR, G_IO_ERROR_WOULD_BLOCK)) {
            if (local)
                g_propagate_error(error, local);
            break;
        }
        g_error_free(local);
        if (!connection_wait(connection, G_IO_OUT, cancellable, error))
            break;
    }
    g_object_unref(connection);
    return result;
}

static gboolean output_stream_close(GOutputStream* stream, GCancellable* cancellable, GError** error)
{
    return TRUE; /* closing the connection (the GIOStream) closes the socket */
}

static gboolean output_stream_is_writable(GPollableOutputStream* stream)
{
    GioAcornsslOutputStream* self = GIO_ACORNSSL_OUTPUT_STREAM(stream);
    GioAcornsslConnection* connection = g_weak_ref_get(&self->connection);
    if (!connection)
        return TRUE; /* a write will say why */
    GSocket* socket = connection_socket(connection);
    gboolean writable = connection->handshakeDone && socket && (g_socket_condition_check(socket, G_IO_OUT) & G_IO_OUT);
    g_object_unref(connection);
    return writable;
}

static GSource* output_stream_create_source(GPollableOutputStream* stream, GCancellable* cancellable)
{
    GioAcornsslOutputStream* self = GIO_ACORNSSL_OUTPUT_STREAM(stream);
    GioAcornsslConnection* connection = g_weak_ref_get(&self->connection);
    GSource* child;
    if (connection && connection->handshakeDone && connection_socket(connection))
        child = g_socket_create_source(connection_socket(connection), G_IO_OUT, NULL);
    else
        child = g_timeout_source_new(HANDSHAKE_STEP_MS);
    g_clear_object(&connection);
    GSource* source = g_pollable_source_new_full(stream, child, cancellable);
    g_source_unref(child);
    return source;
}

static gssize output_stream_write_nonblocking(GPollableOutputStream* stream, const void* buffer, gsize count, GError** error)
{
    GioAcornsslOutputStream* self = GIO_ACORNSSL_OUTPUT_STREAM(stream);
    GioAcornsslConnection* connection = stream_connection(&self->connection, error);
    if (!connection)
        return -1;
    gssize result = connection_send(connection, buffer, count, error);
    g_object_unref(connection);
    return result;
}

static void gio_acornssl_output_stream_finalize(GObject* object)
{
    g_weak_ref_clear(&GIO_ACORNSSL_OUTPUT_STREAM(object)->connection);
    G_OBJECT_CLASS(gio_acornssl_output_stream_parent_class)->finalize(object);
}

static void gio_acornssl_output_stream_class_init(GioAcornsslOutputStreamClass* klass)
{
    G_OBJECT_CLASS(klass)->finalize = gio_acornssl_output_stream_finalize;
    G_OUTPUT_STREAM_CLASS(klass)->write_fn = output_stream_write;
    G_OUTPUT_STREAM_CLASS(klass)->close_fn = output_stream_close;
}

static void gio_acornssl_output_stream_pollable_iface_init(GPollableOutputStreamInterface* iface)
{
    iface->is_writable = output_stream_is_writable;
    iface->create_source = output_stream_create_source;
    iface->write_nonblocking = output_stream_write_nonblocking;
}

static void gio_acornssl_output_stream_init(GioAcornsslOutputStream* self)
{
}

/* ===================================================================== */
/* The connection as a GIOStream, and its properties                      */
/* ===================================================================== */

static GInputStream* connection_get_input_stream(GIOStream* stream)
{
    return GIO_ACORNSSL_CONNECTION(stream)->input;
}

static GOutputStream* connection_get_output_stream(GIOStream* stream)
{
    return GIO_ACORNSSL_CONNECTION(stream)->output;
}

static gboolean connection_close(GIOStream* stream, GCancellable* cancellable, GError** error)
{
    GioAcornsslConnection* self = GIO_ACORNSSL_CONNECTION(stream);
    if (self->session) {
        tls_close(self->session);
        self->session = 0;
    }
    return g_io_stream_close(self->baseIOStream, cancellable, error);
}

enum {
    PROP_0,
    /* GTlsConnection's */
    PROP_BASE_IO_STREAM,
    PROP_REQUIRE_CLOSE_NOTIFY,
    PROP_REHANDSHAKE_MODE,
    PROP_USE_SYSTEM_CERTDB,
    PROP_DATABASE,
    PROP_INTERACTION,
    PROP_CERTIFICATE,
    PROP_PEER_CERTIFICATE,
    PROP_PEER_CERTIFICATE_ERRORS,
    PROP_ADVERTISED_PROTOCOLS,
    PROP_NEGOTIATED_PROTOCOL,
    PROP_PROTOCOL_VERSION,
    PROP_CIPHERSUITE_NAME,
    /* GTlsClientConnection's */
    PROP_VALIDATION_FLAGS,
    PROP_SERVER_IDENTITY,
    PROP_USE_SSL3,
    PROP_ACCEPTED_CAS,
};

/* What the server chose of advertised-protocols (GLib asks here, not the property) */
static const char* connection_negotiated_protocol(GTlsConnection* connection)
{
#ifdef GIO_TLS_MBED
    GioAcornsslConnection* self = GIO_ACORNSSL_CONNECTION(connection);
    if (self->handshakeDone && self->session && use_mbed())
        return tls_mbed_protocol(self->session);
#endif
    return NULL; /* AcornSSL has no ALPN */
}

static void connection_get_property(GObject* object, guint id, GValue* value, GParamSpec* pspec)
{
    GioAcornsslConnection* self = GIO_ACORNSSL_CONNECTION(object);
    switch (id) {
    case PROP_BASE_IO_STREAM: g_value_set_object(value, self->baseIOStream); break;
    case PROP_REQUIRE_CLOSE_NOTIFY: g_value_set_boolean(value, self->requireCloseNotify); break;
    case PROP_REHANDSHAKE_MODE: g_value_set_enum(value, self->rehandshakeMode); break;
    case PROP_USE_SYSTEM_CERTDB: g_value_set_boolean(value, self->useSystemCertdb); break;
    case PROP_DATABASE: g_value_set_object(value, self->database); break;
    case PROP_INTERACTION: g_value_set_object(value, self->interaction); break;
    case PROP_CERTIFICATE: g_value_set_object(value, self->certificate); break;
    case PROP_PEER_CERTIFICATE: g_value_set_object(value, self->peerCertificate); break; /* NULL with AcornSSL: it keeps it */
    case PROP_PEER_CERTIFICATE_ERRORS: g_value_set_flags(value, 0); break; /* AcornSSL checked it */
    case PROP_ADVERTISED_PROTOCOLS: g_value_set_boxed(value, self->advertisedProtocols); break;
    case PROP_NEGOTIATED_PROTOCOL: g_value_set_string(value, connection_negotiated_protocol(G_TLS_CONNECTION(object))); break;
    case PROP_PROTOCOL_VERSION: g_value_set_enum(value, G_TLS_PROTOCOL_VERSION_UNKNOWN); break;
    case PROP_CIPHERSUITE_NAME: g_value_set_string(value, NULL); break;
    case PROP_VALIDATION_FLAGS: g_value_set_flags(value, self->validationFlags); break;
    case PROP_SERVER_IDENTITY: g_value_set_object(value, self->serverIdentity); break;
    case PROP_USE_SSL3: g_value_set_boolean(value, self->useSSL3); break;
    case PROP_ACCEPTED_CAS: g_value_set_pointer(value, NULL); break;
    default: G_OBJECT_WARN_INVALID_PROPERTY_ID(object, id, pspec); break;
    }
}

static void connection_set_property(GObject* object, guint id, const GValue* value, GParamSpec* pspec)
{
    GioAcornsslConnection* self = GIO_ACORNSSL_CONNECTION(object);
    switch (id) {
    case PROP_BASE_IO_STREAM: g_set_object(&self->baseIOStream, g_value_get_object(value)); break;
    case PROP_REQUIRE_CLOSE_NOTIFY: self->requireCloseNotify = g_value_get_boolean(value); break;
    case PROP_REHANDSHAKE_MODE: self->rehandshakeMode = g_value_get_enum(value); break;
    case PROP_USE_SYSTEM_CERTDB: self->useSystemCertdb = g_value_get_boolean(value); break;
    case PROP_DATABASE: g_set_object(&self->database, g_value_get_object(value)); break;
    case PROP_INTERACTION: g_set_object(&self->interaction, g_value_get_object(value)); break;
    case PROP_CERTIFICATE: g_set_object(&self->certificate, g_value_get_object(value)); break;
    case PROP_ADVERTISED_PROTOCOLS:
        g_strfreev(self->advertisedProtocols);
        self->advertisedProtocols = g_value_dup_boxed(value);
        break;
    case PROP_VALIDATION_FLAGS: self->validationFlags = g_value_get_flags(value); break;
    case PROP_SERVER_IDENTITY: g_set_object(&self->serverIdentity, g_value_get_object(value)); break;
    case PROP_USE_SSL3: self->useSSL3 = g_value_get_boolean(value); break;
    default: G_OBJECT_WARN_INVALID_PROPERTY_ID(object, id, pspec); break;
    }
}

static gboolean connection_initable_init(GInitable* initable, GCancellable* cancellable, GError** error)
{
    GioAcornsslConnection* self = GIO_ACORNSSL_CONNECTION(initable);
    if (!connection_socket(self)) {
        g_set_error_literal(error, G_TLS_ERROR, G_TLS_ERROR_UNAVAILABLE,
            "AcornSSL: TLS needs a socket connection underneath");
        return FALSE;
    }
    GioAcornsslInputStream* input = g_object_new(GIO_ACORNSSL_TYPE_INPUT_STREAM, NULL);
    g_weak_ref_init(&input->connection, self);
    self->input = G_INPUT_STREAM(input);
    GioAcornsslOutputStream* output = g_object_new(GIO_ACORNSSL_TYPE_OUTPUT_STREAM, NULL);
    g_weak_ref_init(&output->connection, self);
    self->output = G_OUTPUT_STREAM(output);
    return TRUE;
}

static void connection_copy_session_state(GTlsClientConnection* connection, GTlsClientConnection* source)
{
    /* AcornSSL doesn't resume sessions */
}

static void connection_finalize(GObject* object)
{
    GioAcornsslConnection* self = GIO_ACORNSSL_CONNECTION(object);
    if (self->session)
        tls_close(self->session);
    g_clear_object(&self->input);
    g_clear_object(&self->output);
    g_clear_object(&self->baseIOStream);
    g_clear_object(&self->serverIdentity);
    g_clear_object(&self->database);
    g_clear_object(&self->interaction);
    g_clear_object(&self->certificate);
    g_clear_object(&self->peerCertificate);
    g_strfreev(self->advertisedProtocols);
    G_OBJECT_CLASS(gio_acornssl_connection_parent_class)->finalize(object);
}

static void gio_acornssl_connection_class_init(GioAcornsslConnectionClass* klass)
{
    GObjectClass* objectClass = G_OBJECT_CLASS(klass);
    GIOStreamClass* streamClass = G_IO_STREAM_CLASS(klass);
    GTlsConnectionClass* tlsClass = G_TLS_CONNECTION_CLASS(klass);

    objectClass->get_property = connection_get_property;
    objectClass->set_property = connection_set_property;
    objectClass->finalize = connection_finalize;

    streamClass->get_input_stream = connection_get_input_stream;
    streamClass->get_output_stream = connection_get_output_stream;
    streamClass->close_fn = connection_close;

    tlsClass->handshake = connection_handshake;
    tlsClass->handshake_async = connection_handshake_async;
    tlsClass->get_negotiated_protocol = connection_negotiated_protocol;
    tlsClass->handshake_finish = connection_handshake_finish;

    g_object_class_override_property(objectClass, PROP_BASE_IO_STREAM, "base-io-stream");
    g_object_class_override_property(objectClass, PROP_REQUIRE_CLOSE_NOTIFY, "require-close-notify");
    g_object_class_override_property(objectClass, PROP_REHANDSHAKE_MODE, "rehandshake-mode");
    g_object_class_override_property(objectClass, PROP_USE_SYSTEM_CERTDB, "use-system-certdb");
    g_object_class_override_property(objectClass, PROP_DATABASE, "database");
    g_object_class_override_property(objectClass, PROP_INTERACTION, "interaction");
    g_object_class_override_property(objectClass, PROP_CERTIFICATE, "certificate");
    g_object_class_override_property(objectClass, PROP_PEER_CERTIFICATE, "peer-certificate");
    g_object_class_override_property(objectClass, PROP_PEER_CERTIFICATE_ERRORS, "peer-certificate-errors");
    g_object_class_override_property(objectClass, PROP_ADVERTISED_PROTOCOLS, "advertised-protocols");
    g_object_class_override_property(objectClass, PROP_NEGOTIATED_PROTOCOL, "negotiated-protocol");
    g_object_class_override_property(objectClass, PROP_PROTOCOL_VERSION, "protocol-version");
    g_object_class_override_property(objectClass, PROP_CIPHERSUITE_NAME, "ciphersuite-name");
    g_object_class_override_property(objectClass, PROP_VALIDATION_FLAGS, "validation-flags");
    g_object_class_override_property(objectClass, PROP_SERVER_IDENTITY, "server-identity");
    g_object_class_override_property(objectClass, PROP_USE_SSL3, "use-ssl3");
    g_object_class_override_property(objectClass, PROP_ACCEPTED_CAS, "accepted-cas");
}

static void gio_acornssl_connection_client_iface_init(GTlsClientConnectionInterface* iface)
{
    iface->copy_session_state = connection_copy_session_state;
}

static void gio_acornssl_connection_initable_iface_init(GInitableIface* iface)
{
    iface->init = connection_initable_init;
}

static void gio_acornssl_connection_init(GioAcornsslConnection* self)
{
    self->requireCloseNotify = TRUE;
    self->useSystemCertdb = TRUE;
    self->validationFlags = G_TLS_CERTIFICATE_VALIDATE_ALL;
}

/* ===================================================================== */
/* The backend                                                            */
/* ===================================================================== */

#define GIO_ACORNSSL_TYPE_BACKEND (gio_acornssl_backend_get_type())
G_DECLARE_FINAL_TYPE(GioAcornsslBackend, gio_acornssl_backend, GIO_ACORNSSL, BACKEND, GObject)

struct _GioAcornsslBackend {
    GObject parent;
};

static void gio_acornssl_backend_iface_init(GTlsBackendInterface*);

G_DEFINE_TYPE_WITH_CODE(GioAcornsslBackend, gio_acornssl_backend, G_TYPE_OBJECT,
    G_IMPLEMENT_INTERFACE(G_TYPE_TLS_BACKEND, gio_acornssl_backend_iface_init))

static gboolean backend_supports_tls(GTlsBackend* backend)
{
    return TRUE;
}

static GType backend_get_client_connection_type(void)
{
    return GIO_ACORNSSL_TYPE_CONNECTION;
}

/* Servers and certificate databases aren't available (a client only).
   Nothing in the browser makes them; GIO's constructors for them would
   fail with a critical warning. */
static GType backend_get_unavailable_type(void)
{
    return G_TYPE_INVALID;
}

static void gio_acornssl_backend_class_init(GioAcornsslBackendClass* klass)
{
}

static GType backend_get_certificate_type(void)
{
    return GIO_ACORNSSL_TYPE_CERTIFICATE;
}

static void gio_acornssl_backend_iface_init(GTlsBackendInterface* iface)
{
    iface->supports_tls = backend_supports_tls;
    iface->get_client_connection_type = backend_get_client_connection_type;
    iface->get_certificate_type = backend_get_certificate_type;
    iface->get_server_connection_type = backend_get_unavailable_type;
    iface->get_file_database_type = backend_get_unavailable_type;
}

static void gio_acornssl_backend_init(GioAcornsslBackend* self)
{
}

void gio_acornssl_register(void)
{
    /* GIO registers its extension points when it first needs one; this
       may be sooner, so make sure the TLS backend's exists (registering
       it again just returns it). */
    GIOExtensionPoint* point = g_io_extension_point_register(G_TLS_BACKEND_EXTENSION_POINT_NAME);
    g_io_extension_point_set_required_type(point, G_TYPE_TLS_BACKEND);
    g_io_extension_point_implement(G_TLS_BACKEND_EXTENSION_POINT_NAME, GIO_ACORNSSL_TYPE_BACKEND, "acornssl", 100);
}
