#!/usr/bin/env python3
# Copyright (C) 2026 Andrew Youll. BSD-2-Clause: see LICENSE.
"""Split image: the browser's code in one file, each task's data in another.

  mksplit.py LINK-A LINK-B [LINK-C] OUT-CODE OUT-DATA

LINK-A, -B (and -C) are the same static link made with the code at
different base addresses (build/link-split.sh): B &10000000 above A, C
anywhere a multiple of 64K away. The data is always at the same place
in the application slot. Whatever differs between them is an
address of code: this finds every such place by comparing the links (so
the linker's own veneers and GOT entries are found too), checks that it
can turn A into B (and into C) exactly, and writes

  OUT-CODE  header, the code as linked in A, the list of places in it to
            adjust when it is loaded somewhere else
  OUT-DATA  header, the initialised data, the list of places in it that
            hold addresses of code

Four kinds of place: a 32-bit address of code; an ARM MOVT; a Thumb-2
MOVT; and a 32-bit distance from the code to something in the data (the
C++ exception tables have these), which goes down as the code goes up.
The code is always loaded a multiple of 64K from where it was linked,
so the MOVW that goes with each MOVT never changes.

File formats (little-endian words), read by package/minibrowser/loader:
  Code: "STRC", version 1, build id, linked base, size of the code in
        bytes, then for each kind how many places its list has; the
        code; the four lists (addresses, ARM MOVTs, Thumb MOVTs,
        distances to data), to the end of the file.
  Data: "STRD", version 1, build id, linked base of the code, load
        address, bytes of initialised data, bytes of memory (with the
        zero-initialised data), entry point, address of .got (0: none),
        how many places the list has; the data; the list (32-bit
        addresses only), to the end of the file.
  A list: unsigned LEB128 numbers, each the distance from the previous
  place (the first from the start of the code or data).
"""
import hashlib, struct, sys

def load(path):
    d = open(path, 'rb').read()
    assert d[:4] == b'\x7fELF'
    phoff, = struct.unpack_from('<I', d, 0x1c)
    phentsize, phnum = struct.unpack_from('<HH', d, 0x2a)
    entry, = struct.unpack_from('<I', d, 0x18)
    segs = []
    for i in range(phnum):
        t, off, vaddr, paddr, filesz, memsz, flags, align = struct.unpack_from('<8I', d, phoff + i * phentsize)
        if t == 1:
            segs.append((vaddr, bytes(d[off:off + filesz]), memsz, flags))
    assert len(segs) == 2, 'expected one data and one code segment'
    segs.sort()
    data, code = segs           # the data is in the application slot, below the code
    assert not (code[3] & 2) and (data[3] & 2), 'segment flags'
    assert len(code[1]) == code[2]
    # .got, for programs holding GCCSDK -fPIC objects (they find it through &8038)
    shoff, = struct.unpack_from('<I', d, 0x20)
    shentsize, shnum, shstrndx = struct.unpack_from('<HHH', d, 0x2e)
    secs = [struct.unpack_from('<10I', d, shoff + i * shentsize) for i in range(shnum)]
    stro = secs[shstrndx][4]
    got = 0
    for s in secs:
        if d[stro + s[0]:stro + s[0] + 5] == b'.got\0':
            got = s[3]
    return dict(entry=entry, got=got, cbase=code[0], code=code[1], dbase=data[0], data=data[1], dmem=data[2])

def movt_arm(b, o):
    w, = struct.unpack_from('<I', b, o)
    return (w & 0x0ff00000) == 0x03400000, ((w >> 4) & 0xf000) | (w & 0xfff)

def movt_thumb(b, o):
    h1, h2 = struct.unpack_from('<HH', b, o)
    ok = (h1 & 0xfbf0) == 0xf2c0 and not (h2 & 0x8000)
    return ok, ((h1 & 0xf) << 12) | ((h1 >> 10 & 1) << 11) | ((h2 >> 12 & 7) << 8) | (h2 & 0xff)

def find(a, b, what):
    """Places where images a and b differ, as (words, arm movts, thumb movts).
    b was linked &10000000 above a, so each place differs in one nibble:
    the top one of an address, or the top one (imm4) of a MOVT's number."""
    import numpy
    assert len(a) == len(b)
    words, arms, thumbs, back = [], [], [], []
    n = len(a)
    diff = numpy.nonzero(numpy.frombuffer(a, dtype=numpy.uint8) != numpy.frombuffer(b, dtype=numpy.uint8))[0]
    for i in diff.tolist():
        x, y = a[i], b[i]
        if (x & 0x0f) == (y & 0x0f) and ((x >> 4) + 1) & 0xf == y >> 4 and i >= 3:
            words.append(i - 3)
        elif (x & 0x0f) == (y & 0x0f) and ((x >> 4) - 1) & 0xf == y >> 4 and i >= 3:
            back.append(i - 3)
        elif (x & 0xf0) == (y & 0xf0) == 0x40 and ((x + 1) & 0xf) == (y & 0xf) and i >= 2 and i + 1 < n and (a[i + 1] & 0x0f) == 0x03:
            arms.append(i - 2)
        elif (x & 0xf0) == (y & 0xf0) == 0xc0 and ((x + 1) & 0xf) == (y & 0xf) and i + 3 < n and a[i + 1] in (0xf2, 0xf6) and not (a[i + 3] & 0x80):
            thumbs.append(i)
        else:
            raise SystemExit('%s: unexplained difference at &%X: %s / %s' % (what, i, a[max(0, i - 4):i + 8].hex(), b[max(0, i - 4):i + 8].hex()))
    return words, arms, thumbs, back

