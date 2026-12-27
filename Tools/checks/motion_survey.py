"""Audit paired room walks or the eight-view motion test on New 3DS.

motion_survey.py BUILD.cia RUN [RUN ...] > report.csv
A motion flag asks for visual review. A camera pan alone can change the
outer columns, so only a flash that returns within three frames is counted.
"""
import argparse
import csv
import io
import json
import math
from pathlib import Path
import re
import sys

import numpy as np
from PIL import Image

from hd_foam import digest
from old_survey import locations
from pace import check, check_reserve
from room_survey import RUNS, unpack


def clipped_edge(frame):
    """Sharp vertical seam where the 128² shadow map's inner scissor ended.

    In the rotated framebuffer the scissor covers x=273..398, y=113..238.
    Compare with adjacent columns to avoid counting ordinary texture detail.
    """
    region = frame[114:228, 270:276].astype(np.int16)
    counts = (np.abs(np.diff(region, axis=1)).max(axis=2) > 55).sum(axis=0)
    return int(counts[2] - max(counts[0], counts[1], counts[3], counts[4]))


def burst(frames):
    a, b, c = frames
    def delta(x, y):
        return np.abs(x.astype(np.int16) - y).max(axis=2)
    # Ignore the top and bottom HUD. Look for a jump in the middle
    # refresh whose neighbours agree, separately on each side.
    flash = (delta(a, c) <= 12) & (delta(a, b) >= 70) & (delta(b, c) >= 70)
    return (int(flash[65:195, :24].sum()), int(flash[65:195, -24:].sum()),
            int(np.array_equal(a, b)) + int(np.array_equal(b, c)))


def verified_frames(run, sha):
    if not re.fullmatch('[a-f0-9]{32}', run):
        raise ValueError('Expected a full run ID')
    folder = RUNS / run
    receipt = json.loads((folder / 'receipt.json').read_text())
    if (receipt['state'] != 'passed' or receipt['run'] != run or
            receipt['source_sha256'] != sha or not receipt['console']['model'].startswith('New ')):
        raise ValueError('Wrong build, device or incomplete run ' + run)
    for name in ('log.txt', 'survey.bin'):
        if digest(folder / name) != receipt['files'][name]['sha256']:
            raise ValueError('Changed file ' + name)
    log = (folder / 'log.txt').read_text(errors='replace')
    if (not log.startswith('The Wind Waker for the New 3DS. New 3DS: yes.') or
            'Using isolated survey-pal.gci' not in log or 'test passed: plan done' not in log or
            'not saved' in log or 'CRASH:' in log or 'STOPPED:' in log):
        raise ValueError('Invalid test card or incomplete run')
    case = int(re.search(r'^Panel test (\d+)$', log, re.M)[1])
    frames = {}
    for name, raw in unpack(folder / 'survey.bin', 400):
        if name in frames:
            raise ValueError('Duplicate ' + name)
        with Image.open(io.BytesIO(raw)) as image:
            frames[name] = np.asarray(image.convert('RGB'))
    return case, log, frames


def consecutive(ids):
    return bool(ids and len(ids) == 3 and ids[0] + 1 == ids[1] == ids[2] - 1)


