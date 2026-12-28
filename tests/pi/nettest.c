/*
 * nettest.c - where a secure connection's time goes on RISC OS, measured
 * outside the browser: the name lookup, the connection, the TLS handshake
 * and a page fetched through the AcornSSL module (as Strada does it) and
 * through Mbed TLS inside the program; the same ciphers' speed inside the
 * program; small files written to the scrap directory; and an SQLite
 * database made, closed and opened again there.
 *
 *   NetTest [host [proxy-address proxy-port]]     (default www.bbc.co.uk)
 *
 * With a proxy (a numeric address: the test machine has no name lookups)
 * the connection is a CONNECT tunnel through it.
 *
 * Prints to the screen and to <Wimp$ScrapDir>.NetTest.
 *
 * Copyright (c) 2026 Andrew Youll. LGPL-2.1-or-later, as WebKitGTK.
 */
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/stat.h>

#include <kernel.h>
#include <sqlite3.h>
#include <mbedtls/aes.h>
#include <mbedtls/chachapoly.h>
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <mbedtls/gcm.h>
#include <mbedtls/sha256.h>
#include <mbedtls/ssl.h>
#include <mbedtls/x509_crt.h>
#include <psa/crypto.h>

#include "acornssl.h"
#include "tls-mbed.h"

static FILE *out;

static void say(const char *format, ...)
{
    va_list a;
    va_start(a, format); vprintf(format, a); va_end(a);
    fflush(stdout);
    if (out) { va_start(a, format); vfprintf(out, format, a); va_end(a); fflush(out); }
}

static double now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000.0 + t.tv_nsec / 1e6;
}

/* How fast the processor is running: the Portable module's figures, and
   a fixed piece of arithmetic timed (the same work each time, so two
   runs can be compared whatever the module says). */
__attribute__((noinline)) static void speed(const char *when)
{
    _kernel_swi_regs r;
    volatile unsigned x = 1;
    double t;
    int now = -1, low = -1, high = -1, setting = -1;

    r.r[0] = 0;
    if (!_kernel_swi(0x42FCE | 0x20000, &r, &r)) now = r.r[0];          /* Portable_Speed2 0 */
    r.r[0] = 1;
    if (!_kernel_swi(0x42FCE | 0x20000, &r, &r)) { low = r.r[0]; high = r.r[1]; }
    r.r[0] = 0; r.r[1] = -1;
    if (!_kernel_swi(0x42FC0 | 0x20000, &r, &r)) setting = r.r[0];      /* Portable_Speed, read only */
    t = now_ms();
    for (unsigned i = 0; i < 20000000u; i++) x = x * 1664525u + 1013904223u;
    t = now_ms() - t;
    say("Processor %s: ", when);
    if (now < 0) say("the Portable module doesn't say"); else say("%d MHz (it can do %d to %d; speed setting %d: 0 fast, 1 slow)", now, low, high, setting);
    say("; 20 million steps took %.0f ms\n", t);
}

/* Calls of one kind: how many, their total and the longest */
typedef struct { int n; double total, longest; } Calls;
static void note(Calls *c, double started)
{
    double d = now_ms() - started;
    c->n++; c->total += d; if (d > c->longest) c->longest = d;
}

static const char *s_proxy; /* numeric address, or NULL */
static int s_proxyPort;

static int connect_to(const char *host, int port, struct in_addr *address, double *took)
{
    struct in_addr via;
    int hostPort = port;
    struct sockaddr_in sa;
    double t = now_ms();
    int s = socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0) { say("  socket: %s\n", strerror(errno)); return -1; }
    memset(&sa, 0, sizeof sa);
    if (s_proxy) { inet_aton(s_proxy, &via); address = &via; port = s_proxyPort; }
    sa.sin_family = AF_INET; sa.sin_port = htons(port); sa.sin_addr = *address;
    if (connect(s, (struct sockaddr *)&sa, sizeof sa) < 0) {
        say("  connect to %s: %s\n", host, strerror(errno)); close(s); return -1;
    }
    if (s_proxy) {
        char text[512];
        int n = snprintf(text, sizeof text, "CONNECT %s:%d HTTP/1.1\r\nHost: %s:%d\r\n\r\n", host, hostPort, host, hostPort), got = 0;
        write(s, text, n);
        /* the answer, a byte at a time up to its blank line */
        while (got < (int)sizeof text - 1 && read(s, text + got, 1) == 1) {
            text[++got] = 0;
            if (got >= 4 && !strcmp(text + got - 4, "\r\n\r\n")) break;
        }
        if (!strstr(text, " 200")) { say("  the proxy said: %.60s\n", text); close(s); return -1; }
    }
    *took = now_ms() - t;
    return s;
}

