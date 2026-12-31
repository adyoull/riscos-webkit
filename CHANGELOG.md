# Changelog

Strada's builds, newest first. Not every number was a build that was kept. Those
before 0.0.0.350 were put together afterwards from the commits; where a commit
gives no number, the change is under its date. [docs/HISTORY.md](docs/HISTORY.md)
has the same work by subject, in more detail. UnixLib's own changes ("web85" and
so on) are in riscos-unixlib-web's changelog.

**The numbers:** from build 481 Strada is 1.0.0.481, not 0.0.0.481. The last part is still the
build number and goes on counting; after 1.0.0.999 comes 1.0.1.000. It's a public beta, and
says so in the splash screen, the Info box, about:strada, !Help and the guide.

## 31 December 2026

- **1.0.0.489** The toolbar menu is as wide as its own items need, not as wide as the longest
  page title in its History. Titles in the Bookmarks and History menus are 45 characters at
  most. The user guide: tasks and tabs, autoplay, video without a decoder, RISC OS on Linux,
  extra security, more variables, and new pictures. Video calls are described as experimental,
  as they have hardly been tested.
- **1.0.0.488** The first letter typed no longer overtakes a click that is still waiting.
- **1.0.0.487** Typing in a page while other tabs load, on an ARMX6 above all: each press and
  release of a key was a trip to the page, one at a time, behind whatever the other tabs were
  doing. They're all sent as they come now, and a click no longer overtakes the letters before
  it. The home page can show the weather, once you turn it on in its Settings (Open-Meteo's,
  for a town you choose). Copyright lines on the files changed for RISC OS, and a LICENSE.
- **1.0.0.486** ARMEABISupport 1.08 comes with Strada. It's used if the computer has none, or in
  place of an older one that nothing is using; if an older one is in use, Strada offers to
  update `!System`'s copy (the old one is kept in `<Choices$Write>.MiniBrowser`). With no video
  decoder and no worker cores, sites are offered 480 lines at most, not 1080. The guide: which
  core runs scripts, and copy-protected video.
- **1.0.0.485** RISC OS on Linux on a Pi 4: a video could take half a minute to start, or not
  start at all. The Pi's own video decoder can't be used there yet, and each try cost 3 seconds.
  The processor decodes video there from the start, up to 720p. `Strada$VideoDecoder hardware`
  tries the Pi's decoder again; `Strada$VideoMax` chooses another size.
