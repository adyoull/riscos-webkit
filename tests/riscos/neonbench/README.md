# neonbench

Times the WTF string routines that Strada 0.0.0.204 moved to 32-bit NEON
against the same source built with `RISCOS_NO_ARMV7_NEON_PATHS` (the code as
before: plain C, memcmp, or simde's emulation of AArch64 instructions), and
first checks `equal()` against a plain loop (lengths 0-100, misaligned).

    build/env.sh's TC set, then: tests/riscos/neonbench/build.sh OUTDIR

gives `NEONBench,ff8` and `NEONBenchOld,ff8` (AIF, linked with
riscos-unixlib-web). Run them single-tasking, each with its output
redirected (`NEONBench { > file }`): in a TaskWindow both stopped with
"Illegal Instruction" on a VFP instruction just after `clock_gettime`
(the VFP context seems lost when the TaskWindow is switched out; reported
to UnixLib). Each test repeats for at least 2 s.

Results from the Pi 4 (12 Dec 2026) are in `results-2026-12-12.txt`. The
first run found 0.0.0.204-207's NEON `equal()` 2-4 times slower than the
old memcmp at every length (its unalignedLoad()s were memcpy calls: GCC
assumes strict alignment here); `riscosEqualBytes` (StringCommon.h) fixed
it for 0.0.0.208. The `find 8-bit char, 64 KB` line is not valid (the
compiler hoists the call out of the loop).
