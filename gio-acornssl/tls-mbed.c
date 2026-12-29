/*
 * tls-mbed.c - TLS by Mbed TLS inside the program, behind the same four
 * calls as acornssl.h's (open, receive, send, close), for gio-acornssl.
 *
 * Why: measured on a Raspberry Pi 4 (tests/pi/nettest.c), a page fetched
 * through the AcornSSL module took 1.3-1.4 s and through Mbed TLS in the
 * program 0.5-0.7 s; AcornSSL's handshake cost 150 ms of processor time
 * against 27 ms, and each AcornSSL_Recv with nothing to read waited up to
 * 10 ms inside the SWI, where nothing (not even the browser's yield
 * thread) can give the desktop a turn. Here every call returns at once
 * and the work is ordinary program code.
 *
 * The server's certificate is checked by Mbed TLS against the machine's
 * lists of authorities: InetDBase:CertData (RISC OS's own, AcornSSL's)
 * and !CaCertificates' ca-certificates.crt if it has been seen. A
 * certificate that fails is an error with the reason in the message;
 * there is no "accept it anyway" yet.
 *
 * One thread at a time (the network task's main loop), as GIO's TLS
 * connections are used by libsoup.
 *
 * Copyright (c) 2026 Andrew Youll. LGPL-2.1-or-later, as WebKitGTK.
 */
#include "tls-mbed.h"

#ifndef _GNU_SOURCE
#define _GNU_SOURCE /* pthread_attr_setmwc_np, pthread_setname_np */
#endif
#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <mbedtls/error.h>
#include <mbedtls/ssl.h>
#include <mbedtls/ssl_ciphersuites.h>
#include <mbedtls/x509_crt.h>
#include <psa/crypto.h>

#ifdef __riscos__
#include <kernel.h>
#include <swis.h>
#endif

/* net_sockets.h's MBEDTLS_ERR_NET_CONN_RESET, for our own socket calls */
#define MBEDTLS_ERR_NET_CONN_RESET_ (-0x0050)

/* A connection. Mbed TLS has no "peek", and GIO asks "is there anything
   to read?" by peeking: decrypted data waits in `plain`. */
#define PLAIN_SIZE 16384 /* a TLS record's most */
#define ARRIVED_SIZE 16384
enum { IDLE, QUEUED, RUNNING, DONE };
typedef struct Session {
    mbedtls_ssl_context ssl;
    int fd;
    char host[256];   /* for resuming: the name the session is kept under */
    int verified;     /* certificates checked in the handshake (0: resumed) */
    int shaken;
    int ended;        /* the server closed (close_notify or the socket) */
    int failed;       /* an error already reported */
    long long io;     /* WEBKIT_TLS_TIMES: socket calls, ns */
    long long shakeOwn, shakeTurn, submitted; /* and this handshake so far: calculating, waiting for a turn */
    long long shakeStart, startedAt; /* of shakeTurn, waiting for a thread */

    /* The handshake, which may be calculated on another thread (see "The
       handshake" below): what it reads and writes goes through these. */
    int heard;        /* something has come over the socket */
    int buffered;     /* Mbed TLS reads `arrived` and writes `leaving`, not the socket */
    TlsMbedOffer offer; /* (ALPN) */
    int setUp;        /* mbedtls_ssl_setup done */
    int started;
    int result;       /* mbedtls_ssl_handshake's last */
    unsigned char *arrived, *leaving;
    size_t arrivedAt, arrivedHave, leavingAt, leavingHave, leavingSize;
    int serverEnded;
    char why[TLS_MBED_MESSAGE_SIZE]; /* a failure before Mbed TLS had anything to say */
    /* under s_lock: */
    long long queuedAt;
    int stage;        /* (read without it too: tls_mbed_stage) */
    int abandoned;    /* closed while RUNNING: the thread frees it */
    struct Session *next;
    size_t have, at;  /* plain[at .. have) is waiting */
    unsigned char plain[PLAIN_SIZE];
} Session;

#define NOT_READY 1 /* a Session's result: `why` says it (Mbed TLS's are negative) */

#define MAX_SESSIONS 256
static Session *s_sessions[MAX_SESSIONS];

static int s_logging; /* WEBKIT_POLL_STATS (read once: UnixLib's getenv is not for threads) */
static int s_ready; /* 0 not tried, 1 ready, -1 failed (s_why) */
static char s_why[160];
static mbedtls_ssl_config s_configs[TLS_MBED_OFFERS]; /* the same but for ALPN */
static mbedtls_x509_crt s_authorities;
static mbedtls_entropy_context s_entropy;
static mbedtls_ctr_drbg_context s_random;

/* WEBKIT_TLS_TIMES 1: where TLS's time goes. For each kind of work, Mbed
   TLS's own time and the socket calls made inside it (system calls, which
   MWC sends to core 0 whichever thread makes them), written to the log
   every five seconds while there is any. It's elapsed time: the desktop's
   turns (the yield thread) are in it, so `longest` can be another task's. */
enum { T_FULL, T_RESUMED, T_READ_CHACHA, T_READ_AES, T_WRITE, T_READY, T_KINDS };
static const char *const s_kindName[T_KINDS] = {
    "full handshakes", "resumed handshakes", "decrypting ChaCha20", "decrypting AES", "sending", "authorities" };
static struct { unsigned calls, records; long long bytes, own, io, longest, turn; } s_times[T_KINDS];
static pthread_mutex_t s_timesLock = PTHREAD_MUTEX_INITIALIZER;
static int s_timing = -1;
static long long s_timesFrom;
static int s_threads; /* that calculate handshakes; 0: this one does */

