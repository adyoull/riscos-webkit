#!/usr/bin/env python3
# Copyright (C) 2026 Andrew Youll. BSD-2-Clause: see LICENSE.
"""build/pgo-pick.py DIR: which of the training build's count files to merge.

Each task writes pgo-<pid>a and pgo-<pid>b once a minute in turn, and
pgo-<pid>x at exit (AuxiliaryProcessMain.cpp); the first training build
wrote only pgo-<pid>. A file can be cut short when WebKit ends a web task
part-way through. Streams list the same objects in the same order and a
later complete one is never shorter, so for each task the largest file
covers the most (gcov-tool merge-stream keeps the objects before a cut
and warns about the rest). Prints the chosen paths, one per line."""
import os, re, sys
d = sys.argv[1]
tasks = {}
for f in os.listdir(d):
    m = re.fullmatch(r'pgo-(\d+)[abx]?', f)
    if m:
        tasks.setdefault(m.group(1), []).append(os.path.join(d, f))
for pid, files in sorted(tasks.items()):
    print(max(files, key=os.path.getsize))
