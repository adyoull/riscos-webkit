#!/bin/bash -e
# Copyright (C) 2026 Andrew Youll. BSD-2-Clause: see LICENSE.
# gio-acornssl with the real Mbed TLS on this machine:
#   run-mbed.sh MBEDTLS_SOURCE BUILD_THREAD BUILD_ADDRESS
# (Mbed TLS 3.6 with MBEDTLS_THREADING_C and _PTHREAD, built twice, with
# -fsanitize=thread and -fsanitize=address.) TLS 1.3 and 1.2, 0 and 3
# threads, a certificate it can't verify, connections given up part way.
cd "$(dirname "$0")"; SRC=$PWD/../../../gio-acornssl; HERE=$PWD
OUT=${TMPDIR:-/tmp}/gio-mbed-test; mkdir -p "$OUT/good" "$OUT/none"; cd "$OUT"
[ -f leaf.pem ] || {
openssl ecparam -name secp384r1 -genkey -noout -out ca.key; openssl req -x509 -key ca.key -subj "/CN=Test CA" -days 30 -out ca.pem
openssl ecparam -name prime256v1 -genkey -noout -out leaf.key; openssl req -new -key leaf.key -subj "/CN=localhost" -out leaf.csr
printf 'subjectAltName=DNS:localhost\n' > ext; openssl x509 -req -in leaf.csr -CA ca.pem -CAkey ca.key -CAcreateserial -days 30 -extfile ext -out leaf.pem
openssl req -x509 -newkey rsa:2048 -nodes -keyout o.key -subj "/CN=Another CA" -days 30 -out other.pem; } 2>/dev/null
cp ca.pem "good/InetDBase:CertData"; cp other.pem "none/InetDBase:CertData"
# GLib's locks are its own (futexes), which the checker can't see
printf 'called_from_lib:libglib-2.0\ncalled_from_lib:libgio-2.0\ncalled_from_lib:libgobject-2.0\nmutex:_get_type\n' > supp
bad=0
for k in thread address; do
  B=$2; [ $k = address ] && B=$3
  cc -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers -Werror -g -fsanitize=$k -DGIO_TLS_MBED -I"$SRC" -I"$1/include" "$HERE/mbed.c" "$HERE/fake-acornssl.c" \
    "$SRC/gio-acornssl.c" "$SRC/tls-mbed.c" -o mbed-$k -L"$B/library" -lmbedtls -lmbedx509 -lmbedcrypto $(pkg-config --cflags --libs gio-2.0) -lpthread
  for v in 1_3 1_2; do
    PORT=$((20000 + RANDOM % 20000))
    openssl s_server -accept $PORT -cert leaf.pem -key leaf.key -tls$v -www -quiet > server.log 2>&1 & S=$!; sleep 1
    for t in 0 3; do for w in "8 20 ok" "8 4 bad" "8 30 close"; do
      d=good; [ "${w##* }" = bad ] && d=none
      echo -n "$k TLS $v, $t threads: "
      (cd $d; TSAN_OPTIONS="suppressions=$OUT/supp halt_on_error=0" ASAN_OPTIONS=detect_leaks=1 TLS_TEST_THREADS=$t "../mbed-$k" $PORT $w 2> ../err.txt) || { bad=1; echo FAILED; head -40 err.txt; }
      
    done; done
    kill $S
  done
done
exit $bad