static long long now(void)
{
    struct timespec t;
    if (s_timing < 0)
        s_timing = getenv("WEBKIT_TLS_TIMES") != NULL;
    if (!s_timing)
        return 0;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000000000LL + t.tv_nsec;
}

static void add_time(int kind, long long own, long long io, long long bytes, long long turn)
{
    long long at;
    if (s_timing <= 0)
        return;
    pthread_mutex_lock(&s_timesLock);
    s_times[kind].calls++;
    s_times[kind].own += own;
    s_times[kind].io += io;
    s_times[kind].bytes += bytes;
    s_times[kind].turn += turn;
    s_times[kind].records += bytes > 0;
    if (own > s_times[kind].longest)
        s_times[kind].longest = own;
    at = now();
    if (!s_timesFrom)
        s_timesFrom = at;
    if (at - s_timesFrom < 5000000000LL) {
        pthread_mutex_unlock(&s_timesLock);
        return;
    }
    fprintf(stderr, "TLS times, %.1f s (handshakes on %d threads):", (at - s_timesFrom) / 1e9, s_threads);
    for (int i = 0; i < T_KINDS; i++)
        if (s_times[i].calls)
            fprintf(stderr, " %s %u (%u with data, %lld KB) own %.1f ms, socket %.1f ms, longest %.1f ms, turns %.1f ms;", s_kindName[i],
                s_times[i].calls, s_times[i].records, s_times[i].bytes / 1024, s_times[i].own / 1e6, s_times[i].io / 1e6, s_times[i].longest / 1e6, s_times[i].turn / 1e6);
    fprintf(stderr, "\n");
    memset(s_times, 0, sizeof s_times);
    s_timesFrom = at;
    pthread_mutex_unlock(&s_timesLock);
}

/* ChaCha20-Poly1305 first: in plain C on a Pi 4 (no AES instructions) it
   runs at 82 MB/s against AES-GCM's 11. The server still chooses. */
static const int s_suites[] = {
    MBEDTLS_TLS1_3_CHACHA20_POLY1305_SHA256,
    MBEDTLS_TLS1_3_AES_128_GCM_SHA256,
    MBEDTLS_TLS1_3_AES_256_GCM_SHA384,
    MBEDTLS_TLS_ECDHE_ECDSA_WITH_CHACHA20_POLY1305_SHA256,
    MBEDTLS_TLS_ECDHE_RSA_WITH_CHACHA20_POLY1305_SHA256,
    MBEDTLS_TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256,
    MBEDTLS_TLS_ECDHE_RSA_WITH_AES_128_GCM_SHA256,
    MBEDTLS_TLS_ECDHE_ECDSA_WITH_AES_256_GCM_SHA384,
    MBEDTLS_TLS_ECDHE_RSA_WITH_AES_256_GCM_SHA384,
    0
};

/* Session resumption. A page makes many connections to the same few
   servers (www.bbc.co.uk: 32); each full handshake checked the server's
   certificates again (ECDSA P-384 signatures: on a Pi 4, profiled, two
   fifths of the network task's working time loading that page was Mbed
   TLS's big-number arithmetic). The server's session (TLS 1.3: the ticket
   it sends after the handshake; TLS 1.2: its session) is kept by host name
   and offered on the next connection to it; a server that takes it skips
   the certificates. It never skips checking them for a server not already
   checked under that name. Kept in this program only, for its life. */
#define MAX_RESUMABLE 48
typedef struct {
    char host[256];
    mbedtls_ssl_session session;
    unsigned used;    /* 0: empty; else when last kept (s_resumeClock) */
} Resumable;
static Resumable s_resumable[MAX_RESUMABLE];
static unsigned s_resumeClock;
static pthread_mutex_t s_resumeLock = PTHREAD_MUTEX_INITIALIZER;

static void keep_session(Session *s)
{
    Resumable *slot = NULL;
    if (!s->host[0])
        return;
    pthread_mutex_lock(&s_resumeLock);
    for (int i = 0; i < MAX_RESUMABLE; i++)
        if (s_resumable[i].used && !strcmp(s_resumable[i].host, s->host)) {
            slot = &s_resumable[i];
            break;
        }
    if (!slot) {
        slot = &s_resumable[0];
        for (int i = 1; i < MAX_RESUMABLE; i++)
            if (s_resumable[i].used < slot->used)
                slot = &s_resumable[i];
    }
    if (slot->used)
        mbedtls_ssl_session_free(&slot->session);
    mbedtls_ssl_session_init(&slot->session);
    slot->used = 0;
    if (mbedtls_ssl_get_session(&s->ssl, &slot->session)) {
        mbedtls_ssl_session_free(&slot->session);
    } else {
        snprintf(slot->host, sizeof slot->host, "%s", s->host);
        slot->used = ++s_resumeClock;
    }
    pthread_mutex_unlock(&s_resumeLock);
}

/* Offers the session kept for its host, if there is one (a server that
   won't resume does a full handshake). Mbed TLS copies it. */
static void offer_kept_session(Session *s)
{
    pthread_mutex_lock(&s_resumeLock);
    for (int i = 0; i < MAX_RESUMABLE; i++)
        if (s_resumable[i].used && !strcmp(s_resumable[i].host, s->host)) {
            mbedtls_ssl_set_session(&s->ssl, &s_resumable[i].session);
            break;
        }
    pthread_mutex_unlock(&s_resumeLock);
}

/* Counts the certificates Mbed TLS checks (it does the checking): none in
   a handshake means the session was resumed. */
