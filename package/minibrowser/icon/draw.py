#!/usr/bin/env python3
# riscos-webkit: draws Strada's icon (strada-1024.png); mksprites.py makes
# the RISC OS sprite files from it. Copyright (c) 2026 Andrew Youll. BSD-2-Clause.
# Strada's icon: a road (strada: road, street; Spanish "estrada") running
# into a globe on the horizon: the way out to the web
from PIL import Image, ImageDraw, ImageFilter
import math

S = 1024

def lerp(a, b, t):
    return tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(len(a)))

def draw():
    img = Image.new('RGBA', (S, S), (0, 0, 0, 0))

    # The globe, rising over the horizon
    cx, cy, r = 512, 430, 360
    globe = Image.new('RGBA', (S, S), (0, 0, 0, 0))
    g = ImageDraw.Draw(globe)
    for i in range(r, 0, -2):  # light from the top left
        t = i / r
        col = lerp((120, 190, 255), (20, 80, 190), t)
        ox, oy = cx - (r - i) * 0.35, cy - (r - i) * 0.35
        g.ellipse((ox - i, oy - i, ox + i, oy + i), fill=col + (255,))
    mask = Image.new('L', (S, S), 0)
    ImageDraw.Draw(mask).ellipse((cx - r, cy - r, cx + r, cy + r), fill=255)
    lines = Image.new('RGBA', (S, S), (0, 0, 0, 0))
    l = ImageDraw.Draw(lines)
    w = 16
    # meridians
    for k in (-0.62, 0.0, 0.62):
        rx = abs(k) * r if k else 0
        if k == 0:
            l.line((cx, cy - r, cx, cy + r), fill=(235, 245, 255, 230), width=w)
        for rx in ([r * 0.38, r * 0.75] if k == 0 else []):
            l.ellipse((cx - rx, cy - r, cx + rx, cy + r), outline=(235, 245, 255, 230), width=w)
    # parallels
    for f in (-0.55, 0.0, 0.55):
        y = cy + f * r
        half = math.sqrt(max(0, r * r - (f * r) ** 2))
        l.line((cx - half, y, cx + half, y), fill=(235, 245, 255, 230), width=w)
    globe = Image.composite(Image.alpha_composite(globe, lines), Image.new('RGBA', (S, S), (0, 0, 0, 0)), mask)
    img = Image.alpha_composite(img, globe)
    d = ImageDraw.Draw(img)
    d.ellipse((cx - r, cy - r, cx + r, cy + r), outline=(10, 30, 70, 255), width=22)

    # The land in front of it: a hill, rounded at the bottom corners
    hill = Image.new('L', (S, S), 0)
    ImageDraw.Draw(hill).ellipse((-260, 610, S + 260, 1500), fill=255)
    box = Image.new('L', (S, S), 0)
    ImageDraw.Draw(box).rounded_rectangle((26, 0, S - 26, S - 20), radius=150, fill=255)
    from PIL import ImageChops
    landmask = ImageChops.multiply(hill, box)
    edge_mask = landmask.filter(ImageFilter.MaxFilter(23))
    img = Image.composite(Image.new('RGBA', (S, S), (20, 60, 20, 255)), img, edge_mask)
    grass = Image.new('RGBA', (S, S), (0, 0, 0, 0))
    gd = ImageDraw.Draw(grass)
    for y in range(600, S):  # lighter towards the horizon
        t = (y - 600) / (S - 600)
        gd.line((0, y, S, y), fill=lerp((95, 185, 75), (50, 135, 45), t) + (255,))
    img = Image.composite(grass, img, landmask)
    d = ImageDraw.Draw(img)

    # The road: wide at the front, narrowing to the horizon at the globe
    road = Image.new('RGBA', (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(road)
    top_y, bot_y = 640, 1010
    tl, tr = 486, 538
    bl, br = 170, 854
    d.polygon([(tl, top_y), (tr, top_y), (br, bot_y), (bl, bot_y)], fill=(60, 60, 66, 255))
    # its edges
    def edge(x0, x1, width0, width1, col):
        steps = 60
        for i in range(steps):
            t0, t1 = i / steps, (i + 1) / steps
            y0, y1 = top_y + (bot_y - top_y) * t0, top_y + (bot_y - top_y) * t1
            xa, xb = x0 + (x1 - x0) * t0, x0 + (x1 - x0) * t1
            d.line((xa, y0, xb, y1), fill=col, width=int(width0 + (width1 - width0) * t0))
    edge(tl + 8, bl + 36, 4, 22, (240, 240, 240, 255))
    edge(tr - 8, br - 36, 4, 22, (240, 240, 240, 255))
    # the dashed centre line, the dashes longer as they come nearer
    t = 0.0
    while t < 1:
        n = 0.05 + 0.13 * t
        t0, t1 = t, min(1, t + n * 0.55)
        y0, y1 = top_y + (bot_y - top_y) * t0, top_y + (bot_y - top_y) * t1
        wa, wb = 3 + 26 * t0, 3 + 26 * t1
        d.polygon([(512 - wa / 2, y0), (512 + wa / 2, y0), (512 + wb / 2, y1), (512 - wb / 2, y1)], fill=(255, 205, 40, 255))
        t += n
    # outline of the road
    d.line([(tl, top_y), (bl, bot_y)], fill=(20, 20, 24, 255), width=14)
    d.line([(tr, top_y), (br, bot_y)], fill=(20, 20, 24, 255), width=14)
    img = Image.composite(road, img, ImageChops.multiply(road.split()[3], landmask))
    # the hill's outline again over the road's end
    outline = ImageChops.subtract(edge_mask, landmask)
    img = Image.composite(Image.new('RGBA', (S, S), (20, 60, 20, 255)), img, outline)
    return img

big = draw()
import os, sys
os.chdir(os.path.dirname(os.path.abspath(__file__)))
big.save('strada-1024.png')