static int request(char *buffer, size_t size, const char *host)
{
    return snprintf(buffer, size, "GET / HTTP/1.1\r\nHost: %s\r\nUser-Agent: NetTest\r\nAccept-Encoding: identity\r\nConnection: close\r\n\r\n", host);
}

/* One page through the AcornSSL module, called as gio-acornssl calls it */
__attribute__((noinline)) static void by_acornssl(const char *host, struct in_addr *address)
{
    char message[ACORNSSL_MESSAGE_SIZE] = "", text[512], *buffer = malloc(65536);
    Calls open = {0}, shake = {0}, send = {0}, receive = {0}, empty = {0}, end = {0};
    double connectTook = 0, t, started, firstByte = 0;
    size_t done, sent = 0, got = 0;
    int session, length, s;
    AcornsslStatus st;

    s = connect_to(host, 443, address, &connectTook);
    if (s < 0) return;
    started = now_ms();
    t = now_ms();
    st = acornssl_open(acornssl_socket_handle(s), host, &session, message);
    note(&open, t);
    if (st != ACORNSSL_OK) { say("  AcornSSL: %s\n", message); close(s); return; }
    length = request(text, sizeof text, host);
    while (sent < (size_t)length) {
        t = now_ms();
        st = acornssl_send(session, text + sent, length - sent, &done, message);
        if (st == ACORNSSL_OK) { note(&send, t); sent += done; continue; }
        note(&shake, t);
        if (st == ACORNSSL_HANDSHAKING || st == ACORNSSL_WOULD_BLOCK) {
            if (now_ms() - started > 30000) { say("  AcornSSL: no handshake in 30 s\n"); goto out; }
            usleep(1000); continue;
        }
        say("  AcornSSL send: %s\n", message); goto out;
    }
    for (;;) {
        t = now_ms();
        st = acornssl_receive(session, buffer, 65536, 0, &done, message);
        if (st == ACORNSSL_OK) {
            note(&receive, t);
            if (!done) break;
            if (!got) firstByte = now_ms() - started;
            got += done; continue;
        }
        note(&empty, t);
        if (st == ACORNSSL_HANDSHAKING || st == ACORNSSL_WOULD_BLOCK) {
            if (now_ms() - started > 30000) { say("  AcornSSL: gave up after 30 s\n"); break; }
            usleep(1000); continue;
        }
        if (st != ACORNSSL_CLOSED) say("  AcornSSL receive: %s\n", message);
        break;
    }
out:
    t = now_ms(); acornssl_close(session); note(&end, t);
    close(s);
    say("  connect %.1f ms; whole fetch %.1f ms, first byte after %.1f ms, %u bytes\n", connectTook, now_ms() - started, firstByte, (unsigned)got);
    say("  inside AcornSSL: open %.1f ms; handshake calls %d, %.1f ms in all, longest %.1f ms; send %d, %.1f ms; receive with data %d, %.1f ms in all, longest %.1f ms; receive with nothing %d, %.1f ms in all, longest %.1f ms; close %.1f ms\n",
        open.total, shake.n, shake.total, shake.longest, send.n, send.total, receive.n, receive.total, receive.longest, empty.n, empty.total, empty.longest, end.total);
    free(buffer);
}

