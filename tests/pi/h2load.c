/*
 * h2load.c - many files of real sites at once through Strada's own libsoup,
 * gio-acornssl and Mbed TLS, read as WebKit's network task reads them, with
 * what each connection is doing every two seconds. For HTTP/2.
 *
 *   H2Load LIST SECONDS [1] [stay] [ADDRESS]  LIST: a file of addresses; 1: HTTP/1.1 only;
 *                                    stay: wait for SECONDS, everything loaded or not;
 *                                    ADDRESS: something uploaded there every 20 s
 *
 * Prints to the screen and to <Wimp$ScrapDir>.H2Load.
 *
 * Copyright (c) 2026 Andrew Youll. LGPL-2.1-or-later, as WebKitGTK.
 */
#define _GNU_SOURCE
#include <errno.h>
#include <unistd.h>
/* what the socket said last, for the report */
static struct { int result, error, count; } s_last_read[1024];
static int noted_read(int fd, void *data, size_t size)
{
    int r = (read)(fd, data, size);
    if (fd >= 0 && fd < 1024) {
        s_last_read[fd].result = r; s_last_read[fd].error = r < 0 ? errno : 0; s_last_read[fd].count++;
    }
    return r;
}
#define read(fd, data, size) noted_read(fd, data, size)
#include "../../gio-acornssl/tls-mbed.c" /* (its sessions are looked at here) */
#undef read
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
static int s_count, s_left, s_connections, s_reads, s_stay, s_turns;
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
    if (!--s_left && !s_stay)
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
    say("%6.0f ms: %d of %d left, %d connections made, %d reads, %d turns of the main loop\n", ms(g_get_monotonic_time()), s_left, s_count, s_connections, s_reads, s_turns);
    s_turns = 0;
    for (int i = 0; i < MAX_SESSIONS; i++) {
        Session *s = s_sessions[i];
        struct pollfd p;
        int waiting = -1;
        if (!s)
            continue;
        p.fd = s->fd; p.events = POLLIN | POLLOUT; p.revents = 0;
        poll(&p, 1, 0);
        ioctl(s->fd, FIONREAD, &waiting);
        say("    %-28s fd %d %s %s stage %d; held: plain %d, arrived %d, Mbed TLS %d (out %d); socket: %d bytes, poll &%x; %d reads, the last said %d (errno %d); state %d%s\n", s->host, s->fd, s->shaken ? "up" : "shaking",
            s->shaken && mbedtls_ssl_get_alpn_protocol(&s->ssl) ? mbedtls_ssl_get_alpn_protocol(&s->ssl) : "-", s->stage, (int)(s->have - s->at), (int)(s->arrivedHave - s->arrivedAt),
            s->shaken ? mbedtls_ssl_check_pending(&s->ssl) : -1, s->shaken ? (int)s->ssl.MBEDTLS_PRIVATE(out_left) : -1, waiting, p.revents,
            s->fd < 1024 ? s_last_read[s->fd].count : 0, s->fd < 1024 ? s_last_read[s->fd].result : 0, s->fd < 1024 ? s_last_read[s->fd].error : 0, s->ssl.MBEDTLS_PRIVATE(state), s->ended ? ", ended" : "");
    }
    return TRUE;
}

static gboolean enough(gpointer d) { g_main_loop_quit(s_loop); return FALSE; }

static GPollFunc s_poll;
/* Counts the turns; when the loop doesn't rest, says what's ready */
static gint counted_poll(GPollFD *fds, guint count, gint timeout)
{
    static int inARow, said;
    gint r;
    s_turns++;
    inARow = timeout ? 0 : inARow + 1;
    r = s_poll(fds, count, timeout);
    if (inARow >= 300 && inARow < 304 && said++ < 24) {
        guint last = g_idle_add(enough, NULL);
        g_source_remove(last);
        say("  no rest (turn %d); ready:\n", inARow);
        for (guint id = 1; id < last; id++) {
            GSource *q = g_main_context_find_source_by_id(NULL, id);
            if (q && ((q->flags & (1 << G_HOOK_FLAG_USER_SHIFT)) || !g_source_get_ready_time(q)))
                say("    source %u \"%s\", priority %d, ready time %lld\n", id, g_source_get_name(q) ? g_source_get_name(q) : "", g_source_get_priority(q), (long long)g_source_get_ready_time(q));
        }
        for (guint i = 0; i < count; i++)
            if (fds[i].revents)
                say("    descriptor %d asked &%x has &%x\n", fds[i].fd, fds[i].events, fds[i].revents);
    }
    return r;
}

/* An upload: a new connection beside the site's open one */
static gboolean upload(gpointer address)
{
    static int number;
    Load *l = g_new0(Load, 1);
    GInputStream *body = g_memory_input_stream_new_from_data("a=b", 3, NULL);
    if (s_count == 400)
        return FALSE;
    l->address = g_strdup_printf("(upload %d) %s", ++number, (char *)address);
    l->message = soup_message_new("POST", address);
    soup_message_set_request_body(l->message, "application/x-www-form-urlencoded", body, 3);
    s_loads[s_count++] = l;
    s_left++;
    g_signal_connect(l->message, "network-event", G_CALLBACK(event), NULL);
    say("%6.0f ms: an upload starts\n", ms(g_get_monotonic_time()));
    soup_session_send_async(s_session, l->message, 100, NULL, answered, l);
    return TRUE;
}


int main(int argc, char **argv)
{
    char line[2048];
    FILE *f = argc > 2 ? fopen(argv[1], "r") : NULL;
    if (!f) { printf("H2Load LIST SECONDS [1]\n"); return 1; }
    s_out = fopen("/<Wimp$ScrapDir>/H2Load", "w");
    for (int i = 3; i < argc; i++)
        s_stay |= !strcmp(argv[i], "stay");
    if (argc > 3 && !strcmp(argv[3], "1"))
        setenv("Strada$HTTP2", "off", 1);
    gio_acornssl_register();
    s_loop = g_main_loop_new(NULL, FALSE);
    s_session = soup_session_new_with_options("max-conns", 100, "max-conns-per-host", 6, "idle-timeout", 600, "timeout", 0, "user-agent", "Mozilla/5.0 (X11; RISC OS armv7l) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/60.5 Safari/605.1.15", NULL);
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
    GPollFunc polls = g_main_context_get_poll_func(NULL);
    s_poll = polls;
    g_main_context_set_poll_func(NULL, counted_poll);
    for (int i = 3; i < argc; i++)
        if (!strncmp(argv[i], "https:", 6))
            g_timeout_add_full(-100, 20000, upload, argv[i], NULL);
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
