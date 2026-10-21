#!/bin/sh -e
# Fetch the pinned sources into $DL (default build/dl) and check them.
cd "$(dirname "$0")/.."
. build/sources.conf
DL=${DL:-build/dl}
mkdir -p "$DL"
get () {
  [ -f "$DL/$1" ] || curl -fL -o "$DL/$1.part" "$2" && { [ -f "$DL/$1" ] || mv "$DL/$1.part" "$DL/$1"; }
  echo "$3  $DL/$1" | sha256sum -c --quiet || { echo "checksum wrong: $DL/$1" >&2; exit 1; }
  echo "$1: sha256 OK"
}
get "$WEBKIT_TARBALL" "$WEBKIT_URL" "$WEBKIT_SHA256"
get "$ICU_TARBALL" "$ICU_URL" "$ICU_SHA256"
