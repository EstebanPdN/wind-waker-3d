#!/usr/bin/env python3
"""Where the time between the GPU's jobs goes: the "gpu trace" lines in the log of a WW_GPU_TRACE build.

usage: gpu_trace.py LOG [ROOM]

Each picture: how long its jobs ran by kind, how often each ran, and how the interrupts lie within a period. When the
system's module that hands them on (GSP, core 1) only gets its turn at fixed times, they gather in a part of the period."""
import collections, re, sys

room, rooms, now = None, {}, []
for line in open(sys.argv[1], errors='replace'):
    if m := re.match(r'(?:pace|screen) (\S+?):? ', line): room = m[1]
    if line.startswith('gpu trace:') and (found := re.findall(r' ([svig])(\d+)@(\d+)', line)):
        if int(found[0][2]) < 60000 and now and now[-1][2] > 100000: now = []
        now += [(w, int(n), int(t)) for w, n, t in found]
        rooms[room] = now
KINDS = 'clear', 'list', 'copy', 'transfer'
for name, events in rooms.items():
    if len(sys.argv) > 2 and name != sys.argv[2]: continue
    spent, runs, start, kind, ends, pictures = collections.Counter(), collections.Counter(), None, None, [], 0
    lengths = collections.defaultdict(list)
    for what, number, at in events:
        if what == 's': start, kind = at, number
        elif what == 'i' and start is not None:
            spent[kind] += at - start; runs[kind] += 1; lengths[kind].append(at - start); ends.append(at)
            pictures += kind == 3; start = None
    if not pictures: continue
    print(f'{name}: {pictures} pictures,', ', '.join(f'{KINDS[k]} {spent[k] / pictures / 1000:.2f} ms in {runs[k] / pictures:.1f}' for k in range(4)),
          f'; all {sum(spent.values()) / pictures / 1000:.2f} ms')
    for k in range(4):
        if v := sorted(lengths[k]): print(f'   {KINDS[k]:8} median {v[len(v) // 2]} least {v[0]} us')
    best = (0, 0, 0)
    for period in range(500, 5001):  # The share of the interrupts in the fullest fifth of the period
        bins = [0] * 20
        for t in ends: bins[t % period * 20 // period] += 1
        share, at = max((sum(bins[(i + j) % 20] for j in range(4)), i) for i in range(20))
        best = max(best, (share / len(ends), period, at))
    print(f'   {best[0]:.0%} of {len(ends)} interrupts within a fifth of a period of {best[1]} us (even: about 20 to 35 %)')