/* Mbed TLS's socket calls on a UnixLib descriptor */
static int tls_send(void *ctx, const unsigned char *b, size_t n)
{
    int r = write(*(int *)ctx, b, n);
    return r < 0 ? MBEDTLS_ERR_SSL_INTERNAL_ERROR : r;
}
static int tls_receive(void *ctx, unsigned char *b, size_t n)
{
    int r = read(*(int *)ctx, b, n);
    return r < 0 ? MBEDTLS_ERR_SSL_INTERNAL_ERROR : r;
}
static double s_waiting; /* time inside read(): waiting for the server */
static int tls_receive_timed(void *ctx, unsigned char *b, size_t n)
{
    double t = now_ms(); int r = tls_receive(ctx, b, n); s_waiting += now_ms() - t; return r;
}

/* One page through tls-mbed.c, the browser's own use of Mbed TLS: a
   non-blocking socket, the handshake inside the first calls, reading by
   peeking first as GIO does. name: what the certificate must be for. */
__attribute__((noinline)) static void by_browser_tls(const char *host, const char *name, struct in_addr *address)
{
    char message[TLS_MBED_MESSAGE_SIZE] = "", text[512], *buffer = malloc(65536);
    Calls shake = {0}, receive = {0}, empty = {0};
    double connectTook = 0, t, started, firstByte = 0;
    size_t done, sent = 0, got = 0;
    int session, length, s;
    TlsMbedStatus st;

    s = connect_to(host, 443, address, &connectTook);
    if (s < 0) return;
    fcntl(s, F_SETFL, fcntl(s, F_GETFL) | O_NONBLOCK);
    started = now_ms();
    st = tls_mbed_open(s, name, TLS_MBED_OFFER_NOTHING, &session, message);
    if (st != TLS_MBED_OK) { say("  open: %s\n", message); close(s); return; }
    length = request(text, sizeof text, host);
    while (sent < (size_t)length) {
        t = now_ms();
        st = tls_mbed_send(session, text + sent, length - sent, &done, message);
        if (st == TLS_MBED_OK) { sent += done; continue; }
        note(&shake, t);
        if (st == TLS_MBED_HANDSHAKING || st == TLS_MBED_WOULD_BLOCK) {
            if (now_ms() - started > 30000) { say("  no handshake in 30 s\n"); goto out; }
            usleep(1000); continue;
        }
        say("  %s: %s\n", st == TLS_MBED_BAD_CERTIFICATE ? "certificate refused (status BAD_CERTIFICATE)" : "send failed", message);
        goto out;
    }
    for (;;) {
        unsigned char byte;
        t = now_ms();
        st = tls_mbed_receive(session, &byte, 1, 1, &done, message); /* the peek */
        if (st == TLS_MBED_OK)
            st = tls_mbed_receive(session, buffer, 65536, 0, &done, message);
        if (st == TLS_MBED_OK) {
            note(&receive, t);
            if (!done) break;
            if (!got) firstByte = now_ms() - started;
            got += done; continue;
        }
        note(&empty, t);
        if (st == TLS_MBED_WOULD_BLOCK) {
            if (now_ms() - started > 30000) { say("  gave up after 30 s\n"); break; }
            usleep(1000); continue;
        }
        if (st != TLS_MBED_CLOSED) say("  receive: %s\n", message);
        break;
    }
    say("  connect %.1f ms; whole fetch %.1f ms, first byte after %.1f ms, %u bytes; %s\n", connectTook, now_ms() - started, firstByte, (unsigned)got, tls_mbed_cipher(session) ? tls_mbed_cipher(session) : "?");
    say("  handshake calls %d, %.1f ms in all, longest %.1f ms; receive with data %d, %.1f ms in all, longest %.1f ms; receive with nothing %d, %.1f ms in all, longest %.2f ms\n",
        shake.n, shake.total, shake.longest, receive.n, receive.total, receive.longest, empty.n, empty.total, empty.longest);
out:
    tls_mbed_close(session);
    close(s); free(buffer);
}

static mbedtls_x509_crt s_authorities;
static int s_haveAuthorities;

