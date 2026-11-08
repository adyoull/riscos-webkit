#!/usr/bin/env python3
"""riscos-webkit: a small web server for the WebRTC tests. Serves this
folder's pages, and passes signalling messages between two pages:
POST /signal/<to> stores a message for page <to>, GET /signal/<me> waits
(up to 20 s) for the next one for <me> (204 if none).

  tests/rtc/signal-server.py [port]     (default 8000, all addresses)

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

http.server.ThreadingHTTPServer(('', int(sys.argv[1]) if len(sys.argv) > 1 else 8000), Handler).serve_forever()
