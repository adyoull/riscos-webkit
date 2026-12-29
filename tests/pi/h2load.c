/*
 * h2load.c - many files of real sites at once through Strada's own libsoup,
 * gio-acornssl and Mbed TLS, read as WebKit's network task reads them, with
 * what each connection is doing every two seconds. For HTTP/2.
 *
 *   H2Load LIST SECONDS [1]      LIST: a file of addresses; 1: HTTP/1.1 only
 *
 * Prints to the screen and to <Wimp$ScrapDir>.H2Load.
 *
 * Copyright (c) 2026 Andrew Youll. LGPL-2.1-or-later, as WebKitGTK.
 */
#include "../../gio-acornssl/tls-mbed.c" /* (its sessions are looked at here) */
#include <gio-acornssl.h>
#include <libsoup/soup.h>
#include <sys/ioctl.h>
#include <poll.h>
#include <stdarg.h>

typedef struct {
    char *address;
    gsize got;
    gint64 began, answered, ended;
    int status, version;
    const char *how;
    GInputStream *stream;
    SoupMessage *message;
    char buffer[8192];
} Load;

static FILE *s_out;
static SoupSession *s_session;
static GMainLoop *s_loop;
static Load *s_loads[400];
static int s_count, s_left, s_connections, s_reads;
static gint64 s_began;

static void say(const char *format, ...)
{
    va_list a;
    va_start(a, format); vprintf(format, a); va_end(a);
    fflush(stdout);
    if (s_out) { va_start(a, format); vfprintf(s_out, format, a); va_end(a); fflush(s_out); }
}

static double ms(gint64 t) { return t ? (t - s_began) / 1000.0 : -1; }

static void over(Load *l, GError *e)
{
    l->ended = g_get_monotonic_time();
    l->how = e ? g_strdup(e->message) : "whole";
    g_clear_error(&e);
    g_clear_object(&l->stream);
    if (!--s_left)
        g_main_loop_quit(s_loop);
}

static void has_read(GObject *o, GAsyncResult *r, gpointer d)
{
    Load *l = d;
    GError *e = NULL;
    gssize n = g_input_stream_read_finish(G_INPUT_STREAM(o), r, &e);
    s_reads++;
    if (n <= 0) { over(l, e); return; }
    l->got += n;
    g_input_stream_read_async(l->stream, l->buffer, sizeof l->buffer, 100, NULL, has_read, l);
}

static void answered(GObject *o, GAsyncResult *r, gpointer d)
{
    Load *l = d;
    GError *e = NULL;
    l->stream = soup_session_send_finish(s_session, r, &e);
    l->answered = g_get_monotonic_time();
    l->status = soup_message_get_status(l->message);
    l->version = soup_message_get_http_version(l->message);
    if (!l->stream) { over(l, e); return; }
    g_input_stream_read_async(l->stream, l->buffer, sizeof l->buffer, 100, NULL, has_read, l);
}

static void event(SoupMessage *m, GSocketClientEvent e, GIOStream *c, gpointer d)
{
    if (e == G_SOCKET_CLIENT_CONNECTED)
        s_connections++;
}

static gboolean report(gpointer d)
{
    say("%6.0f ms: %d of %d left, %d connections made, %d reads\n", ms(g_get_monotonic_time()), s_left, s_count, s_connections, s_reads);
    for (int i = 0; i < MAX_SESSIONS; i++) {
        Session *s = s_sessions[i];
        struct pollfd p;
        int waiting = -1;
        if (!s)
            continue;
        p.fd = s->fd; p.events = POLLIN | POLLOUT; p.revents = 0;
        poll(&p, 1, 0);
        ioctl(s->fd, FIONREAD, &waiting);
        say("    %-28s fd %d %s %s stage %d; held: plain %d, arrived %d, Mbed TLS %d (out %d); socket: %d bytes, poll &%x\n", s->host, s->fd, s->shaken ? "up" : "shaking",
            s->shaken && mbedtls_ssl_get_alpn_protocol(&s->ssl) ? mbedtls_ssl_get_alpn_protocol(&s->ssl) : "-", s->stage, (int)(s->have - s->at), (int)(s->arrivedHave - s->arrivedAt),
            s->shaken ? mbedtls_ssl_check_pending(&s->ssl) : -1, s->shaken ? (int)s->ssl.MBEDTLS_PRIVATE(out_left) : -1, waiting, p.revents);
    }
    return TRUE;
}

static gboolean enough(gpointer d) { g_main_loop_quit(s_loop); return FALSE; }

int main(int argc, char **argv)
{
    char line[2048];
    FILE *f = argc > 2 ? fopen(argv[1], "r") : NULL;
    if (!f) { printf("H2Load LIST SECONDS [1]\n"); return 1; }
    s_out = fopen("/<Wimp$ScrapDir>/H2Load", "w");
    if (argc > 3)
        setenv("Strada$HTTP2", "off", 1);
    gio_acornssl_register();
    s_loop = g_main_loop_new(NULL, FALSE);
    s_session = soup_session_new_with_options("max-conns", 100, "max-conns-per-host", 6, "user-agent", "Mozilla/5.0 (X11; RISC OS armv7l) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/60.5 Safari/605.1.15", NULL);
    s_began = g_get_monotonic_time();
    while (fgets(line, sizeof line, f) && s_count < 400) {
        line[strcspn(line, "\r\n")] = 0;
        Load *l = g_new0(Load, 1);
        l->address = g_strdup(line);
        l->message = soup_message_new("GET", line);
        if (!l->message) continue;
        s_loads[s_count++] = l;
    }
    fclose(f);
    s_left = s_count;
    for (int i = 0; i < s_count; i++) {
        g_signal_connect(s_loads[i]->message, "network-event", G_CALLBACK(event), NULL);
        soup_session_send_async(s_session, s_loads[i]->message, 100, NULL, answered, s_loads[i]);
    }
    g_timeout_add_full(-100, 2000, report, NULL, NULL);
    g_timeout_add_full(-100, atoi(argv[2]) * 1000, enough, NULL, NULL);
    g_main_loop_run(s_loop);
    report(NULL);
    for (int i = 0; i < s_count; i++) {
        Load *l = s_loads[i];
        say("%s HTTP/%s %d, answered %.0f, ended %.0f ms, %u bytes: %.150s\n", l->how ? l->how : "NOT FINISHED", l->version == SOUP_HTTP_2_0 ? "2" : "1", l->status, ms(l->answered), ms(l->ended), (unsigned)l->got, l->address);
    }
    say("H2Load done: %d of %d finished\n", s_count - s_left, s_count);
    if (s_out) fclose(s_out);
    _Exit(0);
}