/* One page through Mbed TLS inside the program */
__attribute__((noinline)) static void by_mbedtls(const char *host, struct in_addr *address, mbedtls_ctr_drbg_context *random)
{
    static mbedtls_ssl_context ssl;
    static mbedtls_ssl_config conf;
    char text[512];
    unsigned char *buffer = malloc(65536);
    double connectTook = 0, started, shake, firstByte = 0, waitShake;
    size_t got = 0;
    int s, r, length;

    s = connect_to(host, 443, address, &connectTook);
    if (s < 0) return;
    started = now_ms(); s_waiting = 0;
    mbedtls_ssl_init(&ssl); mbedtls_ssl_config_init(&conf);
    mbedtls_ssl_config_defaults(&conf, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT);
    mbedtls_ssl_conf_rng(&conf, mbedtls_ctr_drbg_random, random);
    if (s_haveAuthorities) {
        mbedtls_ssl_conf_ca_chain(&conf, &s_authorities, NULL);
        mbedtls_ssl_conf_authmode(&conf, MBEDTLS_SSL_VERIFY_OPTIONAL);
    } else
        mbedtls_ssl_conf_authmode(&conf, MBEDTLS_SSL_VERIFY_NONE);
    mbedtls_ssl_setup(&ssl, &conf);
    mbedtls_ssl_set_hostname(&ssl, host);
    mbedtls_ssl_set_bio(&ssl, &s, tls_send, tls_receive_timed, NULL);
    while ((r = mbedtls_ssl_handshake(&ssl)) != 0)
        if (r != MBEDTLS_ERR_SSL_WANT_READ && r != MBEDTLS_ERR_SSL_WANT_WRITE) { say("  Mbed TLS handshake: -0x%04x\n", -r); goto out; }
    shake = now_ms() - started; waitShake = s_waiting;
    length = request(text, sizeof text, host);
    mbedtls_ssl_write(&ssl, (unsigned char *)text, length);
    for (;;) {
        r = mbedtls_ssl_read(&ssl, buffer, 65536);
        if (r == MBEDTLS_ERR_SSL_WANT_READ || r == MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET) continue;
        if (r <= 0) break;
        if (!got) firstByte = now_ms() - started;
        got += r;
    }
    say("  connect %.1f ms; whole fetch %.1f ms, first byte after %.1f ms, %u bytes\n", connectTook, now_ms() - started, firstByte, (unsigned)got);
    say("  handshake %.1f ms, of which %.1f ms waiting for the server and %.1f ms the program's own work; %s, %s; certificate %s\n",
        shake, waitShake, shake - waitShake, mbedtls_ssl_get_version(&ssl), mbedtls_ssl_get_ciphersuite(&ssl),
        !s_haveAuthorities ? "not checked (no authorities read)" : mbedtls_ssl_get_verify_result(&ssl) ? "NOT accepted" : "accepted");
    say("  after the handshake: %.1f ms, of which %.1f ms waiting for the server\n", now_ms() - started - shake, s_waiting - waitShake);
out:
    mbedtls_ssl_free(&ssl); mbedtls_ssl_config_free(&conf);
    close(s); free(buffer);
}

__attribute__((noinline)) static void authorities(void)
{
    static const char *const places[] = {
        "InetDBase:CertData",
        "/<CaCertificates$Dir>/ca-certificates,crt",
        "/<CaCertificates$Dir>/ca-certificates.crt",
        "<CaCertificates$Dir>.ca-certificates",
        "CaCertificates:ca-certificates",
        NULL };
    mbedtls_x509_crt_init(&s_authorities);
    for (int i = 0; places[i]; i++) {
        mbedtls_x509_crt list;
        double t = now_ms();
        int r, n = 0;
        mbedtls_x509_crt_init(&list);
        r = mbedtls_x509_crt_parse_file(&list, places[i]);
        for (mbedtls_x509_crt *c = &list; c && c->raw.p; c = c->next) n++;
        say("  %s: %d certificates read in %.1f ms%s\n", places[i], n, now_ms() - t, r < 0 && !n ? " (not there, or not readable)" : r ? " (some not understood)" : "");
        mbedtls_x509_crt_free(&list);
        if (n && !s_haveAuthorities) {
            mbedtls_x509_crt_parse_file(&s_authorities, places[i]);
            s_haveAuthorities = 1;
        }
    }
}

