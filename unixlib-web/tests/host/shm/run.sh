#!/bin/sh -e
# Host test for sys/shm-own.c: two programs changing the shared table at once.
cd "$(dirname "$0")"
mkdir -p out
gcc -std=gnu17 -O2 -g -no-pie -ftrivial-auto-var-init=zero -D__ARM_EABI__ -w -Ifake -include fake/ints.h \
  ../../../libunixlib/sys/shm-own.c test_shm.c -o out/test_shm
exec timeout 60 ./out/test_shm "$@"
