#!/usr/bin/env python3
"""riscos-webkit: read a profile written by riscos-unixlib-web (W27,
*Set UnixLib$Profile <prefix> before starting Strada).

  prof.py SYMS PROFILE [N]

SYMS is `nm -n` of the program the profile came from (for a split build,
one of work/.../split/MiniBrowser-0x40000000; build/out/Strada-<n>.syms is
kept for each build packaged). Prints the N heaviest functions (pc), and
for each the heaviest call chains (lr, then likely return addresses from the stack), in centiseconds and percent.

Copyright (c) 2026 Andrew Youll. BSD-2-Clause."""
import bisect, collections, subprocess, sys

syms = []
for line in open(sys.argv[1]):
    p = line.split()
    if len(p) == 3 and p[1] in 'tTwW':
        syms.append((int(p[0], 16) & ~1, p[2]))
syms.sort()
addrs = [a for a, _ in syms]
names = dict((n, a) for a, n in syms)

lines = open(sys.argv[2]).read().split('\n')
ref = int(lines[0].split()[1], 16)
delta = ref - names['__pthread_context_switch']
print(lines[1], '| loaded at link address + &%X' % delta)
top = int(sys.argv[3]) if len(sys.argv) > 3 else 40

def name(a):
    v = a - delta
    i = bisect.bisect_right(addrs, v) - 1
    if i < 0 or v - syms[i][0] > 0x40000:
        return '&%08X' % a
    return syms[i][1]

by_pc = collections.Counter()
by_chain = collections.defaultdict(collections.Counter)
total = 0
for l in lines[2:]:
    p = l.split()
    if len(p) < 4:
        continue
    pc, lr, w = int(p[0], 16), int(p[1], 16), int(p[2])
    ups = [int(x, 16) for x in p[4:7] if int(x, 16)]
    f = name(pc)
    by_pc[f] += w
    chain = []
    for a in [lr] + ups:
        n = name(a)
        if not n.startswith('&') and n != f and n not in chain:
            chain.append(n)
    by_chain[f][' < '.join(chain[:3]) or '?'] += w
    total += w

def demangle(n):
    try:
        out = subprocess.run(['c++filt'] + n.split(' < '), capture_output=True, text=True).stdout.split('\n')
        return ' < '.join(x[:70] for x in out if x)
    except OSError:
        return n

for f, w in by_pc.most_common(top):
    print('%7d cs %5.1f%%  %s' % (w, 100.0 * w / total, demangle(f)))
    for g, w2 in by_chain[f].most_common(4):
        if w2 * 12 >= w:
            print('          %7d  < %s' % (w2, demangle(g)))