/* MB/s of one cipher over 16 KB records, for about a quarter of a second */
__attribute__((noinline)) static void ciphers(void)
{
    static unsigned char in[16384], outb[16384 + 16], tag[16];
    unsigned char key[32] = {1, 2, 3}, iv[12] = {4, 5, 6};
    static mbedtls_gcm_context gcm; /* static: its tables are 4 KB */
    static mbedtls_chachapoly_context cc;
    double t; int n;

    mbedtls_gcm_init(&gcm); mbedtls_gcm_setkey(&gcm, MBEDTLS_CIPHER_ID_AES, key, 128);
    for (n = 0, t = now_ms(); now_ms() - t < 250; n++)
        mbedtls_gcm_crypt_and_tag(&gcm, MBEDTLS_GCM_ENCRYPT, sizeof in, iv, 12, NULL, 0, in, outb, 16, tag);
    say("  AES-128-GCM %.1f MB/s", n * 16384 / 1048576.0 / ((now_ms() - t) / 1000));
    mbedtls_gcm_setkey(&gcm, MBEDTLS_CIPHER_ID_AES, key, 256);
    for (n = 0, t = now_ms(); now_ms() - t < 250; n++)
        mbedtls_gcm_crypt_and_tag(&gcm, MBEDTLS_GCM_ENCRYPT, sizeof in, iv, 12, NULL, 0, in, outb, 16, tag);
    say(", AES-256-GCM %.1f MB/s", n * 16384 / 1048576.0 / ((now_ms() - t) / 1000));
    mbedtls_gcm_free(&gcm);
    mbedtls_chachapoly_init(&cc); mbedtls_chachapoly_setkey(&cc, key);
    for (n = 0, t = now_ms(); now_ms() - t < 250; n++)
        mbedtls_chachapoly_encrypt_and_tag(&cc, sizeof in, iv, NULL, 0, in, outb, tag);
    say(", ChaCha20-Poly1305 %.1f MB/s", n * 16384 / 1048576.0 / ((now_ms() - t) / 1000));
    mbedtls_chachapoly_free(&cc);
    for (n = 0, t = now_ms(); now_ms() - t < 250; n++)
        mbedtls_sha256(in, sizeof in, outb, 0);
    say(", SHA-256 %.1f MB/s (Mbed TLS %s, plain C)\n", n * 16384 / 1048576.0 / ((now_ms() - t) / 1000), MBEDTLS_VERSION_STRING);
}

__attribute__((noinline)) static void files(const char *folder)
{
    static char block[8192];
    char name[512];
    Calls make = {0}, put = {0}, shut = {0}, reread = {0}, remove_ = {0};
    double t;

    memset(block, 'x', sizeof block);
    for (int i = 0; i < 100; i++) {
        int fd;
        snprintf(name, sizeof name, "%s/file%03d", folder, i);
        t = now_ms();
        fd = open(name, O_WRONLY | O_CREAT | O_TRUNC, 0666);
        if (fd < 0) { say("  %s: %s\n", name, strerror(errno)); return; }
        note(&make, t);
        t = now_ms(); if (write(fd, block, sizeof block) != sizeof block) say("  %s: short write\n", name); note(&put, t);
        t = now_ms(); close(fd); note(&shut, t);
    }
    for (int i = 0; i < 100; i++) {
        FILE *f;
        snprintf(name, sizeof name, "%s/file%03d", folder, i);
        t = now_ms();
        f = fopen(name, "rb");
        if (f) { if (fread(block, 1, sizeof block, f) != sizeof block) say("  %s: short\n", name); fclose(f); }
        note(&reread, t);
    }
    for (int i = 0; i < 100; i++) {
        snprintf(name, sizeof name, "%s/file%03d", folder, i);
        t = now_ms(); unlink(name); note(&remove_, t);
    }
    say("  100 files of 8 KB: made %.1f ms each (longest %.1f), written %.1f ms (longest %.1f), closed %.1f ms (longest %.1f); read back %.1f ms each (longest %.1f), removed %.1f ms each (longest %.1f)\n",
        make.total / 100, make.longest, put.total / 100, put.longest, shut.total / 100, shut.longest, reread.total / 100, reread.longest, remove_.total / 100, remove_.longest);
    {
        /* one file of 800 KB, in 8 KB pieces: is it the data or the making? */
        int fd;
        Calls piece = {0};
        double whole = now_ms();
        snprintf(name, sizeof name, "%s/big", folder);
        fd = open(name, O_WRONLY | O_CREAT | O_TRUNC, 0666);
        if (fd < 0) { say("  %s: %s\n", name, strerror(errno)); return; }
        for (int i = 0; i < 100; i++) { t = now_ms(); if (write(fd, block, sizeof block) != sizeof block) break; note(&piece, t); }
        close(fd);
        say("  one file of 800 KB in 100 pieces: %.1f ms in all, %.2f ms a piece (longest %.1f)\n", now_ms() - whole, piece.total / 100, piece.longest);
        unlink(name);
    }
}