static int note_verify(void *data, mbedtls_x509_crt *crt, int depth, uint32_t *flags)
{
    (void)crt; (void)depth; (void)flags;
    ((Session *)data)->verified++;
    return 0;
}

static void reason(char *message, const char *what, int code)
{
    char text[120];
    if (!message)
        return;
    mbedtls_strerror(code, text, sizeof text);
    snprintf(message, TLS_MBED_MESSAGE_SIZE, "%s: %s", what, text);
}

static int count(const mbedtls_x509_crt *list)
{
    int n = 0;
    for (; list && list->raw.p; list = list->next)
        n++;
    return n;
}

/* Once: random numbers, the authorities, the settings every connection
   shares (a quarter of a second on a Pi 4 with both lists). The first
   handshake does it, on its thread; others wait for it. */
static int make_ready(char *message)
{
    static const char *const lists[] = {
        "InetDBase:CertData",
        "/<CaCertificates$Dir>/ca-certificates.crt",
        NULL };
    int r;

    if (s_ready) {
        if (s_ready < 0 && message)
            snprintf(message, TLS_MBED_MESSAGE_SIZE, "%s", s_why);
        return s_ready > 0;
    }
    s_ready = -1;
    long long began = now();
    psa_crypto_init(); /* TLS 1.3 needs it */
    mbedtls_entropy_init(&s_entropy);
    mbedtls_ctr_drbg_init(&s_random);
    r = mbedtls_ctr_drbg_seed(&s_random, mbedtls_entropy_func, &s_entropy, (const unsigned char *)"Strada", 6);
    if (r) {
        reason(s_why, "TLS: no random numbers (is the CryptRandom module loaded?)", r);
        if (message) snprintf(message, TLS_MBED_MESSAGE_SIZE, "%s", s_why);
        return 0;
    }
    mbedtls_x509_crt_init(&s_authorities);
    for (int i = 0; lists[i]; i++)
        mbedtls_x509_crt_parse_file(&s_authorities, lists[i]); /* what can be read of each */
    if (!count(&s_authorities)) {
        snprintf(s_why, sizeof s_why, "TLS: no certificate authorities (InetDBase:CertData or !CaCertificates)");
        if (message) snprintf(message, TLS_MBED_MESSAGE_SIZE, "%s", s_why);
        return 0;
    }
    if (s_logging)
        fprintf(stderr, "TLS: Mbed TLS %s inside the program, %d certificate authorities\n", MBEDTLS_VERSION_STRING, count(&s_authorities));
    static const char *http1[] = { "http/1.1", NULL };
    static const char *http2[] = { "h2", "http/1.1", NULL };
    for (int i = 0; i < TLS_MBED_OFFERS; i++) {
        mbedtls_ssl_config *config = &s_configs[i];
        mbedtls_ssl_config_init(config);
        mbedtls_ssl_config_defaults(config, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT);
        mbedtls_ssl_conf_rng(config, mbedtls_ctr_drbg_random, &s_random);
        mbedtls_ssl_conf_ca_chain(config, &s_authorities, NULL);
        mbedtls_ssl_conf_authmode(config, MBEDTLS_SSL_VERIFY_REQUIRED);
        mbedtls_ssl_conf_min_tls_version(config, MBEDTLS_SSL_VERSION_TLS1_2);
        mbedtls_ssl_conf_ciphersuites(config, s_suites);
#if defined(MBEDTLS_SSL_SESSION_TICKETS) && defined(MBEDTLS_SSL_PROTO_TLS1_3)
        /* TLS 1.3 tickets come after the handshake: be told, to keep them */
        mbedtls_ssl_conf_tls13_enable_signal_new_session_tickets(config, MBEDTLS_SSL_TLS1_3_SIGNAL_NEW_SESSION_TICKETS_ENABLED);
#endif
        if (i != TLS_MBED_OFFER_NOTHING)
            mbedtls_ssl_conf_alpn_protocols(config, i == TLS_MBED_OFFER_HTTP2 ? http2 : http1);
    }
    s_ready = 1;
    add_time(T_READY, now() - began, 0, 0, 0);
    return 1;
}

static int ready(char *message)
{
    static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
    pthread_mutex_lock(&lock);
    int r = make_ready(message);
    pthread_mutex_unlock(&lock);
    return r;
}

/* The socket, which is non-blocking (GIO's). Once anything has come over it,
   "not connected" (RISC OS's answer for a connection the server has closed
   abruptly) is the end, not "nothing yet": the socket stays readable, so a
   source waiting for it never let the main loop rest (28 Dec, HTTP/2: Sky
   News and BBC News stopped part way). */
static int gone(Session *s, int error)
{
    if (error != ENOTCONN || !s->heard)
        return 0;
    if (s_logging)
        fprintf(stderr, "TLS: %s: not connected any more\n", s->host);
    return 1;
}

static int socket_send(Session *s, const unsigned char *data, size_t size)
{
    long long began = now();
    int r = write(s->fd, data, size);
    s->io += now() - began;
    if (r >= 0)
        return r;
    if (gone(s, errno))
        return MBEDTLS_ERR_NET_CONN_RESET_;
    if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR || errno == ENOTCONN || errno == EINPROGRESS)
        return MBEDTLS_ERR_SSL_WANT_WRITE;
    return errno == EPIPE || errno == ECONNRESET ? MBEDTLS_ERR_NET_CONN_RESET_ : MBEDTLS_ERR_SSL_INTERNAL_ERROR;
}

