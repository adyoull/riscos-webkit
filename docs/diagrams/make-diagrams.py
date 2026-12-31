#!/usr/bin/env python3
# Copyright (C) 2026 Andrew Youll. BSD-2-Clause: see LICENSE.
"""Strada's diagrams (docs/HOW-STRADA-WORKS.md): writes NAME.svg and
NAME-dark.svg beside this file. Change the text here, run it, commit both."""
import os
from xml.sax.saxutils import escape
from PIL import ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
# Widths are measured in DejaVu, wider than the fonts readers will have.
F = "/usr/share/fonts/truetype/dejavu/DejaVuSans%s.ttf"
_f = {}
def width(s, size, bold):
    k = (size, bold)
    if k not in _f:
        _f[k] = ImageFont.truetype(F % ("-Bold" if bold else ""), size)
    return _f[k].getlength(s) * 0.93
def wrap(s, size, bold, w):
    out, cur = [], ""
    for word in s.split():
        t = (cur + " " + word).strip()
        if cur and width(t, size, bold) > w:
            out.append(cur); cur = word
        else:
            cur = t
    return out + [cur] if cur else out

THEMES = {
    "": dict(bg="#ffffff", ink="#0e1b2e", soft="#4b5a6b", line="#51606f",
             teal="#d5f1ef", blue="#dfe6fb", orange="#ffecc9", off="#edf0f4",
             tealL="#0f8f8c", blueL="#1b3fb5", orangeL="#c77700", offL="#98a4b1",
             road="#39424f", roadink="#ffffff"),
    "-dark": dict(bg="#0d1826", ink="#eef4fa", soft="#b4c2d0", line="#9fb0c1",
             teal="#123b42", blue="#1b2c5c", orange="#4a3411", off="#1d2836",
             tealL="#39c6c0", blueL="#86a4ff", orangeL="#ffb547", offL="#5d6c7c",
             road="#2f3b4b", roadink="#ffffff"),
}