/* A position past the end of a file: nothing may change until a write */
__attribute__((noinline)) static void past_end(const char *folder)
{
    char path[512], b[16];
    struct stat st;
    int fd, r;
    long at, size;

    snprintf(path, sizeof path, "%s/pastend", folder);
    unlink(path);
    fd = open(path, O_RDWR | O_CREAT, 0666);
    if (fd < 0) { say("  %s: %s\n", path, strerror(errno)); return; }
    at = (long)lseek(fd, 24, SEEK_SET);
    r = read(fd, b, sizeof b);
    size = fstat(fd, &st) ? -1L : (long)st.st_size;
    say("  seek to 24 in a new file: at %ld, read gives %d, the file is %ld bytes: %s\n", at, r, size, at == 24 && r == 0 && size == 0 ? "right" : "WRONG (should be 24, 0, 0)");
    at = (long)lseek(fd, 0, SEEK_CUR);
    r = write(fd, "x", 1);
    size = fstat(fd, &st) ? -1L : (long)st.st_size;
    say("  then a byte written: was at %ld, wrote %d, the file is %ld bytes: %s\n", at, r, size, at == 24 && r == 1 && size == 25 ? "right" : "WRONG (should be 24, 1, 25)");
    close(fd);
    unlink(path);
}

static int row(void *count, int n, char **values, char **names)
{
    (void)n; (void)names; (void)values;
    ++*(int *)count;
    return 0;
}

__attribute__((noinline)) static void head_of(const char *path)
{
    unsigned char b[32];
    struct stat st;
    FILE *f = fopen(path, "rb");
    size_t n;
    if (!f) { say("  %s: %s\n", path, strerror(errno)); return; }
    n = fread(b, 1, sizeof b, f); fclose(f);
    say("  the file: %ld bytes; starts", stat(path, &st) ? -1L : (long)st.st_size);
    for (size_t i = 0; i < n; i++) say(" %02x", b[i]);
    say("\n");
}

__attribute__((noinline)) static void database(const char *folder, const char *journal)
{
    char path[512], *error = NULL;
    sqlite3 *db;
    int r, rows = 0;
    double t = now_ms();

    snprintf(path, sizeof path, "%s/test-%s.sqlite", folder, journal);
    unlink(path);
    say(" journal mode %s:\n", journal);
    r = sqlite3_open(path, &db);
    if (r) { say("  open: %s\n", sqlite3_errmsg(db)); return; }
    {
        char pragma[64];
        snprintf(pragma, sizeof pragma, "PRAGMA journal_mode=%s;", journal);
        r = sqlite3_exec(db, pragma, NULL, NULL, &error);
        if (r) say("  %s %s\n", pragma, error);
    }
    r = sqlite3_exec(db, "CREATE TABLE IF NOT EXISTS t (host TEXT UNIQUE, n INTEGER);", NULL, NULL, &error);
    if (r) say("  create: %d %s (extended %d, errno %d %s)\n", r, error, sqlite3_extended_errcode(db), sqlite3_system_errno(db), strerror(sqlite3_system_errno(db)));
    for (int i = 0; i < 20 && !r; i++) {
        char sql[128];
        snprintf(sql, sizeof sql, "INSERT OR REPLACE INTO t VALUES ('host%d.example', %d);", i, i);
        r = sqlite3_exec(db, sql, NULL, NULL, &error);
        if (r) say("  insert %d: %d %s (extended %d, errno %d %s)\n", i, r, error, sqlite3_extended_errcode(db), sqlite3_system_errno(db), strerror(sqlite3_system_errno(db)));
    }
    r = sqlite3_exec(db, "SELECT * FROM t;", row, &rows, &error);
    say("  before closing: %d rows%s%s\n", rows, r ? ", error " : "", r ? error : "");
    sqlite3_close(db);
    head_of(path);
    rows = 0;
    r = sqlite3_open(path, &db);
    if (r) { say("  open again: %s\n", sqlite3_errmsg(db)); return; }
    r = sqlite3_exec(db, "SELECT * FROM t;", row, &rows, &error);
    say("  opened again: %d rows%s%s; %.1f ms in all\n", rows, r ? ", error " : "", r ? error : "", now_ms() - t);
    sqlite3_close(db);
    if (!r && rows == 20) unlink(path); else say("  (left as %s)\n", path);
}