def checked_run(run, sha):
    case, log, frames = verified_frames(run, sha)
    rows = locations()
    if case == 8611:
        places = [('sea', 11, 0), ('sea', 13, 0), ('A_mori', 0, 0), ('M_NewD2', 0, 0),
                  ('Cave10', 4, 0), ('Hyrule', 0, 0), ('Hyroom', 0, 0), ('sea', 11, 102)]
        path = [(c, i, place) for i, place in enumerate(places) for c in 'nh']
        ends, groups, steps = ('a', 'b'), ('_0', '_1', '_2'), 60
    elif 500000 <= case < 600000:
        start, count = divmod(case - 500000, 100)
        if not count or start + count > len(rows):
            raise ValueError('Invalid room range')
        path = [(c, i, rows[i]) for c in 'nh' for i in range(start, start + count)]
        ends, groups, steps = ('in', 'out'), ('',), 45
    else:
        raise ValueError('Not a paired motion test')
    plan = ''.join(f'measure {c}{i} {steps}\n' for c, i, _ in path)
    samples, errors = check(log, model='new', plan=plan)
    costs, limits = check_reserve(log, 40, require_presented=True)
    bad = [s for s in errors if not s.endswith('missed target')] + [s for s in limits if ' exceeds ' not in s]
    if bad:
        raise ValueError(bad)
    entries = {}
    current = None
    for line in log.splitlines():
        if m := re.match(r'\d+ ms: play in (\w+), room (-?\d+), point (-?\d+),', line):
            current = (m[1], int(m[2]), int(m[3]))
        elif m := re.match(r'capture (\S+):', line):
            entries[m[1]] = current
    captures = {n: (s, int(r), int(p)) for n, s, r, p in re.findall(
        r'^capture (\S+): stage (\S+) room (-?\d+) player (-?\d+)$', log, re.M)}
    positions = {n: (int(mode), tuple(map(float, xyz.split()))) for n, mode, xyz in re.findall(
        r'^position (\S+): hd ([01]) xyz (.*)$', log, re.M)}
    numbers = {n: tuple(map(int, seq.split())) for n, seq in re.findall(
        r'^burst (\S+)_a: shown (\d+ \d+ \d+)$', log, re.M)}
    ticks = {n: tuple(map(int, seq.split())) for n, seq in re.findall(
        r'^refresh (\S+)_a: (\d+ \d+ \d+)$', log, re.M)}
    sound = dict(re.findall(r'^sound (\S+): (\d+) blocks unavailable$', log, re.M))
    for (c, i, (stage, room, point)), sample in zip(path, samples, strict=True):
        name, actual, _, pictures, _, fps, repeats, lost = sample
        flags, coords = [], []
        if stage != actual:
            flags.append('stage')
        for suffix in ends:
            key = name + '_' + suffix
            frames.pop(key)
            if captures.get(key) != (stage, room, room):
                flags.append('location_' + suffix)
            if entries.get(key) != (stage, room, point):
                flags.append('spawn_' + suffix)
            mode, pos = positions[key]
            if mode != int(c == 'h'):
                raise ValueError('Wrong graphics mode in ' + key)
            if case != 8611:
                coords.append(pos)
        distance = round(math.dist(*coords), 1) if coords else ''
        if coords and distance < 1:
            flags.append('stationary')
        motion, edges = [], []
        for g in groups:
            key = name + g
            ids = numbers.get(key)
            if not consecutive(ids):
                flags.append('unverified_burst' + g)
            if not consecutive(ticks.get(key)):
                flags.append('refresh_gap' + g)
            triple = [frames.pop(key + '_' + step) for step in 'abc']
            motion.append(burst(triple))
            edges.extend(map(clipped_edge, triple))
        if max(edges) >= 40:
            flags.append('scissor')
        left, right, same = map(max, zip(*motion))
        if max(left, right) >= 24:
            flags.append('edge')
        if same:
            flags.append('duplicate')
        if lost or int(sound[name]):
            flags.append('loss')
        matched = [(kind, peak, free) for n, kind, _, _, peak, free in costs if n == name]
        yield dict(run=run, case=case, sample=name, stage=stage, room=room, point=point, mode='HD' if c == 'h' else 'normal',
                   distance=distance, left=left, right=right, seam=max(edges), identical=same, pictures=pictures,
                   fps=round(fps, 2), repeats=repeats, lost=lost, audio=int(sound[name]),
                   gpu_peak_ms=next(p for k, p, _ in matched if k == 'gpu'),
                   margin_pct=round(min(f for _, _, f in matched), 2), review=' '.join(flags))
    if frames:
        raise ValueError('Unexpected frames: ' + repr(list(frames)))


if __name__ == '__main__':
    arg = argparse.ArgumentParser(description=__doc__)
    arg.add_argument('build', type=Path)
    arg.add_argument('runs', nargs='+')
    args = arg.parse_args()
    build = digest(args.build)
    rows = [row for run in args.runs for row in checked_run(run, build)]
    if len({(r['stage'], r['room'], r['point'], r['mode']) for r in rows}) != len(rows):
        raise ValueError('Overlapping runs')
    writer = csv.DictWriter(sys.stdout, fieldnames=rows[0])
    writer.writeheader()
    writer.writerows(rows)
