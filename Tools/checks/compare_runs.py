#!/usr/bin/env python3
"""Two runs of forge.test side by side, room by room: means of the game step, the builder and the GPU, pictures late.

usage: compare_runs.py RUN_BEFORE RUN_NOW     the first letters of their numbers are enough"""
import pathlib, re, sys

if len(sys.argv) != 3: sys.exit(__doc__)
RUNS = pathlib.Path.home() / 'Library/Application Support/forge.test/runs'


def read(run):
    text = next(RUNS.glob(run + '*')).joinpath('log.txt').read_text(errors='replace')
    out = {}
    for part in re.split(r'^(?=(?:\S+ )?measure \S+: \d+ steps)', text, flags=re.M)[1:]:
        head = re.search(r'measure (\S+): (\d+) steps.*?late (\d+), things lost (\d+)', part)
        mean = [float(m[1]) if (m := re.search(rf'^  {k} +mean +([\d.]+)', part, re.M)) else 0 for k in ('game', 'build', 'gpu')]
        sound = re.search(r'^sound \S+: (\d+) blocks', part, re.M)
        out[head[1]] = [int(head[3]), *mean, int(head[4]), int(sound[1]) if sound else 0]
    return out


before, now = read(sys.argv[1]), read(sys.argv[2])
print(f"{'':12} {'late':>5} {'game':>6} {'build':>6} {'GPU':>6}    {'late':>5} {'game':>6} {'build':>6} {'GPU':>6}  lost  sound missed")
for room in (r for r in before if r in now):
    a, b = before[room], now[room]
    print(f"{room:12} {a[0]:5} {a[1]:6.1f} {a[2]:6.1f} {a[3]:6.1f} -> {b[0]:5} {b[1]:6.1f} {b[2]:6.1f} {b[3]:6.1f} {b[4]:5} {b[5]:5}")
