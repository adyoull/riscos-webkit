# riscos-webkit

WebKit for RISC OS: the start of a web browser port. Built with
riscos-crossdev (GCCSDK GCC 10.2, `arm-riscos-gnueabihf`, static) and
riscos-unixlib-web (an experimental UnixLib for this port only).

**Private, work in progress.** AI (Anthropic's Claude) has been used as a
coding assistant on this port.

## Now: JavaScriptCore on its own

WebKitGTK 2.44.0's JSCOnly port: the `jsc` shell, interpreter only
(CLoop: no JIT, no WebAssembly), static, system malloc, ICU 74.2 linked
in. 2.44 is the newest WebKit that builds with GCC 10.2 (2.46 needs GCC
12.2 and C++23) and the last that draws with Cairo.

```sh
build/fetch-sources.sh     # WebKitGTK and ICU from Ubuntu's archive, checked
build/build-icu.sh         # ICU: host tools, then static RISC OS libraries
build/build-jsc.sh         # jsc -> build/work/jsc,ff8
build/package-jsctest.sh   # out/JSCTest.zip for the Pi
```

Settings in `build/env.sh`: `RCD_DIR` (riscos-crossdev with its
toolchain), `UNIXLIB_WEB` (riscos-unixlib-web, `make lib` done).

## Patches

- `patches/webkitgtk-2.44.0-riscos.diff`: `OS(RISCOS)` (a Unix-like
  system without `__unix__`); no Capstone disassembler; machine context
  from UnixLib's `mcontext_t` (`gregs[16]`); threads suspended for the
  garbage collector through UnixLib's `pthread_suspend_thread` /
  `pthread_get_thread_registers` (not signals); no `statvfs`, no
  `mincore`.
- `patches/icu-74.2-riscos.diff`: `config/mh-unknown` from `mh-linux`.

Needs riscos-unixlib-web with W3 (suspend really suspends) and W5
(`mkdtemp`).

## Tests

`tests/riscos/`: JavaScript tests (basics and ICU, garbage collection,
async and timers, threads with Atomics, timings) and Obey files, packed
into JSCTest.zip.
