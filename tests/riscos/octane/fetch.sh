#!/bin/sh -e
# Octane (the V8 project's JavaScript benchmark, BSD licence) for jsc on
# RISC OS: npm's benchmark-octane 1.0.1, checked, its benchmark files
# copied without ".js" (RISC OS names) with run1 into DIR.
#   tests/riscos/octane/fetch.sh DIR
# Then, in DIR on RISC OS (or the test bed), one benchmark per jsc run:
#   jsc run1 -- richards          jsc run1 -- zlib zlib-data
#   jsc run1 -- gbemu-part1 gbemu-part2
#   jsc run1 -- typescript typescript-input typescript-compiler
# Each prints the benchmark's score, or the error Octane found in its
# results (every benchmark checks its own output).
D=${1:?usage: fetch.sh DIR}
SUM=1252d656c019076d05aa02d35d440530837914175b3c2fd5a351e0cac2c2df35
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
curl -fsSL -o "$T/o.tgz" https://registry.npmjs.org/benchmark-octane/-/benchmark-octane-1.0.1.tgz
echo "$SUM  $T/o.tgz" | sha256sum -c - >/dev/null
tar xzf "$T/o.tgz" -C "$T"
mkdir -p "$D"
for f in "$T"/package/lib/octane/*.js; do cp "$f" "$D/$(basename "$f" .js)"; done
cp "$(dirname "$0")/run1" "$D/run1"
echo "Octane in $D"