def apply(img, places, delta):
    """What the loader does."""
    img = bytearray(img)
    words, arms, thumbs, back = places
    hi = (delta >> 16) & 0xffff
    for o in words:
        w, = struct.unpack_from('<I', img, o)
        struct.pack_into('<I', img, o, (w + delta) & 0xffffffff)
    for o in back:
        w, = struct.unpack_from('<I', img, o)
        struct.pack_into('<I', img, o, (w - delta) & 0xffffffff)
    for o in arms:
        w, = struct.unpack_from('<I', img, o)
        v = ((((w >> 4) & 0xf000) | (w & 0xfff)) + hi) & 0xffff
        struct.pack_into('<I', img, o, (w & 0xfff0f000) | ((v & 0xf000) << 4) | (v & 0xfff))
    for o in thumbs:
        h1, h2 = struct.unpack_from('<HH', img, o)
        v = ((((h1 & 0xf) << 12) | ((h1 >> 10 & 1) << 11) | ((h2 >> 12 & 7) << 8) | (h2 & 0xff)) + hi) & 0xffff
        h1 = (h1 & 0xfbf0) | (v >> 12) | ((v >> 11 & 1) << 10)
        h2 = (h2 & 0x8f00) | ((v >> 8 & 7) << 12) | (v & 0xff)
        struct.pack_into('<HH', img, o, h1, h2)
    return bytes(img)

def leb(places):
    out = bytearray()
    last = 0
    for o in places:
        v = o - last
        last = o
        while True:
            c = v & 0x7f
            v >>= 7
            out.append(c | (0x80 if v else 0))
            if not v:
                break
    return bytes(out)

def main():
    args = sys.argv[1:]
    links = [load(p) for p in args[:-2]]
    out_code, out_data = args[-2:]
    A = links[0]
    for L in links[1:]:
        assert L['dbase'] == A['dbase'] and L['dmem'] == A['dmem'] and L['got'] == A['got']
        assert (L['cbase'] - A['cbase']) & 0xffff == 0
    B = links[1]
    assert (B['cbase'] - A['cbase']) & 0xffffffff == 0x10000000, 'the second link must be &10000000 above the first'
    cplaces = find(A['code'], B['code'], 'code')
    dplaces = find(A['data'], B['data'], 'data')
    assert not dplaces[1] and not dplaces[2] and not dplaces[3], 'instructions or distances in the data?'
    for L in links[1:]:
        d = (L['cbase'] - A['cbase']) & 0xffffffff
        if apply(A['code'], cplaces, d) != L['code']:
            raise SystemExit('code: adjusting by &%X does not give the link made there' % d)
        if apply(A['data'], dplaces, d) != L['data']:
            raise SystemExit('data: adjusting by &%X does not give the link made there' % d)
        assert (L['entry'] - A['entry']) & 0xffffffff == d
    build = int.from_bytes(hashlib.sha256(A['code'] + A['data']).digest()[:4], 'little') or 1
    lists = [leb(p) for p in cplaces]
    code = A['code'] + b'\0' * (-len(A['code']) & 3)
    with open(out_code, 'wb') as f:
        f.write(b'STRC' + struct.pack('<8I', 1, build, A['cbase'], len(code), *[len(p) for p in cplaces]))
        f.write(code)
        f.write(b''.join(lists))
    dl = leb(dplaces[0])
    data = A['data'] + b'\0' * (-len(A['data']) & 3)
    with open(out_data, 'wb') as f:
        f.write(b'STRD' + struct.pack('<9I', 1, build, A['cbase'], A['dbase'], len(data), A['dmem'], A['entry'], A['got'], len(dplaces[0])))
        f.write(data)
        f.write(dl)
    print('code &%X bytes linked at &%X: %d addresses, %d ARM and %d Thumb MOVTs, %d distances to adjust (%d KB of lists)' % (
        len(code), A['cbase'], len(cplaces[0]), len(cplaces[1]), len(cplaces[2]), len(cplaces[3]), sum(map(len, lists)) >> 10))
    print('data at &%X: &%X bytes, &%X in memory; %d addresses of code; entry &%X; .got &%X; build &%08X' % (
        A['dbase'], len(data), A['dmem'], len(dplaces[0]), A['entry'], A['got'], build))
    print('checked against %d other link(s)' % (len(links) - 1))

main()
