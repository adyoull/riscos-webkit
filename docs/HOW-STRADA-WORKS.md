# How Strada works and is built

Strada is WebKit (WebKitGTK 2.54.6) on RISC OS. These drawings show its three
tasks, what's inside the program, the JITs, how pages and video reach the
screen, what runs on which core, and how it is built and started. They
describe build 1.0.0.486.

The pictures are made by [`diagrams/make-diagrams.py`](diagrams/make-diagrams.py):
change the text there, run it and commit what it writes.

## The three tasks

The browser starts a task for the network and one for pages. On a Pi 4 with MWC each
tab has a page task of its own (below). Elsewhere the tabs share one, because each
costs a good deal of memory and address space. A
site with extra security, and a private window, gets a page task of its own. A
page that crashes takes its task with it, and any other tabs in that task show
a "Try again" button; the browser itself carries on.

If the network task ends, Strada starts another and open pages stay as they are. If
four in a row end as they start, a box says that pages can't load.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="diagrams/tasks-dark.svg">
  <img alt="Strada, WebKit network and WebKit web content, and what passes between them" src="diagrams/tasks.svg">
</picture>

### A task for each tab

On a Pi 4 with MWC 1.24 or later (from 0.0.0.429), each tab has a page task of
its own, with the page's memory in that task's slot instead of
dynamic areas. It's off on the ARMX6 and on RISC OS on Linux.
`*Set Strada$TabTasks on` or `off` before starting Strada chooses it yourself.

- **A page that fails takes only its own tab.** Otherwise all the tabs share one
  page task.
- **Four tabs no longer run a Pi 4 out of addresses.** Dynamic areas are shared by
  every program; each slot is private.
- **Tabs sleep when memory is short:** under 192 MB free, or 64 MB of the graphics
  chip's, the tab looked at longest ago has its task ended, and loads again when
  it's chosen. Never the tab on show, nor one that is playing, loading, or has
  had something typed in it. `Strada$TabSleep` sets the megabytes, or `off`.
- **JavaScript runs on a worker core** (stage 2) in this mode, on the Pi 4 as well
  as the ARMX6. The Wimp maps a task's slot out each time it polls. On core 0
  the script then had to have each page of its memory mapped back in, and lost a
  sixth of its speed; on a worker core, MWC keeps the memory mapped.
- **Octane:** 5,725 on a Pi 4 with 0.0.0.429 (before it, 5,574 in this mode and
  5,409 without), and 1,411 on the ARMX6 without this mode. One run each.
- **It costs** about 30 MB more for each tab. On a Pi 4 with 2 GB free, a YouTube
  page and two others are enough to make one of the tabs sleep.
- **It needs MWC 1.24 or later.** Before that, a wake-up meant for one program
  could reach another whose memory is at the same address.

## What's inside

Everything inside the dashed line is linked into one program. The rest is loaded by RISC OS or shared with other programs.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="diagrams/engine-dark.svg">
  <img alt="Layers of the program from the front end to RISC OS" src="diagrams/engine.svg">
</picture>

## The engines and their JITs

Compiling is done on the thread that runs the script. `*Set Strada$NoJIT 1` turns the JITs off.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="diagrams/jits-dark.svg">
  <img alt="JavaScript tiers LLInt, Baseline and DFG, and the Yarr, CSS selector and WebAssembly compilers" src="diagrams/jits.svg">
</picture>

## Which JITs were brought over

WebKitGTK 2.54 has no JIT on 32-bit ARM: upstream switched the 32-bit JITs off
in 2.54 and has since removed them. Strada's patch does two things: it puts
back the 32-bit JITs that older versions had, and it brings over parts that
upstream has only ever built for 64-bit processors (AArch64 and x86-64). Those had
to be converted to AArch32, 32-bit ARM, as Thumb-2 and NEON code. The hard part
is registers. A JavaScript value is 64 bits on every machine, so it fits in one
register on AArch64 but takes a pair on 32-bit ARM, and there are about half as
many registers to start with.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="diagrams/backports-dark.svg">
  <img alt="JITs brought over from 64-bit WebKit, JITs put back for 32-bit ARM, and those not used" src="diagrams/backports.svg">
</picture>

### Converted from 64-bit WebKit (AArch64 to AArch32)

