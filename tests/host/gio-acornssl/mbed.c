/* Copyright (C) 2026 Andrew Youll. BSD-2-Clause: see LICENSE. */
/* gio-acornssl with Mbed TLS (tls-mbed.c), handshakes on threads: many
   connections at once to a local server, asynchronously, as libsoup makes
   them. mbed PORT COUNT ROUNDS WHAT, WHAT: "ok" (each must read a page),
   "bad" (each must be refused for its certificate) or "close" (half are
   closed or cancelled part of the way). Run by run-mbed.sh. */
#include "gio-acornssl.h"
#include <gio/gio.h>
#include <stdlib.h>
#include <string.h>

static GMainLoop* loop;
static int left, good, refused, cancelled, other, wakes;
static int port;
static const char* what;

typedef struct { GSocketConnection* plain; GIOStream* tls; GCancellable* cancel; GString* got; char buffer[4096]; int n; } One;

static void over(One* o)
{
    if (o->tls) { g_io_stream_close(o->tls, NULL, NULL); g_object_unref(o->tls); }
    g_clear_object(&o->plain);
    g_object_unref(o->cancel);
    g_string_free(o->got, TRUE);
    g_free(o);
    if (!--left)
        g_main_loop_quit(loop);
}

static void failed(One* o, GError* e)
{
    if (g_error_matches(e, G_TLS_ERROR, G_TLS_ERROR_BAD_CERTIFICATE)) refused++;
    else if (g_error_matches(e, G_IO_ERROR, G_IO_ERROR_CANCELLED)) cancelled++;
    else { other++; g_printerr("%s\n", e->message); }
    g_error_free(e);
    over(o);
}

static void reading(GObject* s, GAsyncResult* r, gpointer p)
{
    One* o = p; GError* e = NULL;
    gssize n = g_input_stream_read_finish(G_INPUT_STREAM(s), r, &e);
    if (n < 0) { failed(o, e); return; }
    if (n) {
        g_string_append_len(o->got, o->buffer, n);
        g_input_stream_read_async(G_INPUT_STREAM(s), o->buffer, sizeof o->buffer, 0, o->cancel, reading, o);
        return;
    }
    if (strstr(o->got->str, "200")) good++; else other++;
    over(o);
}

static void written(GObject* s, GAsyncResult* r, gpointer p)
{
    One* o = p; GError* e = NULL;
    if (!g_output_stream_write_all_finish(G_OUTPUT_STREAM(s), r, NULL, &e)) { failed(o, e); return; }
    g_input_stream_read_async(g_io_stream_get_input_stream(o->tls), o->buffer, sizeof o->buffer, 0, o->cancel, reading, o);
}

static void shaken(GObject* c, GAsyncResult* r, gpointer p)
{
    One* o = p; GError* e = NULL;
    static const char request[] = "GET / HTTP/1.0\r\n\r\n";
    if (!g_tls_connection_handshake_finish(G_TLS_CONNECTION(c), r, &e)) { failed(o, e); return; }
    GTlsCertificate* certificate = g_tls_connection_get_peer_certificate(G_TLS_CONNECTION(c));
    if (!certificate) g_error("no certificate");
    g_output_stream_write_all_async(g_io_stream_get_output_stream(o->tls), request, sizeof request - 1, 0, o->cancel, written, o);
}

static gboolean give_up(gpointer p) { g_cancellable_cancel(p); return G_SOURCE_REMOVE; }

static void connected(GObject* c, GAsyncResult* r, gpointer p)
{
    One* o = p; GError* e = NULL;
    o->plain = g_socket_client_connect_to_host_finish(G_SOCKET_CLIENT(c), r, &e);
    if (!o->plain) { failed(o, e); return; }
    GSocketConnectable* name = g_network_address_new("localhost", port);
    o->tls = g_tls_client_connection_new(G_IO_STREAM(o->plain), name, &e);
    g_object_unref(name);
    if (!o->tls) { failed(o, e); return; }
    if (!strcmp(what, "close") && (o->n & 1))
        g_timeout_add_full(0, o->n % 23, give_up, g_object_ref(o->cancel), g_object_unref);
    g_tls_connection_handshake_async(G_TLS_CONNECTION(o->tls), 0, o->cancel, shaken, o);
}

static gboolean tick(gpointer p) { wakes++; return G_SOURCE_CONTINUE; }
static gboolean too_long(gpointer p) { g_error("still %d after 100 s", left); return FALSE; }

int main(int argc, char** argv)
{
    port = atoi(argv[1]);
    int count = atoi(argv[2]), rounds = atoi(argv[3]);
    what = argv[4];
    gio_acornssl_register();
    loop = g_main_loop_new(NULL, FALSE);
    g_timeout_add(1000, tick, NULL);
    g_timeout_add_seconds(100, too_long, NULL);
    GSocketClient* client = g_socket_client_new();
    for (int round = 0; round < rounds; round++) {
        left = count;
        for (int i = 0; i < count; i++) {
            One* o = g_new0(One, 1);
            o->cancel = g_cancellable_new();
            o->got = g_string_new(NULL);
            o->n = i + round;
            g_socket_client_connect_to_host_async(client, "127.0.0.1", port, o->cancel, connected, o);
        }
        g_main_loop_run(loop);
    }
    g_object_unref(client);
    g_print("%s: %d good, %d refused, %d cancelled, %d other\n", what, good, refused, cancelled, other);
    int all = count * rounds;
    if (!strcmp(what, "ok")) return good != all;
    if (!strcmp(what, "bad")) return refused != all;
    return other || good + cancelled != all;
}
