#!/usr/bin/env python3
"""riscos-webkit: a pretend site with a login form, to test Strada's saved
passwords. GET / is the login page (username, password, Log in); POST
/login answers "Logged in as NAME" (any name and password are taken).
/change is a change-password form (old, new, new again).

  tests/ui/login-server.py [port [certificate key]]

With a certificate and key it serves https (Strada fills logins in by
itself only on https pages). In the QEMU kit: https://10.0.2.2:8443/ with a
certificate for IP 10.0.2.2 from a test CA added to the kit's CertData.

Copyright (c) 2026 Andrew Youll. BSD-2-Clause."""
import html, http.server, ssl, sys, urllib.parse

PORT = int(sys.argv[1]) if len(sys.argv) > 1 else 8443
CERT = sys.argv[2] if len(sys.argv) > 2 else None
KEY = sys.argv[3] if len(sys.argv) > 3 else None

PAGE = """<!DOCTYPE html><html><head><meta charset="utf-8"><title>%s</title>
<style>body{font-family:sans-serif;background:#eef;margin:3em}
form{background:#fff;padding:1.5em 2em;border:1px solid #99b;border-radius:6px;max-width:22em}
label{display:block;margin:.6em 0 .2em}input{font-size:1.1em;width:100%%}
button{margin-top:1em;font-size:1.1em;padding:.3em 1.2em}</style></head><body>%s</body></html>"""

LOGIN = """<h1>Example Shop</h1><form method="post" action="/login">
<label for="user">Email or username</label><input id="user" name="user" type="text" autocomplete="username">
<label for="pass">Password</label><input id="pass" name="pass" type="password" autocomplete="current-password">
<button type="submit">Log in</button></form><p><a href="/change">Change password</a></p>"""

CHANGE = """<h1>Change password</h1><form method="post" action="/login">
<label>Username</label><input name="user" type="text">
<label>Old password</label><input name="old" type="password">
<label>New password</label><input name="pass" type="password">
<label>New password again</label><input name="again" type="password">
<button type="submit">Change</button></form>"""


class Handler(http.server.BaseHTTPRequestHandler):
    def reply(self, title, body):
        data = (PAGE % (title, body)).encode()
        self.send_response(200)
        self.send_header('Content-Type', 'text/html; charset=utf-8')
        self.send_header('Content-Length', str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self):
        if self.path.startswith('/change'):
            self.reply('Change password', CHANGE)
        else:
            self.reply('Log in - Example Shop', LOGIN)

    def do_POST(self):
        length = int(self.headers.get('Content-Length', 0))
        form = urllib.parse.parse_qs(self.rfile.read(length).decode())
        user = form.get('user', [''])[0]
        self.reply('Welcome', '<h1>Logged in as %s</h1><p><a href="/">Log in again</a></p>' % html.escape(user))

    def log_message(self, fmt, *args):
        sys.stderr.write('%s %s\n' % (self.address_string(), fmt % args))


server = http.server.ThreadingHTTPServer(('', PORT), Handler)
if CERT:
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    context.load_cert_chain(CERT, KEY)
    server.socket = context.wrap_socket(server.socket, server_side=True)
server.serve_forever()
