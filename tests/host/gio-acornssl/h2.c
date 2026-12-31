/* Copyright (C) 2026 Andrew Youll. BSD-2-Clause: see LICENSE. */
/* HTTP/2 by libsoup over gio-acornssl and Mbed TLS: h2 PORT FILES h2|http1|ws
   Loads FILES files of the server's at once, each checked, twice (the second
   time over the connection kept). ws: a message that asks for HTTP/1.1.
   late: h2 with the files read at a low priority. After each round the loop must be quiet:
   a "data to read" source that's always ready stops everything below it. */
#include <gio-acornssl.h>
#include <libsoup/soup.h>
#include <stdlib.h>
#include <string.h>

static int s_left, s_bad, s_h2, s_connections, s_force, s_late;
static GMainLoop* s_loop;

static void event(SoupMessage* m, GSocketClientEvent e, GIOStream* c, gpointer d)
{
    if (e == G_SOCKET_CLIENT_CONNECTED)
        s_connections++;
}

/* How often the loop turns in 200 ms with nothing to do */
static gboolean over(gpointer d) { *(int*)d = 1; return FALSE; }
static int quiet_turns(void)
{
    int turns = 0, done = 0;
    g_timeout_add_full(G_PRIORITY_HIGH, 200, over, &done, NULL);
    while (!done) {
        g_main_context_iteration(NULL, TRUE);
        turns++;
    }
    return turns;
}

static void loaded(GObject* session, GAsyncResult* result, gpointer data)
{
    GError* error = NULL;
    SoupMessage* m = soup_session_get_async_result_message(SOUP_SESSION(session), result);
    GBytes* body = soup_session_send_and_read_finish(SOUP_SESSION(session), result, &error);
    int n = GPOINTER_TO_INT(data);
    gsize size = 0;
    const char* bytes = body ? g_bytes_get_data(body, &size) : NULL;
    gsize want = 1000 + n * 7919;
    int good = !error && soup_message_get_status(m) == 200 && size == want;
    for (gsize i = 0; good && i < size; i++)
        good = (guint8)bytes[i] == (guint8)((i * 31 + n) & 255);
    if (!good) {
        s_bad++;
        g_printerr("file %d: %s, status %d, %zu of %zu bytes\n", n, error ? error->message : "wrong", soup_message_get_status(m), size, want);
    }
    if (soup_message_get_http_version(m) == SOUP_HTTP_2_0)
        s_h2++;
    g_clear_error(&error);
    if (body)
        g_bytes_unref(body);
    if (!--s_left)
        g_main_loop_quit(s_loop);
}

int main(int argc, char** argv)
{
    int port = atoi(argv[1]), files = atoi(argv[2]);
    if (!strcmp(argv[3], "http1"))
        g_setenv("Strada$HTTP2", "off", TRUE);
    s_force = !strcmp(argv[3], "ws"); s_late = !strcmp(argv[3], "late");
    gio_acornssl_register();
    s_loop = g_main_loop_new(NULL, FALSE);
    SoupSession* session = NULL;
    for (int round = 0; round < 2; round++) {
        if (!session)
            session = soup_session_new_with_options("max-conns", 256, "max-conns-per-host", 6, NULL);
        gint64 began = g_get_monotonic_time();
        s_left = files; s_h2 = 0;
        for (int n = 0; n < files; n++) {
            char* uri = g_strdup_printf("https://localhost:%d/f%d", port, n);
            SoupMessage* m = soup_message_new("GET", uri);
            if (s_force)
                soup_message_set_force_http1(m, TRUE);
            g_signal_connect(m, "network-event", G_CALLBACK(event), NULL);
            soup_session_send_and_read_async(session, m, s_late ? G_PRIORITY_LOW : G_PRIORITY_DEFAULT, NULL, loaded, GINT_TO_POINTER(n));
            g_object_unref(m); g_free(uri);
        }
        g_main_loop_run(s_loop);
        g_print("%s round %d: %d files, %d by HTTP/2, %d bad, %d connections so far, %.0f ms\n", argv[3], round + 1, files, s_h2, s_bad, s_connections, (g_get_monotonic_time() - began) / 1000.0);
        if (s_h2 != (strcmp(argv[3], "h2") && !s_late ? 0 : files))
            s_bad++;
        int turns = quiet_turns();
        if (turns > 100) {
            g_print("  the loop turned %d times in 200 ms with nothing to do\n", turns);
            s_bad++;
        }
    }
    soup_session_abort(session);
    g_object_unref(session);
    while (g_main_context_iteration(NULL, FALSE)) { }
    return s_bad != 0;
}