static int socket_receive(Session *s, unsigned char *data, size_t size)
{
    long long began = now();
    int r = read(s->fd, data, size);
    s->io += now() - began;
    if (r > 0)
        s->heard = 1;
    if (r >= 0)
        return r;
    if (gone(s, errno))
        return MBEDTLS_ERR_NET_CONN_RESET_;
    if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR || errno == ENOTCONN || errno == EINPROGRESS)
        return MBEDTLS_ERR_SSL_WANT_READ;
    return errno == EPIPE || errno == ECONNRESET ? MBEDTLS_ERR_NET_CONN_RESET_ : MBEDTLS_ERR_SSL_INTERNAL_ERROR;
}

/* Mbed TLS's reading and writing: the socket, or during the handshake the
   Session's buffers (so that no system call is made while calculating). */
static int bio_send(void *ctx, const unsigned char *data, size_t size)
{
    Session *s = ctx;
    if (!s->buffered)
        return socket_send(s, data, size);
    if (s->leavingHave + size > s->leavingSize) {
        size_t bigger = s->leavingHave + size + 1024;
        unsigned char *p = realloc(s->leaving, bigger);
        if (!p)
            return MBEDTLS_ERR_SSL_ALLOC_FAILED;
        s->leaving = p;
        s->leavingSize = bigger;
    }
    memcpy(s->leaving + s->leavingHave, data, size);
    s->leavingHave += size;
    return size;
}

static int bio_receive(void *ctx, unsigned char *data, size_t size)
{
    Session *s = ctx;
    if (s->arrivedAt < s->arrivedHave) { /* also what came with the handshake's end */
        if (size > s->arrivedHave - s->arrivedAt)
            size = s->arrivedHave - s->arrivedAt;
        memcpy(data, s->arrived + s->arrivedAt, size);
        s->arrivedAt += size;
        return size;
    }
    if (s->buffered)
        return s->serverEnded ? 0 : MBEDTLS_ERR_SSL_WANT_READ;
    if (s->arrived) {
        free(s->arrived);
        s->arrived = NULL;
    }
    return socket_receive(s, data, size);
}

static Session *session_of(int session)
{
    return session > 0 && session <= MAX_SESSIONS ? s_sessions[session - 1] : NULL;
}

/* ---- The handshake ----

   Nearly all of a handshake is calculation (keys, the server's signatures:
   10 to 30 ms on a Pi 4, three times that on an ARMX6), and a page opens
   dozens of connections: four fifths of what TLS cost the network task, on
   core 0. Mbed TLS works on different connections from different threads
   (MBEDTLS_THREADING_C), so with MWC loaded each step is calculated on one
   of a few threads on the worker cores:

     - the caller (the network task's main loop, core 0) reads what has
       arrived from the socket into `arrived` and queues the session;
     - a thread runs mbedtls_ssl_handshake as far as that takes it, its
       answer going into `leaving`, and sets the stage to DONE;
     - the caller, which looks at the stage in its main loop
       (tls_mbed_stage), sends `leaving`, and reads again.

   The thread doesn't wake the caller: that is a system call, which MWC has
   core 0 carry out in this task's next turn at the Wimp, tens of ms away on
   a busy page, with the thread (and, had it the lock, the others) stopped
   until then. The first version did, and bbc.co.uk/news took 6 s to load
   instead of 4. For the few ms of a calculation the caller keeps looking,
   and keeps its turn (tls_mbed_wait): given away, it comes back 20 to 40 ms
   later on a busy page, twice a connection. Up to MAX_THREADS connections
   are calculated in that time, where core 0 alone does one.

   A session belongs to the thread while its stage is QUEUED or RUNNING
   and to the caller otherwise. Without MWC, or with Strada$TLSCore core0,
   the caller calculates it there and then. */

#define MAX_THREADS 3
#define THREAD_STACK (256 * 1024)

static pthread_mutex_t s_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t s_queued = PTHREAD_COND_INITIALIZER;
static Session *s_first, *s_last;
/* (0.0.0.442) The threads took nothing for LEFT_TOO_LONG, so the caller took it
   back: MWC's worker cores can stop taking work (a page move that never ended,
   MWC 1.24, 28 Dec 2026), and every new connection then waited for good. The
   caller calculates until a thread is seen again: each submit wakes one. */
#define LEFT_TOO_LONG 2000000000LL
static int s_asleep; /* with s_lock */
static long long clock_now(void) /* (now() is 0 unless times are asked for) */
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000000000LL + t.tv_nsec;
}
static int s_calculating, s_calculated; /* sessions QUEUED or RUNNING, and DONE (atomic) */

static void free_session(Session *s)
{
    mbedtls_ssl_free(&s->ssl);
    free(s->arrived);
    free(s->leaving);
    free(s);
}

static int set_up(Session *s)
{
    int r = mbedtls_ssl_setup(&s->ssl, &s_configs[s->offer]);
    if (!r)
        r = mbedtls_ssl_set_hostname(&s->ssl, s->host[0] ? s->host : NULL); /* SNI, and the name the certificate must be for */
    if (r)
        return r;
    if (s->host[0])
        offer_kept_session(s);
    mbedtls_ssl_set_verify(&s->ssl, note_verify, s);
    mbedtls_ssl_set_bio(&s->ssl, s, bio_send, bio_receive, NULL);
    s->setUp = 1;
    return 0;
}