- **1.0.0.484** Not using the GPU (Choices > Performance, and 483's default on RISC OS on Linux)
  only counted from the second time Strada was started after the computer.
- **1.0.0.483** On RISC OS on Linux the processor draws pages by default, and pages run on a
  worker core: with 482's change everything was on core 0, and the desktop was jerky with four
  tabs open. `Strada$GPU on` still chooses the GPU there.
- **1.0.0.482** RISC OS on Linux with a GPU: every page's task stopped at once, leaving a blank
  tab. The pages' drawing thread was on a worker core, which can't see the 3D driver's memory
  there; it's on core 0 on Linux now. Seen on a Pi 4 with 481.
- **1.0.0.481** With no room for another task, a site's shared worker (or its service worker,
  if they're turned on) was tried again without end. Room is looked for first now, and a worker
  that can't start is left alone for a minute: the page carries on without it. Tested with 485
  on an ARMX6. It may be what brought RISC OS's "Unable to allocate logical address space" box
  straight back in 480; that wasn't proved. "beta" after the version.

## 30 December 2026

- **0.0.0.480** The crash itself: coming back to a hidden tab, after a page with a blurred,
  see-through part (`backdrop-filter`) had been left in it, used a layer already freed. That
  layer's helper is taken away with it now, which also gives back its memory.
- **0.0.0.479** A page whose main thread crashed on a worker core left its tabs stuck, loading
  nothing, with no message. Its task ends now, so the tab says so and offers "Try again", and
  the log has the crash's registers and stack (UnixLib 5.0.3.22-web94). Seen going from one
  busy site to another.
- **0.0.0.478** A link that asks for a new window opens in a new tab, as in other browsers (a
  script's own window is still a window). Folder listings show each file's date, where they
  said "(NULL)". Printing no longer leaves a gap in a table on the screen. UnixLib 5.0.3.22 final (web93), the same code as rc2.
- **0.0.0.477** A download shows only in the window it came from; with two windows open, both
  showed it. A link to a file that asks for a new window no longer leaves an empty one.
- **0.0.0.476** Printing, after the first test to a PDF file: the words just under a picture
  are no longer wiped out (riscos-gtk's fault, `patches/riscos-gtk-print-strips.diff`), and
  text set in columns prints in one column, as WebKit cut its lines in half at a page's end.
  - A PDF link opens in Folio, if the Filer has seen it, rather than in whichever program runs
    PDF files (`Strada$PDF system` or `save` change that).
  - The address field is empty on the home page, ready for typing.
- **0.0.0.475** Printing works: RISC OS's Print box, !Printers and its drivers, as every
  riscos-gtk program prints, with a **Print preview**. Text, lines and solid shapes go to the
  printer as outlines, pictures and see-through parts at up to 300 dots an inch. Before, a
  Unix print dialogue came up with no printers in it. Page backgrounds aren't printed unless
  `Strada$PrintBackgrounds` is on.
  - A link to a PDF file opens it in the computer's PDF program.
  - A new home page, in place of the test page, which searches with the engine set in
    Choices. A home page of your own is kept.
- **0.0.0.474** With a task for each tab (the Pi 4), a tab asks for 32 MB of graphics memory
  as it starts, not 64. On a Pi 4 with four tabs that left about 65 MB more free, and
  opening a tab held the desktop for up to half a second, not 3 to 5. Scrolling is as before.
  The logs and the cache are in `<Wimp$ScrapDir>.Strada` (`Log`, `WebKitWeb<n>`,
  `WebKitNet<n>`), no longer in `MiniBrowser` and loose beside it; !Run moves the cache.

## 29 December 2026

- **0.0.0.473** A page could end by itself ("This page stopped working") when a read of its
  connection gave a wrong error number: seen once, on the i.MX6. Only errors of a connection
  that has gone end it now, and a message that couldn't be sent for such an error is sent
  again. The wrong numbers probably come from MWC (reported).
- **0.0.0.472** WebGL 1 on the i.MX6: instancing (`ANGLE_instanced_arrays`: many copies in
  one call), with riscos-mesa 20.3.5-40 or later, whose driver repeats the draw. ANGLE
  didn't look up the draw calls there, and the page stopped at the first. Also
  `EXT_shader_texture_lod`, from the same Mesa. New test page: `Test.glinst`. The WebGL
  Aquarium has its textures with riscos-mesa 20.3.5-39.
- **0.0.0.471** WebGL 1 on the i.MX6: `WEBGL_draw_buffers` has the GPU's four targets.
  ANGLE took one for granted with OpenGL ES 2, so the extension was offered and useless.
- **0.0.0.470**
  - **WebGL 1:** depth textures (`WEBGL_depth_texture`), which pages use for shadows. ANGLE
    hid them for want of 32-bit depth renderbuffers, which Mesa doesn't have and a depth
    texture doesn't need.
  - New test pages: `Test.gldepth` and `Test.glext` (which extras there are).
- **0.0.0.469**
  - **WebGL 1:** a page that asks for `preserveDrawingBuffer` could keep showing an old
    picture on a GPU without OpenGL ES 3 (the i.MX6): WebKit copied the picture with a
    call the GPU's driver doesn't have. It is copied another way there.
  - A `file:` address given on the command line keeps what follows `#` or `?`.
  - New test pages: `Test.gltex` (textures of every kind, read back), `Test.glmem`
    (`#gen`, `#own`: the memory textures take) and `Test.gltear` (whole frames only). `Test.glkept` (a kept
    picture) is in the package from 0.0.0.470.
- **0.0.0.468** UnixLib 5.0.3.22-rc2-web92: a program can end, or start another in its
  place, while its threads are busy on other cores.
- **0.0.0.467** WebAssembly could divide wrongly: a 64-bit division or remainder with a
  constant gave a wrong answer when the other number's two registers happened to overlap
  the ones it was to be passed in. Found by a page of threejs.org whose 3D model never
  appeared. The new test (`tests/wasm-draco/i64ops.html`, 2,160 functions) had 128 wrong
  before and none now, on the Pi 4 and the i.MX6.
- **0.0.0.466** WebAssembly: 64-bit multiplying, shifting, and AND, OR and XOR with a
  constant are right whatever registers they're given. A precaution: no page was seen to
  go wrong by it. The multiplying is WebKit's own fault on 32-bit ARM.
- **0.0.0.465** A page's task that ends by itself says in its log who asked for it (with
  `WEBKIT_POLL_STATS`).
- **0.0.0.464 WebGL:** 3D in pages, drawn by the GPU. WebKit's ANGLE is built for RISC OS
  and uses riscos-mesa's OpenGL ES. WebGL 1 and 2 on the Pi 4; WebGL 1 on the i.MX6,
  whose GPU has no more. Only with a GPU driver; `*Set Strada$WebGL off` before starting
  turns it off. The code is 4 MB bigger. On the i.MX6 the WebGL
  Aquarium needs riscos-mesa 20.3.5-39 for its textures: before, Mesa's driver stored a
  texture with mipmaps about 3½ times, and they didn't fit in EtnaRender's 256 MB.
- **0.0.0.463** UnixLib 5.0.3.22-rc1-web91: riscos-unixlib's own fix for `select` (0.0.0.462)
  in place of ours, and sockets that were duplicated, or whose copy another program
  started by Strada closed, are waited for properly.
- **0.0.0.462**
  - **Pages stopped part way with HTTP/2:** the cause was UnixLib's `select` (from
    GCCSDK): with a file descriptor of 32 or more, idle connections among the first 32
    were given as having something to read. The network task looked at them without end,
    and a page's own data and new connections, of a lower priority, had no turn. UnixLib
    5.0.3.21-rc1-web90.
  - A WebSocket could take over a connection being made for HTTP/2, and end the network
    task (libsoup). 0.0.0.460 and 0.0.0.461 were test builds.

## 28 December 2026

- **0.0.0.459** Faults found while looking for why pages stopped with HTTP/2 (0.0.0.462
  has the cause).
  - If RISC OS says "not connected" for a connection that was working, that's its end.
    It was taken for "nothing to read yet". Not seen to happen so far.
  - A TLS 1.3 session ticket that arrived while something sent was waiting for room could
    keep the task busy, or send the same bytes twice.
  - A file the server gave up on part way, or whose connection was lost, was waited for
    without end (libsoup): the page is told.
  - `WEBKIT_POLL_STATS`: when the network or page task's main loop never waits, its log
    says which sources and sockets are ready (0.0.0.458, a test build).
- **0.0.0.457** HTTP/2 (0.0.0.456, not given out) could stop a site part way: BBC News
  with no pictures, then nothing more. After a TLS 1.3 session ticket the connection
  always looked as if it had data to read, so work of a lower priority never had a turn.
- **0.0.0.456** HTTP/2: a site's files come over one connection, many at a time, where
  the server takes it. The TLS part never offered it. WebSockets still use HTTP/1.1.
  `*Set Strada$HTTP2 off` before starting: HTTP/1.1 only, as before.
- **0.0.0.455**
  - Brotli: pages and scripts sent with Content-Encoding `br` are taken, over https, as
    other browsers do. They're smaller than with gzip. libsoup was built without it.
  - UnixLib 5.0.3.21-rc1-web89: threads on other cores start much faster.
  - FFmpeg devkit 5.1.11-riscos28-test13 (ReelHWAccel 0.2.62): memory nobody is using is
    looked for before any is claimed; seeking in HLS made of MP4 fragments.
- **0.0.0.454** Sky News stopped the ARMX6's network until it was restarted. Its live
  video (HLS) was opened in all eight qualities at once, and the data waiting in those
  connections used up the network buffers of ROOL's TCP/IP stack (Internet 5.67).
  FFmpeg 5.1.11-riscos28-test11 asks for each in small pieces until one is chosen. Its
  https is Mbed TLS inside Strada (librotls), no longer the AcornSSL module.
- **0.0.0.453** `Strada$LogSafe` ended the page's task as it started.
- **0.0.0.452** For testing: `*Set Strada$LogSafe on` puts each step with the video
  hardware and the GPU on the disc before it's taken, to find what stopped the whole
  ARMX6 on Sky News with 0.0.0.451. Slower; off unless set.
- **0.0.0.451** A video opened by its own address (a link to an .mp4) showed as a tiny
  picture with no controls. `navigator.platform` was empty, which stopped WebKit's page
  for it part way; it now gives the system's name, as the user agent does.
- **0.0.0.450** A script reading a page element's property by a computed name
  (`element[name]`) could end the page: the fast code for it wanted more registers than
  32-bit ARM has left there. Seen once on the Pi during a run of 14 sites.
- **0.0.0.449** A page with several plain videos (Amazon's has three) could leave its tab
  stuck: they never opened, and no other page would load there. Opening them took all of
  the page's time, so what they were waiting for was never handed over.
- **0.0.0.448** The address field: after Return the page has the focus, and a click selects
  the whole address, ready to be typed over. The next address used to be typed into the
  middle of the last.
- **0.0.0.447** A playing video in a hardware overlay (the Pi) came up over the page in
  front as its tab was chosen, before the tabs were seen to change: it waits for its
  page now. 0.0.0.446 was a test build.
- **0.0.0.446** A new tab is white from the start: it was GTK's pale grey for the second
  its task took to start. 0.0.0.445 was a test build.
- **0.0.0.445** What was printed as a page's task started (a small text window came up
  with each new tab): its log is opened first now. From a peer review of 0.0.0.443 and
  444: coming back to a tab could show the other tab's page until something changed; a
  paused video wasn't put back when its tab returned; the processor's other cores could
  stay unused after stopping twice; quitting with a full disc could start Strada again;
  the loading programs of two Stradas could wait for each other for 10 minutes. 0.0.0.444
  was a test build.
- **0.0.0.444** Videos and sound no longer start by themselves: press play. Choices,
  "Autoplay video and sound", has Allow for the old way (a saved Allow is asked for
  again: it was written whether chosen or not).
  Changing tabs: the page's last picture shows at once, after the tabs themselves have
  changed; a playing video stops showing as soon as its tab goes behind, and a tab that
  is behind can't put its picture over the one in front; a page with no picture yet is
  white, or its own colour, not grey.
  The whole desktop could go grey and be drawn again as a page's task started (a new
  tab, or one loaded again after its memory was given back): the Wimp clears the screen
  if anything was printed as a task starts. Looked for, put right, and noted in the
  page's log ("Screen:").
