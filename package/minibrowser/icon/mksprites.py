#!/usr/bin/env python3
"""riscos-webkit: Strada's sprite files from strada-1024.png.

The artwork (the owner's, 24 Dec 2026) is wider than it is high: a sprite
is as big as the artwork itself, with no empty rows above and below it.

  mksprites.py OUT_DIR    writes !Sprites,ff9, !Sprites11,ff9 and Splash,ff9
                          (Splash: "splash", the logo banner, 480 pixels wide
                          at 90 dpi on white, for the loading window)

Each holds !strada (the application's icon) and sm!strada (its small icon),
as 32 bits a pixel (&00BBGGRR words) with an 8-bit alpha mask (bit 31 of the
mode word; RISC OS 5.2x and Select's SpriteExtend), so that the outline
blends into whatever is behind it (0.0.0.351; a 1-bit mask left it jagged): !Sprites 40 and 20 pixels wide at 90 dpi,
!Sprites11 80 and 40 at 180 dpi.

Copyright (c) 2026 Andrew Youll. BSD-2-Clause."""
import os, struct, sys
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
SOURCE = Image.open(os.path.join(HERE, 'strada-1024.png')).convert('RGBA')

ARTWORK = SOURCE.crop(SOURCE.getchannel('A').point(lambda v: 255 if v > 16 else 0).getbbox())

def sprite(name, width, mode):
    height = round(ARTWORK.height * width / ARTWORK.width)
    # premultiplied, so that the outline keeps its own colour at the edges
    im = ARTWORK.convert('RGBa').resize((width, height), Image.LANCZOS).convert('RGBA')
    words = width  # 32 bits a pixel: a word each
    mask_bytes = (width + 3) & ~3  # 8 bits a pixel, each row a whole number of words
    image = bytearray()
    mask = bytearray()
    for y in range(height):
        row = bytearray(mask_bytes)
        for x in range(width):
            r, g, b, a = im.getpixel((x, y))
            if not a:
                r = g = b = 0
            row[x] = a
            image += struct.pack('<I', r | g << 8 | b << 16)
        mask += row
    header_size = 44
    total = header_size + len(image) + len(mask)
    header = struct.pack('<I12s7I', total, name.encode().ljust(12, b'\0'),
                         words - 1, height - 1, 0, 31,
                         header_size, header_size + len(image), mode | 1 << 31)
    return header + bytes(image) + bytes(mask)

def banner(name, width, mode):
    """The logo banner on white, with no mask (the loading window is white)"""
    logo = Image.open(os.path.join(HERE, '..', 'branding', 'strada-logo-light.png')).convert('RGBA')
    white = Image.new('RGBA', logo.size, (255, 255, 255, 255))
    white.alpha_composite(logo)
    height = round(logo.height * width / logo.width)
    im = white.convert('RGB').resize((width, height), Image.LANCZOS)
    image = b''.join(struct.pack('<I', r | g << 8 | b << 16) for r, g, b in im.get_flattened_data())
    return struct.pack('<I12s7I', 44 + len(image), name.encode().ljust(12, b'\0'),
                       width - 1, height - 1, 0, 31, 44, 44, mode) + image

def area(sprites):
    body = b''.join(sprites)
    # The file is a sprite area without its first word (the area's size)
    return struct.pack('<3I', len(sprites), 16, 16 + len(body)) + body

out = sys.argv[1] if len(sys.argv) > 1 else '.'
with open(os.path.join(out, '!Sprites,ff9'), 'wb') as f:
    f.write(area([sprite('!strada', 40, 0x301680B5), sprite('sm!strada', 20, 0x301680B5)]))
with open(os.path.join(out, '!Sprites11,ff9'), 'wb') as f:
    f.write(area([sprite('!strada', 80, 0x302D0169), sprite('sm!strada', 40, 0x302D0169)]))
with open(os.path.join(out, 'Splash,ff9'), 'wb') as f:
    f.write(area([banner('splash', 480, 0x301680B5)]))