/* The handshake as far as `arrived` takes it. Any thread. */
static void calculate(Session *s)
{
    long long began;
    int r = 0;

    s->startedAt = now();

    if (!s->setUp && !ready(s->why)) {
        s->result = NOT_READY;
        return;
    }
    began = now();
    if (!s->setUp)
        r = set_up(s);
    if (!r) {
        do {
            r = mbedtls_ssl_handshake(&s->ssl);
            if (r == MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET)
                keep_session(s); /* not expected before the end, but harmless */
        } while (r == MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET);
    }
    s->result = r;
    s->shakeOwn += now() - began;
}

static void *thread_main(void *unused)
{
    (void)unused;
#ifndef __riscos__
    if (getenv("TLS_TEST_ASLEEP")) /* the host test: cores that stopped, and came back */
        sleep(atoi(getenv("TLS_TEST_ASLEEP")));
#endif
    pthread_mutex_lock(&s_lock);
    for (;;) {
        Session *s = s_first;
        s_asleep = 0;
        if (!s) {
            pthread_cond_wait(&s_queued, &s_lock);
            continue;
        }
        s_first = s->next;
        if (!s_first)
            s_last = NULL;
        s->next = NULL;
        __atomic_store_n(&s->stage, RUNNING, __ATOMIC_RELAXED);
        pthread_mutex_unlock(&s_lock);
        calculate(s);
        pthread_mutex_lock(&s_lock);
        __atomic_sub_fetch(&s_calculating, 1, __ATOMIC_RELAXED);
        if (s->abandoned) {
            pthread_mutex_unlock(&s_lock);
            free_session(s);
            pthread_mutex_lock(&s_lock);
            continue;
        }
        __atomic_store_n(&s->stage, DONE, __ATOMIC_RELEASE);
        __atomic_add_fetch(&s_calculated, 1, __ATOMIC_RELEASE);
    }
    return NULL;
}

/* MWC's worker cores, as UnixLib and WebKit (NumberOfCores.cpp) ask */
static int worker_cores(void)
{
#ifdef __riscos__
    _kernel_swi_regs regs;
    const char *setting = getenv("Strada$MWC");
    if (!setting)
        setting = getenv("MiniBrowser$MWC");
    if (setting && !strncmp(setting, "off", 3))
        return 0;
    if (getenv("Strada$CoresStopped")) /* (0.0.0.442; NumberOfCores.cpp) */
        return 0;
    setting = getenv("Strada$TLSCore");
    if (setting && !strncmp(setting, "core0", 5))
        return 0;
    memset(&regs, 0, sizeof regs);
    regs.r[1] = (int)"MWC_Info";
    if (_kernel_swi(OS_SWINumberFromString, &regs, &regs))
        return 0;
    int number = regs.r[0];
    memset(&regs, 0, sizeof regs);
    if (_kernel_swi(number, &regs, &regs) || regs.r[0] < 2 || regs.r[8] < 1 || (regs.r[6] != 0 && regs.r[6] != 1) || regs.r[1] < 1)
        return 0;
    return regs.r[1];
#else
    const char *setting = getenv("TLS_TEST_THREADS"); /* the host test */
    return setting ? atoi(setting) : 0;
#endif
}

/* Once, from the first connection (the caller's thread) */
static void start_threads(void)
{
    static int started;
    pthread_attr_t attr;
    int cores;

    if (started)
        return;
    started = 1;
    now(); /* reads WEBKIT_TLS_TIMES here rather than on a thread */
    s_logging = getenv("WEBKIT_POLL_STATS") != NULL;
    cores = worker_cores();
    if (cores > MAX_THREADS)
        cores = MAX_THREADS;
    if (cores < 1)
        return;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, THREAD_STACK);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
#ifdef __riscos__
    pthread_attr_setmwc_np(&attr, 1);
#endif
    for (int i = 0; i < cores; i++) {
        pthread_t thread;
        if (pthread_create(&thread, &attr, thread_main, NULL))
            break;
#ifdef __riscos__
        pthread_setname_np(thread, "TLS handshake");
#endif
        s_threads++;
    }
    pthread_attr_destroy(&attr);
    if (s_logging)
        fprintf(stderr, "TLS: handshakes on %d worker threads\n", s_threads);
}

static void submit(Session *s)
{
    s->started = 1;
    s->submitted = now();
    if (!s_threads) {
        calculate(s);
        s->stage = DONE;
        return;
    }
    pthread_mutex_lock(&s_lock);
    if (s_asleep) {
        pthread_cond_signal(&s_queued); /* a thread that can run says so */
        pthread_mutex_unlock(&s_lock);
        calculate(s);
        __atomic_store_n(&s->stage, DONE, __ATOMIC_RELEASE);
        __atomic_add_fetch(&s_calculated, 1, __ATOMIC_RELEASE);
        return;
    }
    __atomic_store_n(&s->stage, QUEUED, __ATOMIC_RELAXED);
    __atomic_add_fetch(&s_calculating, 1, __ATOMIC_RELAXED);
    s->next = NULL;
    s->queuedAt = clock_now();
    if (s_last)
        s_last->next = s;
    else
        s_first = s;
    s_last = s;
    pthread_cond_signal(&s_queued);
    pthread_mutex_unlock(&s_lock);
}

