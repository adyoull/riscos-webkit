#!/bin/sh -e
# Copyright (C) 2026 Andrew Youll. BSD-2-Clause: see LICENSE.
# libgpg-error's lock-obj-pub header for RISC OS (UnixLib), printed to
# stdout.  libgpg-error's own gen-lock-obj.sh assumes that
# PTHREAD_MUTEX_INITIALIZER is all zero bytes; UnixLib's isn't (it has a
# 'M' tag and the mutex type), so the bytes come from a compiled
# PTHREAD_MUTEX_INITIALIZER.   gen-gpgrt-lock-obj.sh UNIXLIB_INCLUDE_DIR
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
cat > "$T/m.c" <<'EOC'
#include <pthread.h>
pthread_mutex_t mtx = PTHREAD_MUTEX_INITIALIZER;
EOC
arm-riscos-gnueabihf-gcc -isystem "$1" -c "$T/m.c" -o "$T/m.o"
arm-riscos-gnueabihf-objcopy -O binary -j .data "$T/m.o" "$T/m.bin"
bytes=$(od -An -tu1 -v "$T/m.bin" | tr -s ' ' '\n' | grep -v '^$')
n=$(echo "$bytes" | wc -l)
cat <<EOH
## lock-obj-pub for RISC OS (UnixLib), made by riscos-webkit's
## tools/gen-gpgrt-lock-obj.sh from UnixLib's PTHREAD_MUTEX_INITIALIZER
## To be included by mkheader into gpg-error.h

typedef struct
{
  long _vers;
  union {
    volatile char _priv[$n];
    long _x_align;
    long *_xp_align;
  } u;
} gpgrt_lock_t;

EOH
printf '#define GPGRT_LOCK_INITIALIZER {1,{{%s}}}\n' "$(echo $bytes | tr ' ' ',')"
