#!/bin/sh -e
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
sleep 1
"$OUT/test" "$PORT"