/* Queued for LEFT_TOO_LONG: out of the queue, and calculated here */
static void take_back(Session *s)
{
    Session **at, *before = NULL;

    if (pthread_mutex_trylock(&s_lock))
        return;
    if (s->stage != QUEUED) { /* a thread has it after all */
        pthread_mutex_unlock(&s_lock);
        return;
    }
    for (at = &s_first; *at && *at != s; at = &(*at)->next)
        before = *at;
    if (*at == s) {
        *at = s->next;
        if (s_last == s)
            s_last = before;
        s->next = NULL;
    }
    if (!s_asleep)
        fprintf(stderr, "TLS: no worker thread took a handshake for 2 s: calculated on core 0 until one does\n");
    s_asleep = 1;
    __atomic_store_n(&s->stage, RUNNING, __ATOMIC_RELAXED);
    __atomic_sub_fetch(&s_calculating, 1, __ATOMIC_RELAXED);
    pthread_mutex_unlock(&s_lock);
    calculate(s);
    __atomic_store_n(&s->stage, DONE, __ATOMIC_RELEASE);
    __atomic_add_fetch(&s_calculated, 1, __ATOMIC_RELEASE);
}

TlsMbedStage tls_mbed_stage(int session)
{
    Session *s = session_of(session);
    if (s && __atomic_load_n(&s->stage, __ATOMIC_ACQUIRE) == QUEUED && clock_now() - s->queuedAt > LEFT_TOO_LONG)
        take_back(s);
    switch (s ? __atomic_load_n(&s->stage, __ATOMIC_ACQUIRE) : IDLE) {
    case QUEUED: case RUNNING: return TLS_MBED_CALCULATING;
    case DONE: return TLS_MBED_CALCULATED;
    default: return TLS_MBED_NOT_CALCULATING;
    }
}

void tls_mbed_wait(int milliseconds)
{
    static long long expired; /* when a wait last ended with nothing */
    struct timespec t;
    long long until = 0, at;
    while (__atomic_load_n(&s_calculating, __ATOMIC_RELAXED) > 0 && __atomic_load_n(&s_calculated, __ATOMIC_ACQUIRE) <= 0) {
        clock_gettime(CLOCK_MONOTONIC, &t);
        at = t.tv_sec * 1000000000LL + t.tv_nsec;
        if (!until) {
            if (at - expired < 3000000) /* the same time round, for another connection */
                return;
            until = at + milliseconds * 1000000LL;
        } else if (at >= until) {
            expired = at;
            return;
        }
        sched_yield(); /* (also where a thread's system call is carried out) */
    }
}

int tls_mbed_results_waiting(void)
{
    return __atomic_load_n(&s_calculated, __ATOMIC_ACQUIRE) > 0;
}

int tls_mbed_pending(int session)
{
    Session *s = session_of(session);
    return s && s->shaken && (s->at < s->have || s->arrivedAt < s->arrivedHave || mbedtls_ssl_check_pending(&s->ssl));
}

TlsMbedStatus tls_mbed_open(int fd, const char *hostname, TlsMbedOffer offer, int *session, char *message)
{
    Session *s;
    int slot;

    *session = 0;
    start_threads();
    for (slot = 0; slot < MAX_SESSIONS && s_sessions[slot]; slot++)
        ;
    if (slot == MAX_SESSIONS || (hostname && strlen(hostname) >= sizeof s->host) || !(s = calloc(1, sizeof *s))) {
        if (message) snprintf(message, TLS_MBED_MESSAGE_SIZE, "TLS: too many connections, or no memory");
        return TLS_MBED_FAILED;
    }
    s->fd = fd;
    s->offer = offer;
    s->buffered = 1;
    if (hostname)
        snprintf(s->host, sizeof s->host, "%s", hostname);
    mbedtls_ssl_init(&s->ssl);
    s_sessions[slot] = s;
    *session = slot + 1;
    return TLS_MBED_OK;
}

static TlsMbedStatus shake_failed(Session *s, int r, char *message)
{
    s->failed = 1;
    if (r == NOT_READY) {
        if (message) snprintf(message, TLS_MBED_MESSAGE_SIZE, "%s", s->why);
        return TLS_MBED_FAILED;
    }
    if (r == MBEDTLS_ERR_X509_CERT_VERIFY_FAILED) {
        /* why, in Mbed TLS's words ("The certificate has expired", ...) */
        char why[TLS_MBED_MESSAGE_SIZE - 48];
        int n = mbedtls_x509_crt_verify_info(why, sizeof why, "", mbedtls_ssl_get_verify_result(&s->ssl));
        for (int i = 0; i < n; i++)
            if (why[i] == '\n')
                why[i] = i == n - 1 ? 0 : ';';
        if (message)
            snprintf(message, TLS_MBED_MESSAGE_SIZE, "the server's certificate was not accepted: %s", n > 0 ? why : "no reason given");
        return TLS_MBED_BAD_CERTIFICATE;
    }
    reason(message, "TLS handshake", r);
    return r == MBEDTLS_ERR_NET_CONN_RESET_ || r == MBEDTLS_ERR_SSL_CONN_EOF ? TLS_MBED_CLOSED : TLS_MBED_FAILED;
}

/* The handshake, as far as it goes without waiting. HANDSHAKING: waiting
   for a thread's answer (tls_mbed_stage), or for the socket. */
