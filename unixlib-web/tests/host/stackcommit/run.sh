#!/bin/sh -e
# Host test for pthread/stackcommit.c (__unixlib_commit_range).
cd "$(dirname "$0")"
mkdir -p out
gcc -O1 -g -Wall -Ifake ../../../libunixlib/pthread/stackcommit.c test_stackcommit.c -o out/test_stackcommit
./out/test_stackcommit
