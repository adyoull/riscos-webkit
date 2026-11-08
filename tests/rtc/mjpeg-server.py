#!/usr/bin/env python3
"""riscos-webkit: a stand-in for a phone running IP Webcam, to test Strada's
network camera (MiniBrowser$Camera). Serves /video as IP Webcam does: an
endless multipart/x-mixed-replace stream of JPEG pictures (each part with
its Content-Type and Content-Length), here a moving picture with a clock.

  tests/rtc/mjpeg-server.py [port [fps]]     (default 8080, 15 pictures a second)

Then on RISC OS: *Set MiniBrowser$Camera http://<this machine>:8080/video
(in the QEMU kit, http://10.0.2.2:8080/video). Needs Pillow.

Copyright (c) 2026 Andrew Youll. BSD-2-Clause."""
import http.server, io, math, sys, time
from PIL import Image, ImageDraw, ImageFont

PORT = int(sys.argv[1]) if len(sys.argv) > 1 else 8080
FPS = float(sys.argv[2]) if len(sys.argv) > 2 else 15
BOUNDARY = 'Ba4oTvQMY8ew04N8dcnM'

def font(size):
    for name in ('DejaVuSans-Bold.ttf', '/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf'):
        try:
            return ImageFont.truetype(name, size)
        except OSError:
            pass
    return ImageFont.load_default()

BIG, SMALL = font(40), font(26)

def picture(n, start):
    img = Image.new('RGB', (640, 480), (20, 60, 110))
    d = ImageDraw.Draw(img)
    # A ball going round, so that movement shows
    a = n / FPS * 2
    x, y = 320 + 200 * math.cos(a), 250 + 120 * math.sin(a)
    d.ellipse((x - 40, y - 40, x + 40, y + 40), fill=(255, 200, 40))
    d.text((24, 20), 'Phone camera (stand-in)', font=BIG, fill=(255, 255, 255))
    t = time.time() - start
    d.text((24, 420), 'picture %d   %d:%02d' % (n, t // 60, t % 60), font=SMALL, fill=(255, 255, 255))
    out = io.BytesIO()
    img.save(out, 'JPEG', quality=80)
    return out.getvalue()

class Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.0'

    def do_GET(self):
        if self.path.split('?')[0] != '/video':
            self.send_response(404); self.end_headers(); return
        self.send_response(200)
        self.send_header('Content-Type', 'multipart/x-mixed-replace;boundary=' + BOUNDARY)
        self.send_header('Cache-Control', 'no-store')
        self.end_headers()
        start, n = time.time(), 0
        try:
            while True:
                jpeg = picture(n, start)
                self.wfile.write(('--%s\r\nContent-Type: image/jpeg\r\nContent-Length: %d\r\n\r\n' % (BOUNDARY, len(jpeg))).encode())
                self.wfile.write(jpeg)
                self.wfile.write(b'\r\n')
                n += 1
                time.sleep(max(0, start + n / FPS - time.time()))
        except (BrokenPipeError, ConnectionResetError):
            pass

    def log_message(self, fmt, *args):
        sys.stderr.write('%s %s\n' % (self.address_string(), fmt % args))

http.server.ThreadingHTTPServer(('', PORT), Handler).serve_forever()