static TlsMbedStatus shake(Session *s, char *message)
{
    if (s->shaken)
        return TLS_MBED_OK;
    if (s->failed)
        return TLS_MBED_FAILED;
    for (;;) {
        int r, stage;
        pthread_mutex_lock(&s_lock);
        stage = s->stage;
        if (stage == DONE) {
            s->stage = IDLE;
            if (s_threads)
                __atomic_sub_fetch(&s_calculated, 1, __ATOMIC_RELAXED);
        }
        pthread_mutex_unlock(&s_lock);
        if (stage == QUEUED || stage == RUNNING)
            return TLS_MBED_HANDSHAKING;
        if (stage == DONE) {
            s->shakeTurn += now() - s->submitted;
            s->shakeStart += s->startedAt - s->submitted;
        }
        /* its answer first, whatever happened (it may be an alert saying
           what's wrong) */
        while (s->leavingAt < s->leavingHave) {
            r = socket_send(s, s->leaving + s->leavingAt, s->leavingHave - s->leavingAt);
            if (r == MBEDTLS_ERR_SSL_WANT_WRITE)
                return TLS_MBED_HANDSHAKING;
            if (r <= 0) {
                if (s->result == MBEDTLS_ERR_SSL_WANT_READ || !s->result)
                    s->result = r ? r : MBEDTLS_ERR_NET_CONN_RESET_;
                break;
            }
            s->leavingAt += r;
        }
        s->leavingAt = s->leavingHave = 0;
        if (!s->started) {
            submit(s);
            continue;
        }
        r = s->result;
        if (!r)
            break;
        if (r != MBEDTLS_ERR_SSL_WANT_READ)
            return shake_failed(s, r, message);
        if (!s->arrived && !(s->arrived = malloc(ARRIVED_SIZE)))
            return shake_failed(s, MBEDTLS_ERR_SSL_ALLOC_FAILED, message);
        /* (Mbed TLS wants more, so it has had all there was) */
        r = socket_receive(s, s->arrived, ARRIVED_SIZE);
        if (r == MBEDTLS_ERR_SSL_WANT_READ)
            return TLS_MBED_HANDSHAKING;
        if (r < 0)
            return shake_failed(s, r, message);
        s->arrivedAt = 0;
        s->arrivedHave = r;
        s->serverEnded = !r;
        submit(s);
    }
    s->shaken = 1;
    s->buffered = 0;
    free(s->leaving);
    s->leaving = NULL;
    s->leavingSize = 0;
    add_time(s->verified ? T_FULL : T_RESUMED, s->shakeOwn, s->io, 0, s->shakeTurn - s->shakeOwn);
    if (getenv("WEBKIT_TLS_LOG"))
        fprintf(stderr, "TLS: %s, %s, %s, %s (%.1f ms: for a thread %.1f, calculating %.1f)\n", s->host, mbedtls_ssl_get_version(&s->ssl), mbedtls_ssl_get_ciphersuite(&s->ssl),
            s->verified ? "certificates checked" : "resumed", s->shakeTurn / 1e6, s->shakeStart / 1e6, s->shakeOwn / 1e6);
    /* TLS 1.2: the session can be kept now (TLS 1.3: when its ticket comes) */
    if (mbedtls_ssl_get_version_number(&s->ssl) == MBEDTLS_SSL_VERSION_TLS1_2)
        keep_session(s);
    return TLS_MBED_OK;
}

/* A TLS 1.3 ticket that has arrived is taken by a handshake step, which first
   sends whatever Mbed TLS has still to send. With a record of ours waiting for
   room in the socket that step can't go on (and the connection's source, which
   sees something held, stays ready), or it sends the record, and
   mbedtls_ssl_write, called again, encrypts the same bytes a second time. Taking
   a ticket sends nothing, so the waiting record is put aside for it. (The
   message is whole by then: the step has nothing to wait for.) */
static int take_ticket(Session *s)
{
    while (s->ssl.MBEDTLS_PRIVATE(state) == MBEDTLS_SSL_TLS1_3_NEW_SESSION_TICKET) {
        size_t waiting = s->ssl.MBEDTLS_PRIVATE(out_left);
        int r;
        s->ssl.MBEDTLS_PRIVATE(out_left) = 0;
        r = mbedtls_ssl_handshake_step(&s->ssl);
        s->ssl.MBEDTLS_PRIVATE(out_left) = waiting;
        if (r == MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET)
            keep_session(s);
        else if (r)
            return r;
    }
    return 0;
}

TlsMbedStatus tls_mbed_receive(int session, void *buffer, size_t size, int peek, size_t *done, char *message)
{
    Session *s = session_of(session);
    TlsMbedStatus status;

    *done = 0;
    if (!s) {
        if (message) snprintf(message, TLS_MBED_MESSAGE_SIZE, "TLS: no such connection");
        return TLS_MBED_FAILED;
    }
    status = shake(s, message);
    if (status != TLS_MBED_OK)
        return status;
    while (s->at == s->have && !s->ended) {
        long long began = now(), io = s->io;
        int r = take_ticket(s);
        if (!r) {
            r = mbedtls_ssl_read(&s->ssl, s->plain, sizeof s->plain);
            if (r == MBEDTLS_ERR_SSL_WANT_READ && s->ssl.MBEDTLS_PRIVATE(state) == MBEDTLS_SSL_TLS1_3_NEW_SESSION_TICKET)
                continue; /* a ticket came: take it, then look again */
        }
        if (s_timing > 0) {
            const char *suite = mbedtls_ssl_get_ciphersuite(&s->ssl);
            io = s->io - io;
            add_time(suite && strstr(suite, "CHACHA") ? T_READ_CHACHA : T_READ_AES, now() - began - io, io, r > 0 ? r : 0, 0);
        }
        if (r > 0) {
            s->at = 0;
            s->have = r;
        } else if (r == MBEDTLS_ERR_SSL_WANT_READ || r == MBEDTLS_ERR_SSL_WANT_WRITE)
            return TLS_MBED_WOULD_BLOCK;
        else if (r == MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET) {
            keep_session(s); /* TLS 1.3 sends tickets after the handshake */
            continue;
        }
        else if (r == 0 || r == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY || r == MBEDTLS_ERR_SSL_CONN_EOF)
            s->ended = 1;
        else {
            reason(message, "TLS read", r);
            return r == MBEDTLS_ERR_NET_CONN_RESET_ ? TLS_MBED_CLOSED : TLS_MBED_FAILED;
        }
    }
    if (s->at == s->have)
        return TLS_MBED_OK; /* the end: 0 bytes */
    if (size > s->have - s->at)
        size = s->have - s->at;
    memcpy(buffer, s->plain + s->at, size);
    if (!peek)
        s->at += size;
    *done = size;
    return TLS_MBED_OK;
}

