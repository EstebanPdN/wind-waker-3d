#!/usr/bin/env python3
"""Shows where the time of the game's own thread went: a profile-<name>.txt of a WW_PROFILE build with that build's ELF.

usage: profile.py ELF PROFILE [--steps N] [--top N] [--tree TEXT] [--down TEXT]

  --steps N    game steps in the measured time: times are then in ms a step, else in ms a second
  --tree TEXT  callers and callees of the functions whose name contains TEXT
  --down TEXT  everything below the first function whose name contains TEXT

A call of a function costs the profiler about 65 ns; "less hook" takes that out."""
import argparse, bisect, collections, os, pathlib, subprocess

a = argparse.ArgumentParser()
a.add_argument('elf'); a.add_argument('profile')
a.add_argument('--steps', type=float, default=0); a.add_argument('--top', type=int, default=45)
a.add_argument('--tree'); a.add_argument('--down')
a.add_argument('--depth', type=int, default=6); a.add_argument('--least', type=float, default=0.1)
o = a.parse_args()
nm = pathlib.Path(os.environ.get('DEVKITPRO', pathlib.Path.home() / 'devkitpro')) / 'devkitARM/bin/arm-none-eabi-nm'
symbols = []
for line in subprocess.run([str(nm), '-n', '-C', '--defined-only', o.elf], capture_output=True, text=True, check=True).stdout.splitlines():
    p = line.split(None, 2)
    if len(p) == 3 and p[1] in 'tTwW' and not p[2].startswith('$'): symbols.append((int(p[0], 16), p[2]))
places = [s[0] for s in symbols]


def function(pc):
    i = bisect.bisect_right(places, pc) - 1
    return symbols[i] if i >= 0 else (0, '?')


own, edges, calls, head = collections.Counter(), collections.Counter(), collections.Counter(), {}
for line in pathlib.Path(o.profile).read_text().splitlines():
    p = line.split()
    if p[0] == 'profile': head = dict(x.split('=') for x in p[1:])
    elif p[0] == 'x': own[function(int(p[1], 16))] += int(p[2])
    elif p[0] == 'e': edges[function(int(p[1], 16)) if p[1] != '0' else (0, '<thread>'), function(int(p[2], 16))] += int(p[3])
    elif p[0] == 'c': calls[function(int(p[1], 16) + 8)] += int(p[2])
seconds, samples = float(head['seconds']), int(head['samples'])
per = 1000 * seconds / samples / (o.steps or seconds)  # ms of one sample
each = o.steps or seconds
unit = 'ms a step' if o.steps else 'ms a second'
total, callers, callees = collections.Counter(), collections.defaultdict(collections.Counter), collections.defaultdict(collections.Counter)
for (up, down), n in edges.items():
    if up != down: total[down] += n
    callers[down][up] += n
    callees[up][down] += n
hook = collections.Counter()  # In samples: 45 ns of the caller, 20 ns of the function
for f, n in calls.items():
    hook[f] += n * 20e-9 * samples / seconds
    s = sum(callers[f].values())
    for up, k in callers[f].items(): hook[up] += n * 45e-9 * samples / seconds * k / s

print(f"{seconds:.2f} s, {samples} samples, {head['empty']} outside, {sum(calls.values()) / each:.0f} calls {unit[3:]}; {unit}")
print(f"{'own':>8} {'less hook':>9} {'with callees':>12} {'calls':>9}  function")
for f, n in own.most_common(o.top):
    print(f"{n * per:8.3f} {max(0, n - hook[f]) * per:9.3f} {total[f] * per:12.3f} {calls[f] / each:9.1f}  {f[1][:120]}")
print('\nwith callees')
for f, n in total.most_common(o.top): print(f"{n * per:8.3f}  own {own[f] * per:7.3f}  calls {calls[f] / each:8.1f}  {f[1][:120]}")
if o.tree:
    for f in [f for f in total if o.tree in f[1]][:8]:
        print(f"\n{f[1][:120]}: {total[f] * per:.3f}, own {own[f] * per:.3f}, {calls[f] / each:.1f} calls")
        for up, n in callers[f].most_common(10): print(f"   from {n * per:8.3f}  {up[1][:110]}")
        for down, n in callees[f].most_common(30): print(f"   into {n * per:8.3f}  {down[1][:110]}")
if o.down:
    def walk(f, share, depth, seen):
        if depth > o.depth: return
        for down, n in callees[f].most_common():
            part = n * share
            if part * per < o.least or down in seen: continue
            t = part / total[down]
            print(f"{'  ' * depth}{part * per:8.3f} (own {own[down] * t * per:6.3f}, {calls[down] * t / each:7.1f} calls)  {down[1][:100]}")
            walk(down, t, depth + 1, seen | {down})
    f = max((f for f in total if o.down in f[1]), key=lambda f: total[f])
    print(f"\nbelow {f[1][:120]}: {total[f] * per:.3f}, own {own[f] * per:.3f}")
    walk(f, 1.0, 1, {f})