- **0.0.0.443** The memory Strada's tasks share (its code, 125 MB) is given back by the
  loading program once the last task has gone, never by a task that is ending. One that
  crashed on its way out (0.0.0.438, once) seems to have been stopped in the middle of
  it: 125 MB were lost until a restart, and the next program to need that memory stopped
  RISC OS part way through a page move. `<Wimp$ScrapDir>.StradaAreas` says what was
  given back.
  If the processor's other cores stop taking work (MWC 1.24 and earlier hold them for
  good after such a page move), pages stayed blank for ever and their tasks were left
  behind after quitting. The page is now loaded again on core 0 after 6 seconds, and
  secure connections are worked out there too. Once MWC lets the cores go, new pages and
  connections use them again. 0.0.0.441 and 0.0.0.442 were test builds.
- **0.0.0.440** UnixLib 5.0.3.20-rc1-web88: on RISC OS on Linux, core 0 could miss the
  lock that keeps threads on other cores apart, on processors newer than the Pi 4's.
  A page with more than 256 layers (YouTube's comments had 3,600 after eight minutes of
  scrolling) gives one only to what needs it: less memory, and frames take less time
  (`Strada$LayerLimit`, 0: no limit). Quitting while a page was busy could crash its
  task, its error box stopping the desktop: a page task always ends from core 0 now.
  `Strada$MemoryLog` says what JavaScript had after its last collections. 0.0.0.436 to
  0.0.0.439 were test builds.

