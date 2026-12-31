#!/usr/bin/env python3
# Copyright (C) 2026 Andrew Youll. BSD-2-Clause: see LICENSE.
# strip-emoji-cmap.py EMOJI_DATA IN.ttf OUT.ttf
#
# Copies a font with the code points that are emoji by default
# (Emoji_Presentation=Yes in Unicode's emoji-data.txt) taken out of its
# character map. The glyphs stay in the file, but nothing maps to them.
#
# Why: WebKit (Skia) only lets an emoji font take over from a generic family
# such as sans-serif on Cocoa (FontFamilyPlatformSpecification). Here
# "sans-serif" is DejaVu Sans, and DejaVu Sans has black-and-white glyphs for
# about 90 such characters (U+1F600-1F640 faces, the zodiac signs, U+2615 hot
# beverage...). So those were drawn in black and white while every other
# emoji came from Noto Color Emoji. Other browsers draw them in colour.
#
# DejaVu's changes to Bitstream Vera are public domain, and the Vera licence
# allows modified copies whose names don't contain "Bitstream" or "Vera".
import sys
from fontTools.ttLib import TTFont

data, src, dst = sys.argv[1:4]
emoji = set()
for line in open(data, encoding='utf-8'):
    line = line.split('#')[0].strip()
    if not line:
        continue
    cps, prop = (x.strip() for x in line.split(';'))
    if prop != 'Emoji_Presentation':
        continue
    a, _, b = cps.partition('..')
    emoji.update(range(int(a, 16), int(b or a, 16) + 1))

font = TTFont(src)
removed = set()
for table in font['cmap'].tables:
    if not table.isUnicode():
        continue
    for cp in [cp for cp in table.cmap if cp in emoji]:
        del table.cmap[cp]
        removed.add(cp)
font.save(dst)
print(f'{dst}: {len(removed)} emoji code points taken out of the character map')