| Part | What it does | What it took on 32-bit ARM | Where |
|---|---|---|---|
| DOMJIT | DFG code reads the page's objects without a full call | Upstream sets `useDOMJIT` on 64-bit only; checked and turned on | `runtime/Options.cpp` |
| Megamorphic inline caches | One shared cache for places that meet more than 8 shapes of object (get, put and `in` by name; get and `in` by key) | Each 64-bit value takes a register pair, so it works with fewer spare registers; a hash that suits 32-bit addresses. A store by key needs more registers than there are, so it isn't done | `bytecode/InlineCacheCompiler.cpp`, `runtime/MegamorphicCache.h` |
| Unicode regular expressions (`/u`, `/v`) | Compiled, not interpreted, in 16-bit text | Surrogate pairs are read without the registers 64-bit processors keep for them. Duplicate named groups still go to the interpreter | `yarr/YarrJIT.cpp` |
| Nested parentheses and back references | Compiled, not interpreted | r9 holds the matching context, r11 the match limit | `yarr/YarrJIT.cpp`, `yarr/YarrJITRegisters.h` |
| WebAssembly SIMD | 128-bit operations in BBQ | Written for NEON | `wasm/WasmBBQJIT32_64.cpp` |
| WebAssembly tail calls to another module or out to JavaScript | Deep chains of calls don't fill the stack | Upstream's "restore frame", with a 32-byte frame | `wasm/WasmThunks.cpp`, `wasm/WasmBBQJIT32_64.cpp` |

WebKit's NEON routines for searching and comparing text, which upstream builds
for ARM64 only, also run on 32-bit NEON. They aren't JITs, but the scripts use
them all the time.

### Put back for 32-bit ARM, and extended for the new engine

The old code couldn't just be dropped in: 2.54's engine had changed around it, and
some of what it expects had never existed on 32-bit.

| Part | Taken from | Written or extended for 2.54 |
|---|---|---|
| Baseline JIT | 2.52 | 2.54 always uses handler inline caches. 2.52 had them off on 32-bit, and upstream's 32-bit version was an empty stub, so the handlers were written, to fit far fewer registers |
| DFG JIT | 2.52 | The 32-bit inline cache code upstream had taken out was restored. Newer nodes with no 32-bit code were written, or are never made. `for...of` over a Map or Set has its fast path, and whole-number division uses the hardware where there is some |
| Yarr (regular expressions) | 2.52 | Unicode patterns, nested parentheses and back references (above); loads that suit processors which trap unaligned ones (the ARMX6) |
| BBQ (WebAssembly) | 2.52.6 | Moved to 2.54's interfaces, with 32-bit versions of its memory operations, which now take 64-bit addresses; SIMD and tail calls (above) |
| CSS selector JIT | 2.44 | Brought across two major versions; RISC OS's register and stack rules |

### Not used

- **FTL**, the top JavaScript JIT: about 27,500 lines written for 64-bit values.
- **OMG**, the optimising WebAssembly JIT: upstream had it on ARMv7 for a time,
  but the 32-bit code generator has gone.
- **`RegExp.test` inside DFG code**, and **sharing Baseline code between
  pages**: 64-bit only, and not brought over.
- **IPInt**, WebAssembly's interpreter: BBQ compiles every function instead.

### What the last two conversions bought

This isn't the JIT against no JIT. Both builds had all the 32-bit JITs running:
the table is what megamorphic inline caches (the first three rows) and compiled
Unicode regular expressions (the last two) added. Milliseconds on the JIT speed
page (`tests/jitcheck/jitspeed.html`), build 0.0.0.316 against 0.0.0.322:

| | Pi 4 before | Pi 4 after | ARMX6 before | ARMX6 after |
|---|---|---|---|---|
| `o.name`, 64 shapes | 123 | 30 | 264 | 91 |
| `'x' in o` | 117 | 25 | 269 | 89 |
| put `o.val` | 224 | 37 | 493 | 108 |
| `/u` count | 26 | 2 | 121 | 10 |
| `/iu` replace | 32 | 4 | 139 | 14 |

For the JIT against no JIT, see Extra security in the
[User Guide](guide/index.html): scripts run about 25 times slower without it.

### How they're checked

| What | How |
|---|---|
| JavaScript, regular expressions, WebAssembly | `tests/jitcheck/jitcheck5.html`, 3,265 tests, on the page and in three web workers at once. Answers come from V8, the standard and WebKit's own interpreter. None wrong on either machine |
| WebAssembly SIMD and tail calls | In the same page: 350 generated functions that call and tail-call into another module and out to JavaScript, with SIMD arguments, exceptions and chains 200,000 deep, against V8's answers. It found a real fault, SIMD arguments overwritten on the stack, now fixed |
| Regular expressions | `tests/riscos/regexp`: thousands of generated patterns, compiled and interpreted, which must agree |
| CSS selector JIT | **No tests of its own.** It was reviewed by reading, and it runs on every page Strada opens |

### Keeping them

Upstream has deleted this code, so nobody else maintains it, and each new
WebKitGTK series will cost work. That's why Strada stays on 2.54 until there's a
good reason to move; its point releases, which fix security holes, are merged as
they come (2.54.6 took a day). What makes the next move easier:

- The port is one patch, `patches/webkitgtk-2.54.6-riscos.diff`, against the
  untouched 2.54.6 source. Changes to files upstream still has are under
  `OS(RISCOS)`, with the reason and usually the build number beside them.
- The restored 32-bit code is mostly in files of its own (`*32_64*`), which
  upstream's changes can't collide with. What drifts is the interfaces they use.
