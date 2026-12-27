# Changelog

Strada's builds, newest first. Not every number was a build that was kept.
Builds before 0.0.0.350 are described by subject in
[docs/HISTORY.md](docs/HISTORY.md). UnixLib's own changes ("web85" and so on)
are in riscos-unixlib-web's changelog.

## 27 December 2026

- **0.0.0.416** https://rpcemu.m-h.org.uk/ gets past Qt's check for WebGL, which it
  doesn't use.

## 26 December 2026

- **0.0.0.415** Fixed: a page, and every tab sharing its task, stopped when there was
  no room left to compile a WebAssembly function, or when two threads started the
  same function at once. Dead code is freed first; if there's still no room the page
  gets an "Out of memory" error.
- **0.0.0.414** Threads in WebAssembly, for pages that ask to be isolated
  (`SharedArrayBuffer`). Shared memory is claimed as it grows, up to 512 MB.
- **0.0.0.413** WebKitGTK 2.54.6, from 2.54.3. It brings upstream's security fixes
  since 2.54.3 (WSA-2026-0008) and their other corrections.
- **0.0.0.412** UnixLib web85: 128 MB of addresses for shared memory, not 64, and
  the last 8 MB kept for small things, so that messages always have room.
- **0.0.0.411** With `Strada$TabTasks on`, page scripts run on a worker core on the
  Pi 4 too. Octane there: 5,574, from 4,563.
- **0.0.0.410** Fixed: a page could stay blank when its scripts ran on a worker
  core. The page and the network task could be given the same shared memory
  (UnixLib web84). A message lost for want of memory is now logged.
- **0.0.0.409** `WEBKIT_LOG_LOADS` also follows a page's own data to the parser.
- **0.0.0.408** Fixed: a video went black once a newer tab was opened.
- **0.0.0.407** ARMX6: page pictures used longest ago make room for the one on show
  when the GPU's addresses run out.
- **0.0.0.406** UnixLib 5.0.3.19 (web83).
- **0.0.0.404, 405** A hidden tab's video isn't drawn over the tab in front.
- **0.0.0.403** A hidden page gives back all its graphics memory. The tab manager
  watches the graphics chip's memory as well. A socket read that says "Device
  busy" no longer ends the page task.
- **0.0.0.402** Tab manager, with `Strada$TabTasks on`: the tab looked at longest ago
  sleeps when memory is short (`Strada$TabSleep`).
- **0.0.0.400, 401** `Strada$TabTasks on`: a page task for each tab, with its memory
  in its own slot. Off by default.
- **0.0.0.397, 399** UnixLib 5.0.3.19-rc2 (web80, web81). Fixed: the page task
  stopped as the ARMX6's video hardware started.

## 25 December 2026

- **0.0.0.396** A box says so when the network task can't be kept running.
- **0.0.0.394** `Strada$TestTaskEnd`, for testing what happens when a task ends.
- **0.0.0.392** Fixed: a page refused memory for a frame once was never drawn again.
- **0.0.0.390, 391** A tab hidden before it was painted is painted when next shown.
  Unused B3 compiler code taken out.
- **0.0.0.388, 389** StradaIPC 0.03; libjuice and libepoxy tidied.
- **0.0.0.387** Parts of a page the GPU had no memory for are sent again. Sound is
  closed however a page task ends (UnixLib web78).
- **0.0.0.385, 386** What the GPU had no memory for is drawn again, not left black.
  YouTube shares the other pages' task (`Strada$OwnTask on`: its own).
- **0.0.0.383, 384** UnixLib web75: the heap takes addresses 32 MB at a time, so four
  tabs with YouTube fit.
- **0.0.0.380 to 382** A tile or picture there's no room for no longer ends the page
  task.
- **0.0.0.378, 379** The padlock's panel: certificate, cookies and this site's
  settings. Ctrl-T puts the caret in the address. Bad certificates are explained.
- **0.0.0.377** A tab hidden for 5 s gives its painted tiles back
  (`Strada$HiddenTiles keep`: not).
- **0.0.0.372 to 376** Plain `<video>`: starts without waiting for its own bytes, uses
  the hardware decoder in stage 2, keeps its sound when unmuted, and has its
  control icons.
- **0.0.0.370, 371** Extra security for a site (no JIT or WebAssembly, a task of its
  own). The page task is refused files, network and programs of its own
  (StradaGuard). The user guide is in the menu.

## 24 December 2026

- **0.0.0.361 to 365** Captions blended into the video's pictures; two GC320 copies
  under way at once.
- **0.0.0.360** iPlayer no longer freezes at a change of quality.
- **0.0.0.355 to 357, 360** ARMX6: the biggest video offered by default was set to 480
  lines, and to 540 from 0.0.0.360. `Strada$VideoMax` changes it.
- **0.0.0.352 to 354** Video copied by the GC320 without core 0 waiting. The hardware
  decoder is given back when no video is open.
- **0.0.0.350** TLS handshakes finish before the Wimp's turn; Strada's logo on its
  `about:` pages.
