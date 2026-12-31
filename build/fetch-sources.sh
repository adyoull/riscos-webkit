#!/bin/sh -e
# Copyright (C) 2026 Andrew Youll. BSD-2-Clause: see LICENSE.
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
echo "$DEPS" | while read pool f sum; do
  [ -n "$f" ] || continue
  get "$f" "https://archive.ubuntu.com/ubuntu/pool/main/$pool/$f" "$sum"
done
mkdir -p "$DL/git"
echo "$GITS" | while read name url tag commit; do
  [ -n "$name" ] || continue
  [ -d "$DL/git/$name" ] || git clone -q --depth 1 --branch "$tag" --recurse-submodules --shallow-submodules "$url" "$DL/git/$name"
  [ "$(git -C "$DL/git/$name" rev-parse HEAD)" = "$commit" ] || { echo "$name: not $tag ($commit)" >&2; exit 1; }
  echo "$name $tag: commit OK"
done
