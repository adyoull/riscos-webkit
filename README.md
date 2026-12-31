# riscos-webkit

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="package/minibrowser/branding/strada-logo-dark.jpg">
  <img alt="Strada, web browser for RISC OS" src="package/minibrowser/branding/strada-logo-light.png" width="600">
</picture>

Strada is a web browser for RISC OS: WebKit, the engine Safari uses, ported to
32-bit ARM RISC OS 5 with its JavaScript compilers.

**Strada is built from WebKitGTK 2.54.6** (1.0.0.489, 31 Dec 2026), the newest stable
version at that date. The port began on 2.44, moved to 2.52.6 and then to 2.54.

It uses the graphics chip and video decoder where Strada supports them, and the other
cores with Multicore's MWC. Without them it does the same work on the processor, more slowly.

**Public beta.** Downloads are on the [releases page](https://github.com/adyoull/riscos-webkit/releases).
Please report problems as [issues](https://github.com/adyoull/riscos-webkit/issues). AI (Anthropic's Claude) has been used as a coding assistant on this
port.

| Read | For |
|---|---|
| [How Strada works](docs/HOW-STRADA-WORKS.md) | Diagrams: the three tasks, the engines and their JITs, pages and video to the screen, the cores, how it's built |
| [User Guide](docs/guide/index.html) | Using it, with every key and system variable. Also in `!Strada.Guide`, and on the toolbar menu |
| [History](docs/HISTORY.md) | Why things were done, and what was measured, build by build to December 2026 |

## Screenshots

| | |
|---|---|
| ![Strada's home page](docs/screenshots/home.png) | ![Wikipedia's page about RISC OS, with the toolbar menu open](docs/screenshots/page-and-menu.png) |
| The home page | A page, and the toolbar menu |
| ![Big Buck Bunny playing on YouTube](docs/screenshots/video.png) | ![The home page at dusk, showing the weather in Reykjavik](docs/screenshots/home-weather.png) |
| YouTube on an ARMX6 | The home page with the weather on |

*Big Buck Bunny* is © Blender Foundation, www.bigbuckbunny.org (Creative Commons Attribution). Wikipedia's text is under Creative Commons Attribution-ShareAlike. Other material in the pictures belongs to its owners.

## What works

- **Pages:** HTML, CSS, SVG, canvas, web fonts, JPEG, PNG, GIF and WebP, forms.
  Skia paints them, on several cores if there's MWC, and puts them together on
  the GPU if there's a driver.
- **Scripts:** JavaScript with the Baseline and DFG JITs; WebAssembly with SIMD;
  web workers. Regular expressions and CSS selectors are compiled too.
- **Video and sound:** MP4 with H.264 and AAC, both as files and as sites such as
  YouTube and iPlayer send it (Media Source Extensions). The Pi's VideoCore and
  the ARMX6's VPU decode it. Other formats are decoded by the processor, and
  H.265 by the Pi 4's own decoder. Web Audio.
- **Calls (experimental):** WebRTC data channels, video calls, screen sharing, and a phone on
  the network as the camera. They're in place but have hardly been tested.
- **The browser:** tabs, bookmarks, history, downloads through a Save box,
  Choices, saved passwords (encrypted), private windows, find, print, the web
  inspector, and an advert and tracker blocker.
- **WebGL (0.0.0.464):** 3D in pages, drawn by the GPU: WebGL 1 and 2 on a Pi 4,
  WebGL 1 on an i.MX6. It needs a GPU driver. `*Set Strada$WebGL off` turns it off.
- **Printing:** through !Printers, with a print preview.
- **Safety:** certificates are checked (TLS 1.2 and 1.3, Mbed TLS), with HTTP/2 and Brotli. The padlock
  shows a site's certificate, cookies and permissions. Extra security turns the
  compilers off for a site. A guard keeps the page's task from your files,
  the network and starting programs. It's a help, not a sandbox: RISC OS has no
  walls between programs.

**Not possible:** copy-protected (DRM) video, such as Netflix, because of the licensing
costs.

**Not yet:** VP9, AV1 and WebM from streaming
sites, HTTP/3, service workers (sites used offline, and their notifications; off unless
`*Set Strada$ServiceWorkers on`), PDF files inside a page (a link to one opens it in Folio, or your PDF
program), a microphone, location, spell checking, extensions, and a front end that
isn't GTK.

## The JITs: 64-bit code converted to 32-bit ARM

WebKitGTK 2.54 has no JIT at all on 32-bit ARM (AArch32): upstream switched them
off in 2.54 and has since removed them. Without one, scripts run about 25 times
slower. So this port has its own, made in two ways:

- **Converted from 64-bit.** Parts that upstream builds only for AArch64 and
  x86-64 were backported to AArch32 as Thumb-2 and NEON code: DOMJIT, megamorphic
  inline caches, Unicode regular expressions, nested brackets and back references
  in regular expressions, WebAssembly SIMD, and WebAssembly tail calls to other
  modules. It isn't a recompile. A JavaScript value takes two registers here, not
  one, and there are about half as many registers to work with.
- **Put back, then extended for the new engine.** The 32-bit Baseline, DFG, regular
  expression and WebAssembly (BBQ) JITs came from WebKit 2.52, and the CSS selector
  JIT from 2.44. 2.54's engine had moved on without them, so the old code alone
  wouldn't run. Baseline needed 32-bit code for 2.54's new inline caches, which had
  never run on 32-bit. The DFG needed code for operations added since, and got the
  fast loops over Maps and Sets. BBQ needed 32-bit versions of 2.54's memory
  operations.

On a Pi 4, reading a property from 64 shapes of object went from 123 ms to 30, and
a Unicode pattern from 26 ms to 2. [How Strada works](docs/HOW-STRADA-WORKS.md#which-jits-were-brought-over)
lists each part, what it took and where it is. FTL and OMG, WebKit's top two JITs,
are still 64-bit only.

## What it needs

RISC OS 5 on an ARMv7 computer with NEON. It's tested on a Raspberry Pi 4 and an
ARMX6 (i.MX6). It also runs on RISC OS on Linux, with less testing so far. MWC and the GPU
are optional: [what changes without them](docs/HOW-STRADA-WORKS.md#without-mwc-or-risc3d).

| | |
|---|---|
| **Needed** | SharedUnixLibrary 1.16, CryptRandom, and [riscos-mesa](https://github.com/adyoull/riscos-mesa)'s `!MesaLibs` 20.3.5-39, or later |
| **Memory and disc** | About 500 MB of memory free for a page or two, 1 GB or more for several busy ones. About 180 MB of disc space, and more for the cache |
| **Screen** | 32 thousand or 16 million colours |
| **Comes with Strada** | ARMEABISupport 1.08 (GCCSDK's, MIT), used if yours is older or missing |
| **For the GPU** | [RISC3D](https://github.com/adyoull/riscos-risc3d) with [V3DRender](https://github.com/adyoull/riscos-v3drender) (Pi 4) or [EtnaRender](https://github.com/adyoull/riscos-etnarender) (ARMX6). On RISC OS on Linux, RISC3D's own Linux3D |
| **For the other cores** | [MWC](https://github.com/adyoull/riscos-mwc) |
| **For sound** | SharedSound, StreamManager and SharedSoundBuffer |
| **For hardware video** | VideoOverlay on a Pi; `!VPUFirmware`, from the Reel package, on an ARMX6 |

### Known limit: several busy tabs

Every program shares the machine's 4 GB of addresses, and pages such as YouTube
use a good deal of memory.

- **Raspberry Pi 4, with MWC:** each tab has a task and memory of its own. Four
  busy tabs (the Guardian, the BBC, Wikipedia and YouTube) worked in December's
  tests. When memory runs low, the tab looked at longest ago is put to sleep, and
  loads again when it's looked at.
- **ARMX6, RISC OS on Linux, or without MWC:** the tabs share one page task, so if it fails they all
  stop. The browser itself carries on, and **Try again** on each tab loads its
  page again. Two or three busy tabs at a time is best.

See [how Strada works](docs/HOW-STRADA-WORKS.md).

## How fast it is

Octane 2.0, higher is better. One run each, so allow about 5% either way.

| Machine | Build | Octane |
|---|---|---|
| Raspberry Pi 4 | 1.0.0.489 | 5,806 |
| Raspberry Pi 4, RISC OS on Linux | 1.0.0.485 | 4,790 |
| ARMX6 (852 MHz) | 1.0.0.489 | 1,283 |

These are with MWC, which runs the page's scripts on a worker core by default.
`*Set Strada$MainCore worker` or `core0`, before starting, chooses.

## Names to know

The program is still called MiniBrowser in places, after WebKit's small GTK
browser that its front end grew from:

- `<Choices$Write>.MiniBrowser`: choices, bookmarks, history, cookies and saved
  passwords;
- `<Wimp$ScrapDir>.Strada`: every task's log (`Log`, `WebKitWeb<n>`,
  `WebKitNet<n>`) and the cache.

Its system variables begin `Strada$`.

## What's in this repository

| Folder | |
|---|---|
| `patches/` | `webkitgtk-2.54.6-riscos.diff` is Strada's WebKit: it goes on the stock 2.54.6 source. The 2.44.0 and 2.52.6 patches are the earlier ports. The rest are for the libraries |
| `build/` | The build scripts, and `sources.conf`, which pins every source |
| `tools/` | Compiler wrappers, `mksplit.py` (one copy of the code for all the tasks), `gen-somlink.py` (Mesa's libraries), `prof.py` |
| `package/minibrowser/` | `!Strada` itself: `!Run`, the loader, icons, `!Help`, test pages |
| `gio-acornssl/` | https: TLS by Mbed TLS (`tls-mbed.c`), or by RISC OS's AcornSSL |
| `module/` | StradaIPC, and the HWVideoIPU module from [riscos-reelhwaccel](https://github.com/adyoull/riscos-reelhwaccel) |
| `docs/` | The documents above |
| `tests/` | JIT checks (`jitcheck`), WebRTC, UI, speed and RISC OS tests |
| `unixlib-web/` | A copy of the UnixLib Strada is linked with ([its README](unixlib-web/README.md)) |

## Building it

On Linux (Ubuntu 24.04), with:

- [riscos-crossdev](https://github.com/adyoull/riscos-crossdev)'s GCC 16.2 toolchain (`TC16`) and its ordinary GCC 10 one (`RCD_DIR`);
- riscos-unixlib-web, built with `make lib` using GCC 10 (`UNIXLIB_WEB`);
- riscos-gtk's static devkit (`GTK_SDK`), riscos-mesa's devkit (`MESA_DEVKIT`) and riscos-ffmpeg's devkit (`REEL_DEVKIT`).

`build/env.sh` says what each setting is. Then:

```sh
export GCC16=1 WEBKIT=2.54 MEDIA=1 WEBRTC=1 NEON=1
build/fetch-sources.sh           # WebKitGTK, ICU and the libraries (checked)
build/build-icu.sh
build/build-deps.sh              # libxml2, SQLite, libsoup, HarfBuzz...
build/build-webrtc-deps.sh       # Mbed TLS, libdatachannel...
build/build-gio-acornssl.sh      # https
build/build-webkit.sh            # hours; some files need 2-3 GB each
build/link-split.sh              # one copy of the code for all three tasks
SPLIT=1 build/package-minibrowser.sh 1.0.0.N    # build/out/!Strada and its zip
```

To work on WebKit itself, put the patch on a clean 2.54.6 (`git apply`), build
in that folder, and make the patch again with `git diff`.

## Licence

WebKit's parts are under the GNU LGPL and BSD licences. Two of riscos-ffmpeg's
libraries are under the GPL (ReelHWAccel, for hardware video, and x264, for calls), so the
program as built is under the GPL version 2. The
`Licences` folder in `!Strada` has the licence of everything in it.
The RISC OS port is copyright © 2026 Andrew Youll. The port's own files here are
under the BSD 2-Clause licence: see [LICENSE](LICENSE), which also says what isn't.