## 27 December 2026

- **0.0.0.435** Less memory for each tab again. Threads on the worker cores had 1 MB of
  stack each, all of it real memory, and a page's main thread 8 MB; YouTube used 126 KB
  of that and no more than 42 KB of any other. Skia's painting threads and the
  collector's helpers have 256 KB now, the compositor, picture decoders and filters
  512 KB, the main thread 2 MB. With a task for each tab, JavaScript fills 64 MB before
  its first collection, not 128. 0.0.0.433 and 0.0.0.434 were test builds.
- **0.0.0.432** About 17 MB less for each tab: a thread's store of freed blocks
  fills slowly, not half of it at once (UnixLib 5.0.3.19-web87). 0.0.0.431 was a
  test build.
- **0.0.0.430** Less memory for each tab: the JavaScript compiler's code pool gets
  memory as code is compiled, 256 KB at a time. Every page task had all 32 MB of it
  from the start, used or not. The browser and network tasks keep at most 8 MB of
  freed blocks for reuse (it was 128, which is meant for a page's JavaScript).
- **0.0.0.429** On a Pi 4 with MWC 1.24 or later each tab now has a page task of its
  own (`Strada$TabTasks off`: one for them all, as before). Four tabs lasted 16
  minutes that way; with one task they ran out of addresses in the third round.
  Short copies, text hashing and the JavaScript compiler's code writing no
  longer call memcpy for every 2 to 16 bytes: 5 to 10 times faster each on both a Pi 4
  and an ARMX6 (hashing: by about a third). Names of 8 to 15 letters are compared
  without a call. The watch on a tab's memory (0.0.0.425) is off unless
  `Strada$SlotWatch` is `on`: a Pi 4 locked up twice with it on.
- **0.0.0.428** Faults found by outside reviews of the patch and checked against the
  code. WebAssembly: `ref.i31` gave a wrong value, `throw_ref` of null could go
  unnoticed. A saved password with accents was filled in wrongly. The video overlay's
  link to the browser task could be freed while the decoder used it, and the decoder
  and the page could stop it at once. The limit of 8 MB of sound ready (0.0.0.425)
  didn't apply; the watch on a tab's memory (0.0.0.425) could wait minutes when it was
  nearly full. WebAssembly's floor, ceil, trunc and nearest are single instructions on
  a Pi 4. Captions are blended into the video 8 pixels at a time (ARMX6).
- **0.0.0.427** A YouTube tab uses about 45 MB less: work buffers of the JavaScript
  compiler that one very large function had made big were kept while the tab was
  open. A site may hold 32 MB of video ready (64 in 0.0.0.425).
- **0.0.0.425** A site may hold at most 64 MB of video (and 8 MB of sound) ready;
  it was 304 MB, more than half of what a tab can have. `Strada$VideoBuffer <MB>`
  changes it. With a task for each tab, caches are freed before the tab's memory is
  full. `Strada$MemoryLog on` writes what a page's memory is used for to its log.
  UnixLib 5.0.3.19-web86.
- **0.0.0.424** When the GPU can't be given a page's buffer (no addresses or graphics
  memory left), the last good picture stays and it's tried again. It read the page
  back instead, which could show black.
- **0.0.0.423** The toolbar menu has Zoom - 100% + along its top, as other browsers
  do; it stays open while they're used, and the percentage resets the view.
- **0.0.0.422** Fixed: the Zoom sizes did nothing in the page's own menu, nor in the
  toolbar menu once a page's menu had been open.
- **0.0.0.421** The five sizes in the page's own menu's Zoom (0.0.0.420 showed only
  Reset view there: WebKit refused items that are one of several).
- **0.0.0.420** Pages are their true size: a CSS pixel is a screen pixel, and
  `devicePixelRatio` is 1. They were 90/96 of it, after the desktop's 90 dpi, which
  also resampled every picture. New **Zoom** in the toolbar menu and the page's own
  menu: 50, 75, 100, 125 and 150%, and Reset view (100%). The zoom is remembered for
  each site; in a private window only until Strada quits.
- **0.0.0.419** Fixed: WebAssembly's atomics had no memory barriers on 32-bit, so
  with threads on more than one core a lock could be seen as free before the data it
  guards (28 updates lost in two million on a Pi 4). Atomic loads and stores of up to
  32 bits are now single instructions.
- **0.0.0.418** https://rpcemu.m-h.org.uk/ draws its whole window: Qt drew only part
  of it because Strada's page scale is 90/96, so on that site a scale below 1 is
  given as 1.
  Fixed: a WebAssembly atomic access whose address and offset together went past
  4 GB could wrap round and be allowed; it's now an out of bounds error.
- **0.0.0.417** Fixed: 64-bit shifts and rotates in WebAssembly could give a wrong
  answer on 32-bit, when the result was given its operand's registers the other way
  round.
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
- **0.0.0.346** Times for secure connections in the log (`WEBKIT_TLS_TIMES`).
- **0.0.0.345** RISC OS 5's 128 MB limit on a dynamic area is lifted while Strada's
  is made, and put back.

## 23 December 2026

- **0.0.0.344** Decoding video on the ARM comes after the page's own work on the
  worker cores.
- **0.0.0.343** Fixed: a video could be told it had pictures ready that it hadn't.
- **0.0.0.342** UnixLib 5.0.3.17 (web74).
- **0.0.0.341** A page is told of every dropped picture, so it can lower the quality.
- **0.0.0.340** Fixed: the hardware decoder is closed before the page task ends when
  page scripts run on a worker core.
- **0.0.0.339** Fixed: iPlayer stopped at some changes of quality.
- **0.0.0.338** Page scripts run on a worker core by default on the ARMX6 ("stage
  2"). A playing video no longer slows the timers YouTube checks.
- **0.0.0.337** The video decoder leaves core 0 more time for the page.
- **0.0.0.336** The Choices' setting for videos that start by themselves works from
  the next page or tab.
- **0.0.0.335** Timers get a turn after a long redraw. Pages are put together on a
  worker core by default.
- **0.0.0.333** ARMX6: video by the GC320 by default (`Strada$Video2D off`: not). The
  advert blocker can be turned off at once in the Choices, or by `--no-blocker`.
- **0.0.0.331, 332** UnixLib web73: waits on worker cores keep time.
- **0.0.0.330** A `file:` address given to a Strada already running opens. A box says
  so when !MesaLibs can't be loaded.
- **0.0.0.328** UnixLib 5.0.3.17-rc2 (web71).

## 22 December 2026

- **0.0.0.326, 327** UnixLib 5.0.3.16 (web69, web70): carrying on after a fault, with
  each program's own registers.
- **0.0.0.323 to 325** Strada's dynamic areas and threads have their own names in the
  Task Manager and !Cores.
- **0.0.0.317 to 322** JavaScript on 32-bit: megamorphic caches, compiled `/u` and `/v`
  regular expressions, and the fast `for...of` over Map and Set.
- **0.0.0.316** UnixLib 5.0.3.15-rc10 (web67).
- **0.0.0.314, 315** Fixed: WebAssembly tail calls into another module or out to
  JavaScript stopped the page task; some calls with SIMD arguments lost a value.
- **0.0.0.312, 313** Review of the JITs. Fixed: a crash when Web Workers compiled at
  the same time as the page; `String.prototype.at`; WebAssembly `select` of 64-bit
  values and `nearest(-0.5)`.
- **0.0.0.310, 311** Fixed: the picture stopped at a change of quality.
  `Strada$VideoDecoder arm`: H.264 decoded on the ARM.
- **0.0.0.309** Fixes from a code review: an unaligned load at every call with
  variable arguments on the ARMX6, video drawn past the window's edge, and sites
  opening Strada's `about:` pages.

## 21 December 2026

- **0.0.0.306, 307** Threads have priorities under MWC (`Strada$ThreadPriorities off`:
  not).
- **0.0.0.304** The JavaScript heap takes memory in bigger pieces.
- **0.0.0.303** ARMX6: `Strada$Video2D on`, video scaled into the window by the GC320.
- **0.0.0.302** `Strada$VideoMax`: the biggest picture asked for from video sites.
- **0.0.0.300, 301** What's drawn over a video through a transparent group counts as
  over it. FFmpeg devkit riscos26.
- Numbers not recorded (up to 0.0.0.299): `Strada$` system variables in place of
  `MiniBrowser$`, which are still read. Choices in sections; `about:about` and
  `about:strada`. Closing the last window leaves Strada on the icon bar. The next
  frame starts as soon as one is sent (`Strada$FrameAhead`).

## 20 December 2026

- **0.0.0.278** UnixLib 5.0.3.15-rc1 (web59).
- **0.0.0.276** The GPU copies pages into the window through RISC3D 0.17's calls.
- **0.0.0.271** WebAssembly atomics and shared memory work on 32-bit.
- **0.0.0.269, 270** Fixed: a 64-bit WebAssembly load at an address that wasn't a whole
  word ended the page task.
- Numbers not recorded: ARMX6: libpng's and woff2's fast paths made safe for its CPU.
  Only what a frame changes is given to the GPU to finish.

## 18 and 19 December 2026

- Numbers not recorded (0.0.0.249 to 268): ARMX6: pages drawn by the GPU without
  being read back, and copied into the window by EtnaRender. DOMJIT on. Animations
  that draw nothing no longer keep the page redrawing. The compositor can run on a
  worker core.
- **0.0.0.248** malloc keeps some memory at the top of its heap, so it asks RISC OS
  less often.
- **0.0.0.247** Fixed: the gap under BBC News's headlines; red and blue swapped with
  the GPU off.
- **0.0.0.245, 246** Fixed: BBC's "Your account" with the optimising JIT on.
- **0.0.0.239** The Web Inspector (Ctrl-Shift-I).
- **0.0.0.236** Web Workers and the garbage collector's thread run on MWC's worker
  cores. Fixed: several WebAssembly memory operations on 32-bit.
- **0.0.0.233** Painting threads, one for each worker core.

## 12 to 17 December 2026

- **0.0.0.231** Runs on the ARMX6: unaligned loads and stores are put right (UnixLib
  web58).
- **0.0.0.230** StradaIPC 0.02, on the SWI chunk, message and errors ROOL allocated.
- Numbers not recorded (0.0.0.211 to 229): **WebKitGTK 2.54.3**, from 2.52.6, with the
  32-bit JITs upstream had turned off or deleted put back. Pages put together by
  Skia. YouTube plays on it. Service workers off unless asked for. FFmpeg with the
  i.MX6's hardware decoder.
- **0.0.0.210** Going back reloads a page unless `Strada$PageCache on`: kept pages used
  up RISC OS's addresses.
- **0.0.0.209** Fixed: a video's picture stayed over the next page. AV1 video with MWC,
  if asked for.
- Number not recorded: the page has Wimp scroll bars (`Strada$WimpScroll off`: not).
- **0.0.0.207** Colour emoji.
- **0.0.0.204, 205** WebAssembly SIMD, and WebKit's NEON string code, on 32-bit.

## 4 to 11 December 2026: several cores

- **0.0.0.203** The browser's output goes to a file.
- **0.0.0.189** The desktop keeps running while Strada starts.
- **0.0.0.188** The program is read while the loading window shows.
- **0.0.0.187, 190 to 202** UnixLib web42 to web55: shorter waits for its locks, and a
  bigger JavaScript heap when page scripts are on a worker core.
- **0.0.0.186** Mbed TLS 3.6.8.
- **0.0.0.158 to 184** "Stage 2" made quicker: frames, waits and wake-ups between the
  worker core and core 0.
- **0.0.0.152 to 157** "Stage 2" works: WebKit's main thread, with page scripts, on a
  worker core.
- **0.0.0.151** Shared areas left by the three tasks closing together are removed.
- **0.0.0.148, 149** Pictures are decoded on the worker cores.
- **0.0.0.145, 146** Fixed: the machine could lock up as Strada closed.

## 28 to 30 November 2026

- **0.0.0.108** YouTube's desktop site by default; video up to 30 frames a second.
- **0.0.0.107** GPU memory claimed ahead for the page.
- **0.0.0.103** GPU textures are kept for 30 s before they're given back.
- **0.0.0.102** Mesa comes from !MesaLibs, and isn't built in.
- **0.0.0.99** Speed-ups to parsing, style, layout and strings brought back from newer
  WebKits.
- **0.0.0.94** Built with a profile of real use.

## 24 to 26 November 2026

- **0.0.0.92, 93** Quicker unaligned loads, matrices and blurs (NEON).
- **0.0.0.88 to 91** Zoom is told this is Chrome on Linux. The video overlay comes back
  after a change of tab.
- **0.0.0.87** The CSS selector JIT on 32-bit ARM.
- **0.0.0.86** Fonts are matched once for each family and style.
- **0.0.0.84, 85** The StradaIPC module: video frames go straight from the page task to
  the screen.
- **0.0.0.81 to 83** The GPU by default for pages with layers. Only what changed is
  drawn. 32 MB for compiled code.
- **0.0.0.75 to 78** Video decoded on a thread of its own.
- **0.0.0.71 to 74** Fixed: seeking went back to the key frame. Videos may start with
  sound.
- **0.0.0.68 to 70, 79, 80** The page, and then video, shown by the GPU. The hardware
  overlay stays the default for video.

## 19 to 23 November 2026: WebKitGTK 2.52.6

- **0.0.0.63 to 67** Video through a hardware overlay. A home page at the start.
- **0.0.0.61, 62** Fixed: a page task that hung on closing.
- **0.0.0.56 to 60** Pages copied into the window rather than blended, from shared
  memory, in the screen's own colour order.
- **0.0.0.51 to 53** A page's repeating timers are slowed while its video plays.
- Numbers not recorded (0.0.0.35 to 50): **WebKitGTK 2.52.6**, from 2.44.0, built with
  GCC 16 and drawn by Skia. The regular expression JIT on 32-bit. An advert and
  tracker blocker.
- **0.0.0.34** Hardware divide in compiled JavaScript, where the CPU has it.
- **0.0.0.33** Memory is given back when Strada quits (UnixLib web16).

## 17 and 18 November 2026

- **0.0.0.32** YouTube's player (Media Source Extensions), with the Pi's hardware
  decoder.
- **0.0.0.31** Built for NEON. Fixed: two tabs loading one site ended the page task.
- **0.0.0.30** Quicker pictures; secure connections resumed.
- **0.0.0.29** Tabs on top and a toolbar under them. The padlock works.
- **0.0.0.24 to 28** A front end to the RISC OS Style Guide: Save boxes, function keys,
  Hotlist and History, files dropped on the window or icon.
- **0.0.0.23** Memory and stacks in each task's own areas.
- **0.0.0.21, 22** The GPU, through RISC3D. Off by default then.
- **0.0.0.20** Downloads ask where to save with a Save box.

## 9 to 12 November 2026: the first builds

- **0.0.0.19** The disc cache stores files.
- **0.0.0.18** Secure connections by Mbed TLS, in the network task.
- **0.0.0.17** The desktop keeps running while a page works. The JIT on under RISC
  OS 5.
- **0.0.0.16** A loading window and icon at once. Links from other programs open.
- **0.0.0.11 to 15** Fixed: aborts and guard pages on RISC OS 5 that RISC OS on Linux
  let through.
- **0.0.0.9, 10** Quicker screen updates and messages between the tasks.
- **0.0.0.8** One copy of the program in memory for all three tasks.
- **0.0.0.6, 7** NEON libraries. A busy task polls the Wimp far less.
- **0.0.0.2 to 5** Fixed: memory shared between the tasks could go before it was
  opened.
- **0.0.0.1** The first numbered build, 9 November.

## Before build numbers: 21 October to 9 November 2026

- **9 Nov** Choices, saved passwords and a primary password.
- **8 Nov** The name Strada; it was MiniBrowser. Web Audio; WebRTC calls, cameras and
  screen sharing.
- **1 Nov** JavaScript compiled by JavaScriptCore's JITs (Baseline and DFG).
- **22 Oct** WebKitGTK 2.44.0: the first browser, with its tasks as Wimp tasks.
- **21 Oct** JavaScriptCore alone: the `jsc` shell.