class D:
    def __init__(s, w, h, title, desc, t):
        s.w, s.h, s.t = w, h, t
        s.o = [f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {w} {h}" width="{w}" height="{h}" role="img" aria-labelledby="t d" font-family="Helvetica Neue, Segoe UI, Arial, sans-serif">',
               f'<title id="t">{escape(title)}</title><desc id="d">{escape(desc)}</desc>',
               f'<defs><marker id="a" viewBox="0 0 10 10" refX="9" refY="5" markerWidth="4.6" markerHeight="4.6" orient="auto-start-reverse"><path d="M0 0L10 5L0 10z" fill="{t["line"]}"/></marker></defs>',
               f'<rect width="{w}" height="{h}" fill="{t["bg"]}"/>']
        s.text(28, 42, title, 26, True)
    def text(s, x, y, v, size=15, bold=False, fill="ink", anchor="start"):
        s.o.append(f'<text x="{x}" y="{y}" font-size="{size}" fill="{s.t[fill]}" text-anchor="{anchor}"' + (' font-weight="700"' if bold else '') + f'>{escape(v)}</text>')
    def para(s, x, y, w, v, size=15, bold=False, fill="ink", anchor="start"):
        for l in wrap(v, size, bold, w):
            s.text(x, y, l, size, bold, fill, anchor); y += round(size * 1.36)
        return y
    def box(s, x, y, w, h, col, head, lines=(), size=14, hs=17, dash=False):
        """lines: each a paragraph; one starting '- ' gets a bullet"""
        ink = "roadink" if col == "road" else "ink"
        st = s.t.get(col + "L", s.t["road"])
        s.o.append(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="8" fill="{s.t[col]}" stroke="{st}" stroke-width="2"' + (' stroke-dasharray="7 5"' if dash else '') + '/>')
        yy = y + 14 + hs - 3
        if head: yy = s.para(x + 14, yy, w - 28, head, hs, True, ink)
        for l in lines:
            if l.startswith("- "):
                s.o.append(f'<circle cx="{x+18}" cy="{yy-5}" r="2.6" fill="{s.t[ink]}"/>')
                yy = s.para(x + 28, yy, w - 42, l[2:], size, False, ink) + 3
            else:
                yy = s.para(x + 14, yy, w - 28, l, size, False, ink) + 4
        if yy - size > y + h - 4: print("OVERFLOW", s.o[1][:60], head, yy - size - y - h)
    def arrow(s, pts, label=None, lx=0, ly=0, both=False, anchor="middle", dash=False, lw=150):
        p = "M" + "L".join(f"{a} {b}" for a, b in pts)
        s.o.append(f'<path d="{p}" fill="none" stroke="{s.t["line"]}" stroke-width="2.5" marker-end="url(#a)"' + (' marker-start="url(#a)"' if both else '') + (' stroke-dasharray="6 5"' if dash else '') + '/>')
        if label: s.para(lx, ly, lw, label, 13, False, "soft", anchor)
    def save(s, name):
        s.o.append("</svg>\n")
        open(os.path.join(HERE, name), "w").write("\n".join(s.o))

def tasks(t):
    d = D(1120, 560, "Strada's three tasks", "The browser, network and web content tasks and what passes between them.", t)
    d.para(28, 70, 1060, "One program, started once for each task. On a Pi 4 with MWC every tab has a web content task of its own; elsewhere the tabs share one. Quitting Strada ends them all.", 15, False, "soft")
    d.box(28, 110, 300, 236, "teal", "Strada", ["The browser itself", "- Window, tabs, toolbar, menus", "- Icon bar, Choices", "- Bookmarks, history, passwords", "- Advert and tracker blocker's rules", "- Save boxes and dragging", "- Has the GPU copy the page into the window"])
    d.box(770, 110, 322, 270, "orange", "WebKit web content", ["The page, or all of them", "- Runs its scripts (JavaScriptCore)", "- Styles and layout (WebCore)", "- Paints and composites (Skia)", "- Decodes video and sound (reelcore)", "- Guarded: no opening of your files, no network of its own (calls and network cameras apart), no starting of programs"])
    d.box(400, 340, 300, 192, "blue", "WebKit network", ["All fetching", "- http and https (libsoup, HTTP/2)", "- TLS 1.2 and 1.3 (Mbed TLS)", "- Cookies, cache, site storage", "- Checks which site may read what"])
    d.arrow([(328, 160), (770, 160)], "pages to open, clicks, keys", 549, 150, lw=380)
    d.arrow([(770, 215), (328, 215)], "finished pictures of the page and video", 549, 205, lw=420)
    d.text(549, 240, "(shared memory and GPU buffers)", 13, False, "soft", "middle")
    d.arrow([(790, 380), (790, 400), (700, 400)], both=True)
    d.text(757, 326, "requests out, data back", 13, False, "soft", "end")
    d.arrow([(200, 346), (200, 382), (400, 382)], both=True)
    d.text(300, 372, "cookies, downloads", 13, False, "soft", "middle")
    d.box(28, 460, 230, 72, "off", "Internet", ["Sites, video, downloads"])
    d.arrow([(258, 496), (400, 496)], "sockets", 329, 486, both=True)
    d.box(770, 420, 322, 112, "road", "StradaIPC module", ["Wakes a task as soon as there's something for it. On a Pi it also puts video pictures into the hardware overlay."])
    return d

def jits(t):
    d = D(1120, 672, "The script engines and their JITs", "JavaScript tiers from interpreter to DFG, and the regular expression, CSS and WebAssembly compilers.", t)
    d.text(28, 84, "JavaScript (JavaScriptCore, 32-bit ARM and NEON)", 18, True)
    d.box(28, 104, 150, 112, "off", "Parser", ["Script text becomes bytecode"])
    d.box(228, 104, 190, 112, "teal", "LLInt", ["Interpreter. Every function starts here"])
    d.box(468, 104, 210, 112, "blue", "Baseline JIT", ["Quick, plain machine code. Inline caches learn where properties are"])
    d.box(728, 104, 210, 112, "orange", "DFG JIT", ["Optimises for the types seen so far. DOMJIT speeds calls into the page"])
    d.box(988, 104, 104, 112, "off", "FTL", ["Not used: 64-bit only"], dash=True)
    d.arrow([(178, 194), (228, 194)]); d.arrow([(418, 194), (468, 194)]); d.arrow([(678, 194), (728, 194)])
    d.text(443, 184, "warm", 13, False, "soft", "middle"); d.text(703, 184, "hot", 13, False, "soft", "middle")
    d.arrow([(833, 216), (833, 250), (573, 250), (573, 216)], "a guess was wrong: carry on in Baseline", 703, 270, lw=330)
    d.text(28, 316, "Other compilers", 18, True)
    rows = [("Regular expressions", "Yarr JIT", "Compiles patterns, including Unicode ones (/u and /v). Odd ones use Yarr's interpreter", "teal"),
            ("CSS", "Selector JIT", "Compiles style rules, so matching them to the page's elements is quick", "blue"),
            ("WebAssembly", "BBQ JIT", "Compiles each function the first time it's called, SIMD (NEON) included. OMG and the IPInt interpreter aren't used", "orange")]
    y = 332
    for a, b, c, col in rows:
        d.box(28, y, 220, 68, "off", a, ["from the page"])
        d.arrow([(248, y + 34), (300, y + 34)])
        d.box(300, y, 792, 68, col, b, [c]); y += 80
    d.box(28, 584, 520, 68, "road", "The garbage collector", ["Marks on the worker cores, beside the page"])
    d.box(572, 584, 520, 68, "road", "Extra security for a site", ["LLInt only: no JIT, no WebAssembly"])
    return d

def engine(t):
    d = D(1120, 806, "What's inside Strada", "Layers of the program: front end, WebKit, WebCore and JavaScriptCore, libraries, UnixLib, modules, RISC OS.", t)
    d.o.append(f'<rect x="16" y="62" width="1088" height="528" rx="12" fill="none" stroke="{t["offL"]}" stroke-width="2" stroke-dasharray="7 5"/>')
    d.text(30, 86, "One program, linked whole: Code, 137 MB. WebKit is Thumb-2 code; the libraries under it are ARM code", 14, False, "soft")
    d.box(28, 98, 1064, 66, "teal", "Front end: StradaUI", ["Tabs, Choices, passwords, blocker, Hotlist, Save boxes, inspector, captions over video"])
    d.box(28, 176, 1064, 66, "blue", "WebKit", ["The three tasks and the messages between them, the network side, the guard, sharing of pictures"])
    d.box(28, 254, 660, 134, "blue", "WebCore", ["- HTML and SVG parsing, DOM, CSS, layout, text shaping", "- Painting, layers and the Skia compositor", "- Media: MSE, Web Audio, WebRTC, canvas", "- Fetch, storage, Web Workers"])
    d.box(700, 254, 392, 134, "orange", "JavaScriptCore", ["- LLInt, Baseline and DFG JITs", "- Yarr, WebAssembly BBQ", "- Garbage collector, web inspector's debugger"])
    d.box(28, 400, 1064, 42, "blue", "WTF: strings, threads, run loops, memory, and which core each thread runs on")
    lib = [("Drawing", "Skia, HarfBuzz, FreeType, fontconfig, JPEG, PNG, WebP"), ("Network", "libsoup, nghttp2, Mbed TLS, SQLite"),
           ("Media", "reelcore, FFmpeg, hwvideo, libdatachannel"), ("Desktop", "riscos-gtk (GTK 3), GLib, Pango, Cairo, ICU, libxml2")]
    for i, (a, b) in enumerate(lib): d.box(28 + i * 268, 454, 260, 78, "teal", a, [b], 13, 15)
    d.box(28, 544, 1064, 36, "off", "riscos-unixlib-web: files, sockets, memory and pthreads, on every core", hs=14)
    d.arrow([(560, 592), (560, 618)], both=True)
    d.box(28, 620, 350, 88, "off", "Loaded beside it", ["!MesaLibs (OpenGL ES), SharedUnixLibrary, ARMEABISupport, sound modules"])
    d.box(385, 620, 350, 88, "off", "Drivers and MWC", ["RISC3D with V3DRender or EtnaRender. MWC runs threads on the other cores"])
    d.box(742, 620, 350, 88, "off", "Strada's own modules", ["StradaIPC. HWVideoIPU, from ReelHWAccel, for the ARMX6"])
    d.box(28, 720, 1064, 66, "road", "RISC OS 5 and the hardware", ["Kernel, Wimp, network stack; ARM cores, GPU, video decoder, display"])
    return d

def screen(t):
    d = D(1120, 600, "From a web address to the screen", "Seven steps from fetching to presenting, and the GPU path on each machine.", t)
    st = [("Fetch", "Network task. The blocker drops adverts and trackers", "blue"), ("Parse", "HTML becomes the page's tree, the DOM", "orange"),
          ("Style", "CSS rules matched by the selector JIT", "orange"), ("Layout", "Where every box and line of text goes", "orange"),
          ("Paint", "Skia draws tiles, on the worker cores", "orange"), ("Composite", "Skia puts the layers together on the GPU", "orange"),
          ("Present", "Strada's task has the GPU copy it to the window", "teal")]
    x = 28
    for i, (a, b, c) in enumerate(st):
        d.box(x, 72, 132, 122, c, a, [b], 13)
        if i < 6: d.arrow([(x + 132, 180), (x + 155, 180)])
        x += 155
    d.arrow([(714, 194), (714, 226), (249, 226), (249, 194)], "a script changes the page: only what changed is done again", 480, 246, lw=460)
    d.text(28, 296, "How the last two steps reach the graphics chip", 18, True)
    for y, m, c in ((308, "Raspberry Pi 4", ["Skia, OpenGL ES", "Mesa (!MesaLibs)", "RISC3D", "V3DRender", "VideoCore VI"]),
                    (374, "ARMX6 (i.MX6)", ["Skia, OpenGL ES", "Mesa (!MesaLibs)", "RISC3D", "EtnaRender", "Vivante GC2000"])):
        d.text(28, y + 33, m, 16, True)
        for i, v in enumerate(c):
            X = 190 + i * 184
            d.box(X, y + 6, 160, 42, "road" if i == 4 else "teal" if i in (0, 1) else "off", v, hs=14)
            if i: d.arrow([(X - 24, y + 27), (X, y + 27)])
    d.text(28, 482, "RISC OS on Linux", 16, True)
    for i, (v, c) in enumerate((("Skia, OpenGL ES", "teal"), ("Mesa (!MesaLibs)", "teal"), ("RISC3D", "off"), ("Linux3D", "off"), ("rol-3d", "blue"), ("Mesa on Linux", "blue"), ("Linux's driver", "road"))):
        X = 190 + i * 130.33
        d.box(round(X), 446, 114, 58, c, v, hs=13)
        if i: d.arrow([(round(X) - 16, 475), (round(X), 475)])
    d.para(28, 534, 1060, "rol-3d is a Linux program: it replays the RISC OS Mesa's commands through Linux's own Mesa.", 14, False, "soft")
    d.para(28, 556, 1060, "Simple pages that move no layers about are painted and copied by the processor alone, which is quicker for them. Without a GPU driver every page is, and on RISC OS on Linux too for now, unless Strada$GPU is on.", 14, False, "soft")
    return d

def video(t):
    d = D(1120, 850, "How video reaches the screen", "Video path on the ARMX6, on the Raspberry Pi 4 and on RISC OS on Linux.", t)
    d.para(28, 70, 1060, "A playing video isn't drawn into the page: it goes round it, so the page needn't be redrawn for each picture. RISC OS on Linux is the exception for now.", 15, False, "soft")
    a = [("Fetch", "The site's script asks for pieces of video; the network task gets them", "blue"), ("Unpack", "reelcore, on FFmpeg, separates video and sound", "orange")]
    for i, (h, b, c) in enumerate(a): d.box(28 + i * 270, 100, 230, 108, c, h, [b])
    d.arrow([(258, 158), (298, 158)])
    d.box(568, 100, 230, 108, "orange", "Sound", ["Decoded by FFmpeg, played through SharedSoundBuffer. The clock pictures follow"])
    d.arrow([(528, 158), (568, 158)])
    def lane(y, head, steps):
        d.text(28, y, head, 18, True)
        n = len(steps); w = (1064 - (n - 1) * 30) // n; x = 28
        for i, (h, b, c) in enumerate(steps):
            d.box(x, y + 16, w, 122, c, h, [b], 13)
            if i < n - 1: d.arrow([(x + w, y + 85), (x + w + 30, y + 85)])
            x += w + 30
    d.arrow([(413, 208), (413, 250)])
    lane(290, "ARMX6", [("VPU", "The i.MX6's decoder unpacks H.264. HWVideoIPU takes its interrupts", "orange"), ("Shared memory", "The web content task passes each picture to Strada's task", "orange"),
        ("Captions", "Captions and controls over the video are blended into the picture", "teal"), ("GC320", "The 2D chip scales it into the window, at the screen's refresh", "teal"), ("Screen", "Page and video together, shown by the i.MX6's IPU", "road")])
    lane(472, "Raspberry Pi 4", [("VideoCore or HEVC block", "H.264 by the VideoCore, H.265 by the Pi 4's own decoder", "orange"), ("StradaIPC", "Puts the picture into the overlay from the web content task, at the refresh", "orange"),
        ("Overlay", "The display hardware scales it and lays it over the window", "road"), ("Screen", "No copying by the processor", "road")])
    lane(654, "RISC OS on Linux", [("FFmpeg", "The processor unpacks H.264, on the worker cores, up to 720 lines", "orange"), ("Shared memory", "The web content task passes the page, with the video in it, to Strada's task", "orange"),
        ("Strada", "Copies what changed into the window", "teal"), ("Screen", "Linux shows RISC OS's screen", "road")])
    d.para(28, 816, 1060, "Other formats are decoded by FFmpeg on the processor. When something on the page covers or fades a video in a way its path can't show, the GPU draws the video as part of the page.", 14, False, "soft")
    return d

def cores(t):
    d = D(1120, 490, "Which core does what", "Work on core 0 and on MWC's worker cores.", t)
    d.para(28, 70, 1060, "RISC OS and the desktop run on core 0 only. Multicore's MWC module runs Strada's threads on the others. Without MWC, everything runs on core 0.", 15, False, "soft")
    d.box(28, 112, 330, 352, "teal", "Core 0", ["- The Wimp, windows and menus", "- Strada's own window (GTK)", "- The network task's sockets", "- Messages between the tasks", "- Handing video to the decoder", "- SWIs that worker threads ask for: MWC sends them here"])
    d.box(420, 112, 672, 352, "orange", "Worker cores (three on a Pi 4 or a quad ARMX6)", [])
    j = ["Painting tiles (Skia)", "Compositor", "Garbage collection", "Decoding pictures", "Web Workers", "TLS connection set-up", "FFmpeg's decoding", "CSS blur and filters", "Web Audio reverb"]
    for i, v in enumerate(j): d.box(440 + (i % 3) * 214, 160 + (i // 3) * 60, 204, 50, "off", v, hs=14)
    d.box(440, 344, 632, 106, "blue", "Stage 2: the page's scripts and layout too", ["The web content task's main thread moves to a worker, and a small \"pump\" thread stays on core 0 for the Wimp. The default with MWC on the ARMX6, the Pi 4 and RISC OS on Linux.", "*Set Strada$MainCore core0 keeps it on core 0"])
    d.arrow([(358, 250), (420, 250)], both=True)
    return d

def without(t):
    d = D(1120, 846, "Without MWC or RISC3D", "What changes when there are no worker cores or no graphics driver, and the path a page takes with neither.", t)
    d.para(28, 70, 1060, "Neither is needed. Strada looks for each as it starts, and does the work another way if it isn't there. This is how it's meant to run on other ARMv7 computers with NEON.", 15, False, "soft")
    def table(x, head, sub, a, b, rows):
        d.text(x, 126, head, 18, True); d.text(x, 146, sub, 13, False, "soft")
        d.box(x + 104, 158, 196, 34, "teal", a, hs=14); d.box(x + 308, 158, 208, 34, "off", b, hs=14)
        y = 200
        for h, p, q, hh in rows:
            d.para(x, y + 24, 98, h, 13, True)
            d.box(x + 104, y, 196, hh, "teal", "", [p], 13, 12); d.box(x + 308, y, 208, hh, "off", "", [q], 13, 12)
            y += hh + 8
    table(28, "MWC", "Other cores", "With it", "Without it", [
        ("Page scripts and layout", "On a worker core", "On core 0, taking turns with the desktop. The JITs work as usual", 72),
        ("Painting and pictures", "On the worker cores, several at once", "Threads that take turns on core 0", 58),
        ("Tabs", "Pi 4: a task for each tab. ARMX6: one for all", "One task for all the tabs", 58),
        ("Video by FFmpeg", "Shared between the worker cores", "On core 0 with everything else", 58)])
    table(576, "RISC3D and a driver", "The graphics chip", "With them", "Without them", [
        ("Painting", "By the processor (Skia)", "The same", 72),
        ("Putting layers together", "By the GPU, for pages that move layers about", "By the processor", 58),
        ("Into the window", "The GPU copies it", "The processor copies it", 58),
        ("3D in pages (WebGL)", "Yes", "No. Pages are told there is none", 58)])
    d.text(28, 512, "A page's path with neither: everything on core 0", 18, True)
    st = [("Fetch", "Network task", "blue"), ("Scripts, style, layout", "JITs on. One page task for all the tabs", "orange"), ("Paint", "Skia, by the processor", "orange"),
          ("Shared memory", "The finished picture", "off"), ("Window", "Strada's task copies what changed to the screen", "teal")]
    x = 28
    for i, (h, b, c) in enumerate(st):
        d.box(x, 528, 188, 98, c, h, [b], 13, 15)
        if i < 4: d.arrow([(x + 188, 575), (x + 219, 575)])
        x += 219
    d.box(28, 646, 520, 126, "orange", "Video", ["Decoding hardware is separate from both: a Pi's VideoCore and overlay work without MWC or RISC3D. With no decoder that Strada knows, FFmpeg decodes on the processor. With no worker cores either, sites are asked for 480 lines at most (Strada$VideoMax changes it)."], 13)
    d.box(572, 646, 520, 126, "road", "What it costs: frames a second, moving boxes / scrolling", ["Pi 4 with both: 61 / 43", "Pi 4, no GPU: 32 / 46", "Pi 4, no GPU, one core: 22 / 40", "ARMX6 with both: 50 / 16. No GPU: 13 / 10.5"], 13, 15)
    d.para(28, 798, 1060, "Measured with build 0.0.0.474 on Strada's own GPU test page, with the parts switched off, one run each. Not yet tried on a computer that has neither.", 14, False, "soft")
    return d

def build(t):
    d = D(1120, 622, "How Strada is built and started", "Build steps on Linux and what happens when !Strada is double-clicked.", t)
    def col(x, w, head, st):
        d.text(x, 84, head, 18, True); y = 100
        for i, (h, b, c, hh) in enumerate(st):
            d.box(x, y, w, hh, c, h, [b])
            y += hh
            if i < len(st) - 1: d.arrow([(x + 60, y), (x + 60, y + 24)]); y += 24
    col(28, 510, "On Linux", [("Sources", "Stock WebKitGTK 2.54.6 and patches/webkitgtk-2.54.6-riscos.diff", "blue", 66), ("Compile to Thumb-2", "GCC 16.2 (riscos-crossdev), ARMv7 with NEON. The JITs only make Thumb-2 code, so all of WebKit is", "blue", 84),
        ("Add the ports", "Static libraries of riscos-gtk, riscos-ffmpeg, ReelHWAccel, UnixLib", "orange", 66),
        ("Link it whole, three times", "RISC OS shared libraries must be ARM code, so it's static. Comparing three addresses finds every address in the code", "orange", 84),
        ("Split and package", "Code, which all the tasks share, and Data, a copy for each", "teal", 66)])
    col(582, 510, "On RISC OS", [("!Run", "Checks for and loads the modules. Starter shows the loading window", "teal", 66), ("Loader", "Loads Code once into a dynamic area, and corrects its addresses for where that landed", "teal", 84),
        ("Strada", "The first task. Its own data is in its slot", "orange", 66), ("Web content and network tasks", "Started by the first. They use the same copy of Code", "orange", 66),
        ("Mesa", "Loaded from !MesaLibs through SOManager, shared with other programs", "off", 66)])
    d.para(582, 570, 510, "Sharing Code saves about 270 MB, and changing task doesn't have to map it in and out.", 14, False, "soft")
    return d

def backports(t):
    d = D(1120, 700, "JITs brought over to 32-bit ARM", "What came from WebKit's 64-bit code, what was put back from older 32-bit versions, and what isn't used.", t)
    d.para(28, 70, 1060, "WebKitGTK 2.54 has no JIT on 32-bit ARM. Strada's patch puts back and extends the old ones, and converts parts that are 64-bit only.", 15, False, "soft")
    def col(x, w, head, c, items, hh):
        d.text(x, 134, head, 18, True); y = 150
        for (h, b), k in zip(items, hh):
            d.box(x, y, w, k, c, h, [b], 13, 15); y += k + 10
    col(28, 392, "Converted from 64-bit (AArch64)", "orange", [
        ("DOMJIT", "The DFG reads the page's objects without a full call"),
        ("Megamorphic inline caches", "For code that meets more than 8 shapes of object: get, put and in by name; get and in by key"),
        ("Unicode regular expressions", "/u and /v patterns, in 16-bit text"),
        ("Nested brackets and back references", "In regular expressions; Yarr's interpreter did these before"),
        ("WebAssembly SIMD", "128-bit operations, on NEON"),
        ("WebAssembly tail calls to other modules", "And out to JavaScript"),
    ], [62, 78, 62, 62, 62, 62])
    col(440, 332, "Put back, then extended", "blue", [
        ("Baseline JIT", "2.52's, with new 32-bit inline caches written"),
        ("DFG JIT", "From 2.52. Newer nodes written, and fast Map and Set loops"),
        ("Yarr", "Regular expressions: 2.52's, much extended"),
        ("BBQ", "WebAssembly. From 2.52.6, with 2.54's memory operations for 32-bit"),
        ("CSS selector JIT", "From 2.44, brought across two major versions"),
    ], [62, 78, 62, 78, 62])
    col(792, 300, "Not used", "off", [
        ("FTL", "The top JavaScript JIT. About 27,500 lines written for 64-bit values"),
        ("OMG", "The optimising WebAssembly JIT. Its 32-bit code has gone upstream"),
        ("RegExp.test inside the DFG", "64-bit only"),
        ("Code shared between pages", "Baseline code compiled once for all: off on 32-bit"),
    ], [78, 78, 62, 78])
    d.text(28, 626, "What it bought, on a Pi 4", 18, True)
    d.para(28, 652, 1060, "Reading o.name with 64 shapes of object: 123 ms before, 30 ms after. Counting matches of a /u pattern: 26 ms before, 2 ms after.", 15)
    d.para(28, 676, 1060, "Build 0.0.0.316 against 0.0.0.322, on the port's own JIT speed page (tests/jitcheck).", 14, False, "soft")
    return d

for f in (tasks, engine, jits, backports, screen, video, cores, without, build):
    for suffix, t in THEMES.items():
        f(t).save(f.__name__ + suffix + ".svg")
