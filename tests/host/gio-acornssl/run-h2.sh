#!/bin/bash
# Copyright (C) 2026 Andrew Youll. BSD-2-Clause: see LICENSE.
# HTTP/2 through gio-acornssl on this machine, against nghttpd (nghttp2-server)
# with this machine's libsoup 3:  run-h2.sh MBEDTLS_SOURCE BUILD_ADDRESS
# Needs run-mbed.sh's certificates (made here if they aren't there).
set -e; cd "$(dirname "$0")"; SRC=$PWD/../../../gio-acornssl; HERE=$PWD
OUT=${TMPDIR:-/tmp}/gio-mbed-test; mkdir -p "$OUT/good" "$OUT/www"; cd "$OUT"
[ -f leaf.pem ] || {
openssl ecparam -name secp384r1 -genkey -noout -out ca.key; openssl req -x509 -key ca.key -subj "/CN=Test CA" -days 30 -out ca.pem
openssl ecparam -name prime256v1 -genkey -noout -out leaf.key; openssl req -new -key leaf.key -subj "/CN=localhost" -out leaf.csr
printf 'subjectAltName=DNS:localhost\n' > ext; openssl x509 -req -in leaf.csr -CA ca.pem -CAkey ca.key -CAcreateserial -days 30 -extfile ext -out leaf.pem; } 2>/dev/null
cp ca.pem "good/InetDBase:CertData"
python3 -I -c "
for n in range(120): open('www/f%d'%n,'wb').write(bytes((i*31+n)&255 for i in range(1000+n*7919)))"
cc -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers -g -fsanitize=address -DGIO_TLS_MBED -I"$SRC" -I"$1/include" "$HERE/h2.c" "$HERE/fake-acornssl.c" \
  "$SRC/gio-acornssl.c" "$SRC/tls-mbed.c" -o h2test -L"$2/library" -lmbedtls -lmbedx509 -lmbedcrypto $(pkg-config --cflags --libs libsoup-3.0 gio-2.0) -lpthread
PORT=$((20000 + RANDOM % 20000)); nghttpd -d www $PORT leaf.key leaf.pem > server.log 2>&1 & S=$!
# HTTP/1.1 as well: openssl's little file server doesn't do ALPN or keep a connection
P1=$((PORT + 1)); (cd www; python3 -I -c "
import http.server,ssl,socketserver
class H(http.server.SimpleHTTPRequestHandler):
    protocol_version='HTTP/1.1'
    def log_message(s,*a): pass
class T(socketserver.ThreadingMixIn,http.server.HTTPServer): request_queue_size=64; daemon_threads=True
c=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER); c.load_cert_chain('../leaf.pem','../leaf.key'); c.set_alpn_protocols(['http/1.1'])
s=T(('localhost',$P1),H); s.socket=c.wrap_socket(s.socket,server_side=True); s.serve_forever()") & S1=$!
sleep 1; bad=0
for t in 0 3; do
  for w in "$PORT 120 h2" "$P1 120 http1" "$P1 120 ws"; do
    echo -n "$t threads: "; (cd good; ASAN_OPTIONS=detect_leaks=0 TLS_TEST_THREADS=$t timeout 60 ../h2test $w) || { bad=1; echo FAILED; }
  done
done
# A TLS 1.3 session ticket just after the handshake once left the connection's
# "data to read" source always ready: 17 of 200 of these then hung.
for t in 0 3; do
  f=0; for i in $(seq 100); do (cd good; ASAN_OPTIONS=detect_leaks=0 TLS_TEST_THREADS=$t timeout 5 ../h2test $PORT 20 late > ../late.log 2>&1) || f=$((f + 1)); done
  echo "$t threads: 100 new connections, files read at a low priority: $f failed"; [ $f = 0 ] || bad=1
done
kill $S $S1; exit $bad