- The order that worked for 2.54: get `jsc`, the JavaScript shell, running with
  the interpreter alone; then Baseline, the DFG, regular expressions and
  WebAssembly, one at a time; then the browser.
- `tests/jitcheck` says whether it's right, before any web page does.

## From an address to the screen

`*Set Strada$GPU off` puts every page together on the processor.

On RISC OS on Linux, RISC3D's driver is Linux3D. It passes the RISC OS Mesa's commands
to `rol-3d`, a Linux helper that replays them through Linux's own Mesa and driver.
For now the GPU is off there unless `*Set Strada$GPU on`: the processor draws the pages.
Linux3D 0.09 lets worker cores use the GPU, but it needs more testing with Strada.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="diagrams/screen-dark.svg">
  <img alt="Fetch, parse, style, layout, paint, composite and present, and the graphics drivers on each machine" src="diagrams/screen.svg">
</picture>

## Video

Each machine has its own way round the page. On the ARMX6 Strada asks sites for 540 lines at most, so that it keeps up; `Strada$VideoMax` changes that.

On RISC OS on Linux the processor decodes the video, up to 720 lines, as the Pi's decoder
can't be used from there yet. `*Set Strada$VideoDecoder hardware` tries it.

The ARMX6 has two graphics cores, and EtnaRender drives both: the GC2000 draws pages,
and the GC320, for 2D, puts video in the window.

Hidden tabs give back their part of the graphics memory after 5 seconds, or at once if it runs short. If there is no room for a page's next frame, it is asked for again, up to 120 times.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="diagrams/video-dark.svg">
  <img alt="The path of a video picture on the ARMX6, on the Raspberry Pi 4 and on RISC OS on Linux" src="diagrams/video.svg">
</picture>

## Which core does what

`*Set Strada$MWC off` keeps every thread on core 0.

A page's thread on a worker core runs at the same moment as Strada's other
tasks on core 0, so what the tasks share needs a lock that works between
programs. UnixLib web84 (0.0.0.410) gave the shared memory table one: without it
the page and the network task could be given the same memory, and a page could
stay blank.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="diagrams/cores-dark.svg">
  <img alt="Work on core 0 and on the worker cores" src="diagrams/cores.svg">
</picture>

## Without MWC or RISC3D

Many ARMv7 computers have neither worker cores that MWC can use nor a graphics driver
for RISC3D. Strada needs neither: it looks for each as it starts, and does the work
another way if it isn't there.

- **Without MWC** every thread takes turns on core 0, and all the tabs share one page
  task. Pages look and work the same, but a heavy one holds up the desktop more. The
  JITs are as fast as ever; they just don't have a core to themselves.
- **Without RISC3D and a driver** the processor puts pages together and copies them to
  the window. Ordinary pages were painted by the processor anyway, so reading and
  scrolling hardly change on a Pi 4. Moving parts are about half as smooth, and there's
  no WebGL.
- **Video** depends on neither, but on a decoder Strada knows: the Pi's VideoCore or the
  ARMX6's VPU. Elsewhere FFmpeg decodes on the processor. With no worker
  cores either, Strada asks sites for 480 lines at most; `Strada$VideoMax` changes that.

`!MesaLibs` is still needed, as Strada is linked to it.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="diagrams/without-dark.svg">
  <img alt="What changes without MWC and without RISC3D, a page's path with neither, and what it costs" src="diagrams/without.svg">
</picture>

## How it's built and started

### Why Thumb-2, and why it's linked whole

WebKit's JITs for 32-bit ARM make only Thumb-2 code, so all of WebKit is
compiled to Thumb-2 (`-mthumb`) to go with them.

That rules out making it a shared library. RISC OS's shared libraries (GCCSDK's
linker, `ld-riscos` and SOManager) must be ARM code: a library finds its own
data through `ldr rX, [rY, #__GOTT_INDEX__]`, which there is only an ARM form
of. So Strada is linked statically.

A plain static program would put 137 MB of code in the slot of each of the
three tasks. The **split image** avoids that, and gives what a shared library
would have: `build/link-split.sh` links the program at three addresses,
`tools/mksplit.py` compares the three to find every address of code, and the
loader puts one copy of the code in a dynamic area for all the tasks. Only the
data is in each task's slot. The code is ordinary code, not position
independent, so it costs nothing as it runs.

About two thirds of the program's code is Thumb-2: WebKit and Skia. The
libraries linked in with it (GTK, FFmpeg, ICU, UnixLib and the rest) are ARM
code, and the two call each other freely. Those could be shared libraries;
linking them in keeps Strada to one file and lets all the tasks share it. Mesa
is the exception: it's loaded from `!MesaLibs` through SOManager.

The scripts are in [`build/`](../build).

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="diagrams/build-dark.svg">
  <img alt="Build steps on Linux, and what happens when Strada is started on RISC OS" src="diagrams/build.svg">
</picture>