TlsMbedStatus tls_mbed_send(int session, const void *buffer, size_t size, size_t *done, char *message)
{
    Session *s = session_of(session);
    TlsMbedStatus status;
    int r;

    *done = 0;
    if (!s) {
        if (message) snprintf(message, TLS_MBED_MESSAGE_SIZE, "TLS: no such connection");
        return TLS_MBED_FAILED;
    }
    status = shake(s, message);
    if (status != TLS_MBED_OK)
        return status;
    /* (If this says "would block", Mbed TLS wants the same bytes offered
       again, which is what GIO's callers do.) */
    /* A TLS 1.3 server may send a session ticket at any time, also while
       Mbed TLS is writing (a resumed connection usually gets a new one
       straight after the handshake): keep it and write again. */
    long long began = now(), io = s->io;
    do {
        r = take_ticket(s);
        if (!r)
            r = mbedtls_ssl_write(&s->ssl, buffer, size);
        if (r == MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET)
            keep_session(s);
    } while (r == MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET);
    io = s->io - io;
    add_time(T_WRITE, now() - began - io, io, r > 0 ? r : 0, 0);
    if (r >= 0) {
        *done = r;
        return TLS_MBED_OK;
    }
    if (r == MBEDTLS_ERR_SSL_WANT_READ || r == MBEDTLS_ERR_SSL_WANT_WRITE)
        return TLS_MBED_WOULD_BLOCK;
    reason(message, "TLS write", r);
    return r == MBEDTLS_ERR_NET_CONN_RESET_ ? TLS_MBED_CLOSED : TLS_MBED_FAILED;
}

void tls_mbed_close(int session)
{
    Session *s = session_of(session);
    if (!s)
        return;
    s_sessions[session - 1] = NULL;
    pthread_mutex_lock(&s_lock);
    if (s->stage == RUNNING) {
        s->abandoned = 1; /* its thread frees it (and never touches the socket) */
        pthread_mutex_unlock(&s_lock);
        return;
    }
    if (s->stage == DONE && s_threads)
        __atomic_sub_fetch(&s_calculated, 1, __ATOMIC_RELAXED);
    if (s->stage == QUEUED) {
        __atomic_sub_fetch(&s_calculating, 1, __ATOMIC_RELAXED);
        Session **p = &s_first, *before = NULL;
        while (*p != s) {
            before = *p;
            p = &before->next;
        }
        *p = s->next;
        if (s_last == s)
            s_last = before;
    }
    pthread_mutex_unlock(&s_lock);
    if (s->shaken && !s->failed)
        mbedtls_ssl_close_notify(&s->ssl); /* if it goes without waiting */
    free_session(s);
}

const char *tls_mbed_cipher(int session)
{
    Session *s = session_of(session);
    return s && s->shaken ? mbedtls_ssl_get_ciphersuite(&s->ssl) : NULL;
}

const char *tls_mbed_protocol(int session)
{
    Session *s = session_of(session);
    return s && s->shaken ? mbedtls_ssl_get_alpn_protocol(&s->ssl) : NULL;
}

int tls_mbed_peer_chain(int session, const unsigned char **der, size_t *length, int max)
{
    Session *s = session_of(session);
    const mbedtls_x509_crt *c;
    int n = 0;

    if (!s || !s->shaken || s->failed)
        return 0;
    /* (kept by MBEDTLS_SSL_KEEP_PEER_CERTIFICATE, on by default) */
    for (c = mbedtls_ssl_get_peer_cert(&s->ssl); c && n < max; c = c->next) {
        der[n] = c->raw.p;
        length[n] = c->raw.len;
        n++;
    }
    return n;
}

/* Days from 1970-01-01 to y-m-d (proleptic Gregorian) */
static long long days_from_civil(int y, int m, int d)
{
    y -= m <= 2;
    long long era = (y >= 0 ? y : y - 399) / 400;
    unsigned yoe = (unsigned)(y - era * 400);
    unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (long long)doe - 719468;
}

static long long unix_time(const mbedtls_x509_time *t)
{
    return days_from_civil(t->year, t->mon, t->day) * 86400LL + t->hour * 3600 + t->min * 60 + t->sec;
}

int tls_mbed_certificate_facts(const unsigned char *der, size_t length,
                               char *subject, char *issuer, size_t nameSize,
                               long long *notBefore, long long *notAfter)
{
    mbedtls_x509_crt crt;
    int ok;

    mbedtls_x509_crt_init(&crt);
    ok = mbedtls_x509_crt_parse_der(&crt, der, length) == 0;
    if (ok) {
        if (subject && mbedtls_x509_dn_gets(subject, nameSize, &crt.subject) < 0)
            subject[0] = 0;
        if (issuer && mbedtls_x509_dn_gets(issuer, nameSize, &crt.issuer) < 0)
            issuer[0] = 0;
        if (notBefore)
            *notBefore = unix_time(&crt.valid_from);
        if (notAfter)
            *notAfter = unix_time(&crt.valid_to);
    }
    mbedtls_x509_crt_free(&crt);
    return ok;
}
