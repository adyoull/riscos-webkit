#!/usr/bin/env python3
"""riscos-webkit: Strada's sprite files from strada-1024.png.

The artwork (the owner's, 24 Dec 2026) is wider than it is high: a sprite
is as big as the artwork itself, with no empty rows above and below it.

  mksprites.py OUT_DIR    writes !Sprites,ff9, !Sprites11,ff9 and Splash,ff9
                          (Splash: "splash", 128 pixels square at 90 dpi,
                          for the loading window)

Each holds !strada (the application's icon) and sm!strada (its small icon),
as 32 bits a pixel (&00BBGGRR words) with a 1-bit mask, as riscos-gtk's
template's sprites are: !Sprites 40 and 20 pixels wide at 90 dpi,
!Sprites11 80 and 40 at 180 dpi.

Copyright (c) 2026 Andrew Youll. BSD-2-Clause."""
import os, struct, sys
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
SOURCE = Image.open(os.path.join(HERE, 'strada-1024.png')).convert('RGBA')

ARTWORK = SOURCE.crop(SOURCE.getchannel('A').point(lambda v: 255 if v > 16 else 0).getbbox())

def sprite(name, width, mode, square=False):
    height = round(ARTWORK.height * width / ARTWORK.width)
    # premultiplied, so that the outline keeps its own colour at the edges
    im = ARTWORK.convert('RGBa').resize((width, height), Image.LANCZOS).convert('RGBA')
    if square:
        whole = Image.new('RGBA', (width, width))
        whole.paste(im, (0, (width - height) // 2))
        im, height = whole, width
    words = width  # 32 bits a pixel: a word each
    mask_words = (width + 31) // 32
    image = bytearray()
    mask = bytearray()
    for y in range(height):
        row = bytearray(mask_words * 4)
        for x in range(width):
            r, g, b, a = im.getpixel((x, y))
            if a < 128:
                r = g = b = 0
            else:
                row[x // 8] |= 1 << (x % 8)
            image += struct.pack('<I', r | g << 8 | b << 16)
        mask += row
    header_size = 44
    total = header_size + len(image) + len(mask)
    header = struct.pack('<I12s7I', total, name.encode().ljust(12, b'\0'),
                         words - 1, height - 1, 0, 31,
                         header_size, header_size + len(image), mode)
    return header + bytes(image) + bytes(mask)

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
    f.write(area([sprite('splash', 128, 0x301680B5, square=True)]))
