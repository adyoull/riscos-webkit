/*
 * gio-acornssl.c on Linux, with fake-acornssl.c: GIO's TLS through the
 * backend the way libsoup uses it, against a local HTTP server (run.sh).
 *
 *   test PORT
 *
 * Checks: the backend is GIO's default; a blocking connection
 * (GSocketClient with TLS) sends a request and reads the whole reply; an
 * asynchronous one does the same through the main loop (handshake_async,
 * pollable reads and writes); the server's name reaches AcornSSL; closing
 * ends the AcornSSL session. Prints PASS/FAIL lines; exit status 0 if all
 * pass.
 */
#include "gio-acornssl.h"
#include <gio/gio.h>
#include <stdio.h>
#include <string.h>

extern char fake_acornssl_hostname[256];
extern int fake_acornssl_closed;

static int failures;
static guint16 port;

static void check(gboolean ok, const char* what)
{
    printf("%s: %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok)
        failures++;
}

static const char request[] = "GET / HTTP/1.0\r\nHost: localhost\r\n\r\n";

static void test_blocking(void)
{
    GError* error = NULL;
    GSocketClient* client = g_socket_client_new();
    g_socket_client_set_tls(client, TRUE);
    GSocketConnection* connection = g_socket_client_connect_to_host(client, "localhost", port, NULL, &error);
    check(connection != NULL, "blocking: connected with TLS");
    if (!connection) {
        printf("  %s\n", error->message);
        g_clear_error(&error);
        g_object_unref(client);
        return;
    }
    check(g_str_equal(fake_acornssl_hostname, "localhost"), "blocking: the server's name went to AcornSSL");

    GOutputStream* out = g_io_stream_get_output_stream(G_IO_STREAM(connection));
    gboolean wrote = g_output_stream_write_all(out, request, strlen(request), NULL, NULL, &error);
    check(wrote, "blocking: request written");

    GString* reply = g_string_new(NULL);
    GInputStream* in = g_io_stream_get_input_stream(G_IO_STREAM(connection));
    char buffer[1024];
    gssize got;
    while ((got = g_input_stream_read(in, buffer, sizeof buffer, NULL, &error)) > 0)
        g_string_append_len(reply, buffer, got);
    check(got == 0, "blocking: read to the end");
    check(g_str_has_prefix(reply->str, "HTTP/1.0 200"), "blocking: the reply is the server's");
    check(strstr(reply->str, "gio-acornssl test page") != NULL, "blocking: the whole page arrived");

    /* GSocketClient wraps the TLS connection in a GTcpWrapperConnection,
       which closes the socket itself; the AcornSSL session ends when the
       TLS connection goes. */
    int closedBefore = fake_acornssl_closed;
    check(g_io_stream_close(G_IO_STREAM(connection), NULL, &error), "blocking: closed");
    g_string_free(reply, TRUE);
    g_object_unref(connection);
    check(fake_acornssl_closed == closedBefore + 1, "blocking: the AcornSSL session ended with the connection");
    g_object_unref(client);
    g_clear_error(&error);
}

/* The asynchronous test: connect, write, read until the end, as
   callbacks on the main loop. */
typedef struct {
    GMainLoop* loop;
    GSocketConnection* connection;
    GString* reply;
    char buffer[512];
} AsyncTest;

static void async_read_done(GObject* source, GAsyncResult* result, gpointer data);

static void async_read_next(AsyncTest* test)
{
    GInputStream* in = g_io_stream_get_input_stream(G_IO_STREAM(test->connection));
    g_input_stream_read_async(in, test->buffer, sizeof test->buffer, G_PRIORITY_DEFAULT, NULL, async_read_done, test);
}

static void async_read_done(GObject* source, GAsyncResult* result, gpointer data)
{
    AsyncTest* test = data;
    GError* error = NULL;
    gssize got = g_input_stream_read_finish(G_INPUT_STREAM(source), result, &error);
    if (got > 0) {
        g_string_append_len(test->reply, test->buffer, got);
        async_read_next(test);
        return;
    }
    check(got == 0, "async: read to the end");
    if (error)
        printf("  %s\n", error->message);
    g_clear_error(&error);
    g_main_loop_quit(test->loop);
}

static void async_written(GObject* source, GAsyncResult* result, gpointer data)
{
    AsyncTest* test = data;
    GError* error = NULL;
    check(g_output_stream_write_all_finish(G_OUTPUT_STREAM(source), result, NULL, &error), "async: request written");
    g_clear_error(&error);
    async_read_next(test);
}

static void async_connected(GObject* source, GAsyncResult* result, gpointer data)
{
    AsyncTest* test = data;
    GError* error = NULL;
    test->connection = g_socket_client_connect_to_host_finish(G_SOCKET_CLIENT(source), result, &error);
    check(test->connection != NULL, "async: connected with TLS (handshake_async)");
    if (!test->connection) {
        printf("  %s\n", error->message);
        g_clear_error(&error);
        g_main_loop_quit(test->loop);
        return;
    }
    GOutputStream* out = g_io_stream_get_output_stream(G_IO_STREAM(test->connection));
    g_output_stream_write_all_async(out, request, strlen(request), G_PRIORITY_DEFAULT, NULL, async_written, test);
}

static void test_async(void)
{
    AsyncTest test = { g_main_loop_new(NULL, FALSE), NULL, g_string_new(NULL), { 0 } };
    GSocketClient* client = g_socket_client_new();
    g_socket_client_set_tls(client, TRUE);
    g_socket_client_connect_to_host_async(client, "localhost", port, NULL, async_connected, &test);
    g_main_loop_run(test.loop);
    check(g_str_has_prefix(test.reply->str, "HTTP/1.0 200"), "async: the reply is the server's");
    check(strstr(test.reply->str, "gio-acornssl test page") != NULL, "async: the whole page arrived");
    if (test.connection) {
        g_io_stream_close(G_IO_STREAM(test.connection), NULL, NULL);
        g_object_unref(test.connection);
    }
    g_string_free(test.reply, TRUE);
    g_main_loop_unref(test.loop);
    g_object_unref(client);
}

int main(int argc, char** argv)
{
    if (argc != 2)
        return 2;
    port = atoi(argv[1]);
    gio_acornssl_register();

    GTlsBackend* backend = g_tls_backend_get_default();
    check(g_str_equal(G_OBJECT_TYPE_NAME(backend), "GioAcornsslBackend"), "the backend is GIO's default");
    check(g_tls_backend_supports_tls(backend), "the backend supports TLS");

    test_blocking();
    test_async();
    printf("%s\n", failures ? "SOME FAILED" : "ALL PASSED");
    return failures ? 1 : 0;
}
