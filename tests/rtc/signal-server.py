#!/usr/bin/env python3
"""riscos-webkit: a small web server for the WebRTC tests. Serves this
folder's pages, and passes signalling messages between two pages:
POST /signal/<to> stores a message for page <to>, GET /signal/<me> waits
(up to 20 s) for the next one for <me> (204 if none).

  tests/rtc/signal-server.py [port [tls-port]]   (default 8000, all addresses)

With a tls-port, the same pages and messages are on HTTPS too, with a
certificate of its own made at start (openssl): getUserMedia() and
getDisplayMedia() need a secure page, which plain http is only on
localhost. Strada takes the certificate with --ignore-tls-errors.

Copyright (c) 2026 Andrew Youll. BSD-2-Clause."""
import http.server, os, queue, sys, threading

queues = {}
lock = threading.Lock()

def q(name):
    with lock:
        return queues.setdefault(name, queue.Queue())

class Handler(http.server.SimpleHTTPRequestHandler):
    def __init__(self, *a, **k):
        super().__init__(*a, directory=os.path.dirname(os.path.abspath(__file__)), **k)

    def end_headers(self):
        self.send_header('Cache-Control', 'no-store')
        # Pages opened from files (origin "null") post and poll here too
        self.send_header('Access-Control-Allow-Origin', '*')
        super().end_headers()

    def do_GET(self):
        if self.path.startswith('/signal/'):
            try:
                body = q(self.path[8:]).get(timeout=20)
            except queue.Empty:
                self.send_response(204); self.end_headers(); return
            self.send_response(200)
            self.send_header('Content-Type', 'application/json')
            self.send_header('Content-Length', str(len(body)))
            self.end_headers()
            self.wfile.write(body)
            return
        super().do_GET()

    def do_POST(self):
        if self.path.startswith('/signal/'):
            n = int(self.headers.get('Content-Length', 0))
            q(self.path[8:]).put(self.rfile.read(n))
            self.send_response(204); self.end_headers(); return
        self.send_response(404); self.end_headers()

    def log_message(self, fmt, *args):
        sys.stderr.write('%s %s\n' % (self.address_string(), fmt % args))

port = int(sys.argv[1]) if len(sys.argv) > 1 else 8000
if len(sys.argv) > 2:
    import ssl, subprocess, tempfile
    folder = tempfile.mkdtemp()
    cert, key = os.path.join(folder, 'cert.pem'), os.path.join(folder, 'key.pem')
    subprocess.run(['openssl', 'req', '-x509', '-newkey', 'ec', '-pkeyopt', 'ec_paramgen_curve:prime256v1', '-nodes', '-days', '30',
                    '-subj', '/CN=riscos-webkit test', '-keyout', key, '-out', cert],
                   check=True, capture_output=True)
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    context.load_cert_chain(cert, key)
    # TLS 1.2: what RISC OS's AcornSSL speaks
    context.maximum_version = ssl.TLSVersion.TLSv1_2
    tls = http.server.ThreadingHTTPServer(('', int(sys.argv[2])), Handler)
    tls.socket = context.wrap_socket(tls.socket, server_side=True)
    threading.Thread(target=tls.serve_forever, daemon=True).start()
http.server.ThreadingHTTPServer(('', port), Handler).serve_forever()
