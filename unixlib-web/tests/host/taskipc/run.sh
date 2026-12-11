#!/bin/sh -e
# tests/riscos/taskipc.c's logic on Linux (riscos-unixlib-web W7): the two
# "tasks" are processes, the Wimp calls are stand-ins (taskipc-host.h).
cd "$(dirname "$0")"
mkdir -p out
gcc -O1 -g -Wall -Wno-pointer-to-int-cast -Wno-int-to-pointer-cast -DTASKIPC_HOST \
  -include stdint.h -I. ../../riscos/taskipc.c -o out/taskipc -lpthread
./out/taskipc 2> out/log || { cat out/log; exit 1; }
grep -E "^(PASS|FAIL|INFO)|child:" out/log
! grep -q "^FAIL" out/log
grep -q "8 PASS, 0 FAIL\|[0-9]* PASS, 0 FAIL" out/log
