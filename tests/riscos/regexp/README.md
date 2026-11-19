# Regexp JIT differential tests (jsc shell)

- `rxfuzz.js`: generates COUNT patterns from SEED (groups, named groups,
  look-arounds, back-references, classes with Latin-1 letters, every flag)
  and runs each on 12 strings (exec with indices, replace, split, test,
  match). Prints a hash per 100 patterns and a total. Run it twice, with
  `JSC_useRegExpJIT true` and `false`: the outputs must be identical.
  `jsc rxfuzz.js -- SEED COUNT`
- `rxfuzz2.js`: the same, plus `-- SEED COUNT -2 FROM` prints each pattern
  before trying it (finds the one that crashes or hangs).
- `rxone.js`: replays pattern ONLY of a run with the same strings, with the
  pattern/flags taken from its VARIANTS table, marking each step.

On a Pi 4 (2026-11-19, WebKit 2.52 jsc through jscload): seeds 777 and
4242, 10000 patterns each (8783 and 8780 valid): identical with the JIT on
and off, after the YarrJIT r4 fix. Before it, pattern 6 of seed 777,
`/(?<n600>[à-ÿ])/gimsuyd`, crashed or hung the shell.

Use `JSCTEST_timeout` (seconds) with `JSCTEST_hardTimeout` so a hang ends
the run (needs the CPUTimePOSIX.cpp fix: UnixLib has no CPU-time clocks).
