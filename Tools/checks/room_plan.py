#!/usr/bin/env python3
"""Writes a plan that visits rooms, for Azahar or a console: room_plan.py [--every N] [--from N] [--steps N] [--also 59,208] [--words "shot %s"]"""
import argparse
import pathlib
import re

ROOT = pathlib.Path(__file__).resolve().parents[2]


def rooms():
    text = (ROOT / 'Source/port/src/places.inc').read_text()
    stages, table = text.split('#define ROOMS(R)')[0], text.split('#define ROOMS(R)')[1]
    entries = []
    for line in table.splitlines()[1:]:
        entries += [(int(a), int(b)) for a, b in re.findall(r'R\((-?\d+), (-?\d+)\)', line)]
        if not line.rstrip().endswith('\\'):
            break
    out = {}
    for name, first, count in re.findall(r'S\("(\w+)", "[^"]*", (\d+), (\d+),', stages):
        for i in range(int(first), int(first) + int(count)):
            out[i] = (name, *entries[i])
    return out


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--every', type=int, default=10)
    p.add_argument('--from', dest='first', type=int, default=0)
    p.add_argument('--steps', type=int, default=64)
    p.add_argument('--also', default='')
    p.add_argument('--words', default='', help='a line after the wait; %%s is the name of the room')
    a = p.parse_args()
    all_rooms = rooms()
    chosen = sorted(set(range(a.first, len(all_rooms), a.every)) | {int(n) for n in a.also.split(',') if n})
    print('event 2D01')
    for i in chosen:
        name, room, point = all_rooms[i]
        print(f'time 12\nstage {name} {room} {point}\nuntil player\ntap 160 17\nwait {a.steps}')
        if a.words:
            print(a.words.replace('%s', f'{name}_{room}'))
    print('end')