int main(int argc, char **argv)
{
    const char *host = argc > 1 ? argv[1] : "www.bbc.co.uk";
    /* NetTest$Dir (a Unix-style path, e.g. /RAM::RamDisc0.$/NT): somewhere
       other than the scrap directory for the files and databases */
    /* (getenv gives the same buffer each time for a RISC OS variable) */
    const char *folder = getenv("NetTest$Dir") ? strdup(getenv("NetTest$Dir")) : "/<Wimp$ScrapDir>/NetTestDir";
    int only = getenv("NetTest$FilesOnly") != NULL;
    static mbedtls_entropy_context entropy;
    static mbedtls_ctr_drbg_context random;
    struct hostent *h = NULL;
    struct in_addr address;
    double t;

    out = fopen("/<Wimp$ScrapDir>/NetTest", "w");
    (void)only;
    say("NetTest 5 (Strada), %s\n", host);

    speed("at the start");
    if (only) say("Files only\n");
    else if (argc > 3) { s_proxy = argv[2]; s_proxyPort = atoi(argv[3]); say("Through the proxy %s:%d\n", s_proxy, s_proxyPort); memset(&address, 0, sizeof address); }
    else {
    say("Name lookups:\n");
    for (int i = 0; i < 3; i++) {
        t = now_ms(); h = gethostbyname(host);
        say("  %s: %.1f ms%s\n", host, now_ms() - t, h ? "" : " (not found)");
    }
    if (!h) return 1;
    memcpy(&address, h->h_addr_list[0], sizeof address);
    say("  %s\n", inet_ntoa(address));

    }
    if (!only) {
    say("The AcornSSL module, three fetches of https://%s/ :\n", host);
    for (int i = 0; i < 3; i++) by_acornssl(host, &address);

    say("Certificate authorities, read by Mbed TLS:\n");
    psa_crypto_init();
    authorities();
    mbedtls_entropy_init(&entropy); mbedtls_ctr_drbg_init(&random);
    if (mbedtls_ctr_drbg_seed(&random, mbedtls_entropy_func, &entropy, NULL, 0))
        say("  no random numbers (CryptRandom?)\n");
    else {
        say("Mbed TLS inside the program, three fetches:\n");
        for (int i = 0; i < 3; i++) by_mbedtls(host, &address, &random);
    }
    say("The browser's new TLS (Mbed TLS, non-blocking, ChaCha20 offered first), three fetches:\n");
    for (int i = 0; i < 3; i++) by_browser_tls(host, host, &address);
    say("The same with the wrong name asked for (must be refused):\n");
    by_browser_tls(host, "wrong.example.org", &address);
    say("Ciphers inside the program:\n");
    ciphers();
    }

    say("Files in the scrap directory:\n");
    mkdir(folder, 0777);
    files(folder);
    past_end(folder);
    say("SQLite %s in the scrap directory:\n", sqlite3_libversion());
    database(folder, "delete");
    database(folder, "truncate");
    database(folder, "wal");
    speed("at the end");
    say("Done. This text is also in <Wimp$ScrapDir>.NetTest\n");
    if (out) fclose(out);
    return 0;
}
