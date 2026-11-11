#!/usr/bin/env python3
"""riscos-webkit: Strada's sprite files from strada-1024.png (draw.py).

  mksprites.py OUT_DIR    writes !Sprites,ff9, !Sprites11,ff9 and Splash,ff9
                          (Splash: "splash", 128 pixels square at 90 dpi,
                          for the loading window)

Each holds !strada (the application's icon) and sm!strada (its small icon),
as 32 bits a pixel (&00BBGGRR words) with a 1-bit mask, as riscos-gtk's
template's sprites are: !Sprites 34 and 17 pixels square at 90 dpi,
!Sprites11 68 and 34 at 180 dpi.

Copyright (c) 2026 Andrew Youll. BSD-2-Clause."""
import os, struct, sys
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
SOURCE = Image.open(os.path.join(HERE, 'strada-1024.png')).convert('RGBA')

def sprite(name, size, mode):
    im = SOURCE.resize((size, size), Image.LANCZOS)
    words = size  # 32 bits a pixel: a word each
    mask_words = (size + 31) // 32
    image = bytearray()
    mask = bytearray()
    for y in range(size):
        row = bytearray(mask_words * 4)
        for x in range(size):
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
                         words - 1, size - 1, 0, 31,
                         header_size, header_size + len(image), mode)
    return header + bytes(image) + bytes(mask)

def area(sprites):
    body = b''.join(sprites)
    # The file is a sprite area without its first word (the area's size)
    return struct.pack('<3I', len(sprites), 16, 16 + len(body)) + body

out = sys.argv[1] if len(sys.argv) > 1 else '.'
with open(os.path.join(out, '!Sprites,ff9'), 'wb') as f:
    f.write(area([sprite('!strada', 34, 0x301680B5), sprite('sm!strada', 17, 0x301680B5)]))
with open(os.path.join(out, '!Sprites11,ff9'), 'wb') as f:
    f.write(area([sprite('!strada', 68, 0x302D0169), sprite('sm!strada', 34, 0x302D0169)]))
with open(os.path.join(out, 'Splash,ff9'), 'wb') as f:
    f.write(area([sprite('splash', 128, 0x301680B5)]))
