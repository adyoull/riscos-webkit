#!/bin/sh -e
# Copyright (C) 2026 Andrew Youll. BSD-2-Clause: see LICENSE.
# gio-acornssl's host test: build gio-acornssl.c with fake-acornssl.c
# against Linux's GIO, serve a page, run test.c against it.
cd "$(dirname "$0")"
SRC=../../../gio-acornssl
OUT=${TMPDIR:-/tmp}/gio-acornssl-test
rm -rf "$OUT" && mkdir -p "$OUT/www"
cc -Wall -Wextra -Wno-unused-parameter -Werror -g -fsanitize=address,undefined \
  -I"$SRC" test.c fake-acornssl.c "$SRC/gio-acornssl.c" -o "$OUT/test" \
  $(pkg-config --cflags --libs gio-2.0)
printf '<html><title>gio-acornssl test page</title></html>\n' > "$OUT/www/index.html"
PORT=$((20000 + $$ % 20000))
python3 -m http.server "$PORT" --bind 127.0.0.1 --directory "$OUT/www" > "$OUT/server.log" 2>&1 &
SERVER=$!
trap 'kill $SERVER 2>/dev/null' EXIT
# a CA and a certificate it signed, for the certificate checks
openssl req -x509 -newkey rsa:2048 -nodes -keyout "$OUT/ca.key" -subj "/CN=Test CA" -days 1 -out "$OUT/ca.pem" 2>/dev/null
openssl req -newkey rsa:2048 -nodes -keyout "$OUT/leaf.key" -subj "/CN=localhost" -out "$OUT/leaf.csr" 2>/dev/null
openssl x509 -req -in "$OUT/leaf.csr" -CA "$OUT/ca.pem" -CAkey "$OUT/ca.key" -CAcreateserial -days 1 -out "$OUT/leaf.pem" 2>/dev/null
openssl x509 -in "$OUT/ca.pem" -outform DER -out "$OUT/ca.der"
openssl x509 -in "$OUT/leaf.pem" -outform DER -out "$OUT/leaf.der"
sleep 1
G_DEBUG=fatal-warnings "$OUT/test" "$PORT" "$OUT"
