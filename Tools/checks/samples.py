#!/usr/bin/env python3
"""Shows where the time of the game's own thread went in the real build: samples-<name>.bin of a WW_SAMPLE build with that
build's ELF (Source/platforms/3ds/system/samples.cpp).

usage: samples.py ELF SAMPLES [--steps N] [--top N] [--by] [--in TEXT] [--lines TEXT] [--callers TEXT] [--all N] [--raw N]

  --steps N     game steps in the measured time: times are then in ms a step
  --by          what the process manager was doing (actor and execute or draw), each with its largest functions
  --in TEXT     only the samples in which that line holds TEXT
  --lines TEXT  the source lines of the first function whose name contains TEXT
  --callers TEXT  where the functions whose name contains TEXT were called from
  --all N       the N functions with the most time in themselves and all they call (the stack's first 80 words)
  --raw N       the first N samples as they are"""
import argparse, array, bisect, collections, os, pathlib, re, subprocess, sys

a = argparse.ArgumentParser(usage=__doc__)
a.add_argument('elf'); a.add_argument('samples')
a.add_argument('--steps', type=float, default=0); a.add_argument('--top', type=int, default=50)
a.add_argument('--by', action='store_true'); a.add_argument('--in', dest='within'); a.add_argument('--lines'); a.add_argument('--callers'); a.add_argument('--all', type=int, default=0); a.add_argument('--raw', type=int, default=0)
o = a.parse_args()
bin_ = pathlib.Path(os.environ.get('DEVKITPRO', pathlib.Path.home() / 'devkitpro')) / 'devkitARM/bin'
symbols, text = [], [0xFFFFFFFF, 0]
for line in subprocess.run([str(bin_ / 'arm-none-eabi-nm'), '-n', '-C', '--defined-only', o.elf], capture_output=True, text=True, check=True).stdout.splitlines():
    p = line.split(None, 2)
    if len(p) == 3 and p[1] in 'tTwW' and not p[2].startswith('$'): symbols.append((int(p[0], 16), p[2]))
    if len(p) == 3 and p[2] in ('__start__', '__exidx_start'): text[p[2] == '__exidx_start'] = int(p[0], 16)
places = [s[0] for s in symbols]
data = pathlib.Path(o.samples).read_bytes()
words = array.array('I'); words.frombytes(data[:len(data) & ~3])
if words[0] != 0x504D4153: sys.exit('not a file of samples')
per, count, ms = words[1], words[2], words[3]
rows = [words[4 + i * per:4 + (i + 1) * per] for i in range(count)]
is_text = lambda v: text[0] <= v < text[1] and not v & 3
if o.raw:
    for r in rows[:o.raw]: print(f'{r[0]:08x}', ' '.join(('*' if is_text(v) else '') + f'{v:x}' for v in r[1:]))
    sys.exit()
code = {}                                # Is there a call just before this address?
raw = pathlib.Path(o.elf).read_bytes()
import struct
shoff, shentsize, shnum = struct.unpack_from('<I', raw, 32)[0], *struct.unpack_from('<HH', raw, 46)
sections = [struct.unpack_from('<10I', raw, shoff + i * shentsize) for i in range(shnum)]
sections = [(s[3], s[3] + s[5], s[4]) for s in sections if s[1] == 1 and s[2] & 4]


def called(v):
    if not is_text(v): return False
    if v not in code:
        w = next((struct.unpack_from('<I', raw, f + v - 4 - lo)[0] for lo, hi, f in sections if lo <= v - 4 < hi), 0)
        code[v] = w >> 24 & 15 == 11 or w & 0x0FFFFFF0 == 0x012FFF30 # bl, blx rX
    return code[v]


def function(pc): return symbols[max(0, bisect.bisect_right(places, pc) - 1)][1]


names = []
source = pathlib.Path(__file__).resolve().parents[2] / 'Source/port/src/process_names.inc'
if source.exists(): names = re.findall(r'"([^"]*)"', source.read_text())
kinds = ['', 'create', 'execute', 'draw', 'delete']


def doing(v):
    k, n = v >> 16, v & 0xFFFF
    return f"{kinds[k] if k < len(kinds) else k} {names[n] if n < len(names) else n}" if v else 'the rest'




def chain(r): # The functions it was in, the innermost first. Words left over from earlier calls can add wrong ones.
    out = [function(r[3])]
    for v in ([r[2]] if called(r[2]) else []) + [w for w in r[5:] if called(w)]:
        f = function(v - 4)
        if f != out[-1]: out.append(f)
    return out


kept = [(r[3], doing(r[0]), chain(r)) for r in rows if is_text(r[3])]
if o.within: kept = [k for k in kept if o.within in k[1]]
one = ms / count / (o.steps or ms / 1000)
unit = 'ms a step' if o.steps else 'ms a second'
print(f"{ms / 1000:.2f} s, {count} samples, {count - len(kept) if not o.within else '?'} not in the program; {unit}")
own = collections.Counter(function(pc) for pc, *_ in kept)
if o.by:
    parts = collections.defaultdict(collections.Counter)
    for pc, d, _ in kept: parts[d][function(pc)] += 1
    for d, c in sorted(parts.items(), key=lambda p: -sum(p[1].values()))[:o.top]:
        print(f"{sum(c.values()) * one:8.3f}  {d}: " + ', '.join(f"{f.split('(')[0][-34:]} {n * one:.2f}" for f, n in c.most_common(6)))
else:
    for f, n in own.most_common(o.top): print(f"{n * one:8.3f}  {f[:130]}")
if o.lines:
    f = next(f for f, _ in own.most_common() if o.lines in f)
    where = collections.Counter(pc for pc, *_ in kept if function(pc) == f)
    lines = subprocess.run([str(bin_ / 'arm-none-eabi-addr2line'), '-e', o.elf] + [hex(p) for p in where], capture_output=True, text=True, check=True).stdout.splitlines()
    by = collections.Counter()
    for (pc, n), l in zip(where.items(), lines): by[l.split('/')[-1].split(' (')[0]] += n
    print('\n' + f)
    for l, n in by.most_common(30): print(f"{n * one:8.3f}  {l}")
if o.callers:
    by = collections.Counter(' < '.join(x.split('(')[0][-50:] for x in c[1:4]) for pc, _, c in kept if o.callers in function(pc))
    print('\ncallers of ' + o.callers)
    for f, n in by.most_common(30): print(f"{n * one:8.3f}  {f}")
if o.all:
    by = collections.Counter(f for _, _, c in kept for f in set(c))
    print('\nwith all they call')
    for f, n in by.most_common(o.all): print(f"{n * one:8.3f}  {f[:130]}")
