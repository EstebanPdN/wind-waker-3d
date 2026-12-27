"""Summarize measured turns in cases 8610 and 8605 from verified New 3DS receipts.

hd_shadows.py BUILD.cia RUN > rows.csv
A long discontinuity at the shadow-map boundary is a candidate for review.
Ordinary scenery can produce a vertical line too. Do not classify a picture
as correct based only on the score.
"""
import argparse
import csv
from pathlib import Path
import re
import sys

import numpy as np

from hd_foam import digest
from motion_survey import clipped_edge, verified_frames
from pace import check, check_reserve


def routes(case):
    if case == 8610:
        for i, (stage, room) in enumerate([('sea', 44), ('sea', 2), ('sea', 38), ('sea', 7), ('LinkRM', 0)]):
            for k in [0, 43, 44]:
                yield stage, room, 'HD', f'view{k}', [f'u{i}_{side:03}_{k}' for side in range(0, 360, 60)]
            for prefix, count in [('v', 16), ('w', 12)]:
                yield stage, room, 'HD', 'turn' if prefix == 'v' else 'run', [f'{prefix}{i}_{n:02}' for n in range(count)]
        for i, stage in enumerate(('LinkUG', 'Asoko', 'Hyrule')):
            yield stage, 0, 'HD', 'other', [f'x{i}_{side}' for side in 'abc']
    elif case == 8605:
        for mode in 'hn':
            for i, action in enumerate(('slow', 'fast', 'swim', 'slope'), 1):
                yield 'sea', 38 if i == 4 else 44, 'HD' if mode == 'h' else 'normal', action, [
                    f'{mode}{i}_{n:02}' for n in range(24)]
    else:
        raise ValueError('Expected 8605 or 8610')


def timing(log):
    samples, errors = check(log, model='new')
    costs, limits = check_reserve(log, 40, require_presented=True)
    bad = [s for s in errors if not s.endswith('missed target')] + [s for s in limits if ' exceeds ' not in s]
    if bad or len(samples) != 20:
        raise ValueError(f'Invalid timing evidence: {bad}, {len(samples)} intervals')
    result = {}
    for j, (name, stage, steps, _, _, rate, repeats, lost) in enumerate(samples):
        variant = (0, 43, 44, 0)[j % 4]
        if name != f'u{j // 4}_{variant}_{j}' or steps != 40:
            raise ValueError('Wrong interval ' + name)
        values = [(k, peak, margin) for label, k, _, _, peak, margin in costs if label == name]
        gpu = next(peak for k, peak, _ in values if k == 'gpu')
        result.setdefault((j // 4, variant), []).append((stage, rate, repeats, lost, gpu, min(v[-1] for v in values)))
    return result


def review(build, run):
    case, log, frames = verified_frames(run, digest(build))
    samples = timing(log) if case == 8610 else {}
    captures = {n: (s, int(r), int(p)) for n, s, r, p in re.findall(
        r'^capture (\S+): stage (\S+) room (-?\d+) player (-?\d+)$', log, re.M)}
    modes = dict(re.findall(r'^position (\S+): hd ([01]) xyz', log, re.M))
    for stage, room, mode, action, names in routes(case):
        values = []
        flags = []
        previous = None
        duplicate = 0
        for name in names:
            if captures.get(name) != (stage, room, room):
                flags.append('location_' + name)
            if modes and modes.get(name) != str(int(mode == 'HD')):
                raise ValueError('Wrong mode: ' + name)
            frame = frames.pop(name)
            values.append(clipped_edge(frame))
            if previous is not None and np.array_equal(frame, previous):
                duplicate += 1
            previous = frame
        row = dict(run=run, stage=stage, room=room, mode=mode, action=action, frames=len(names),
                   identical=duplicate, seams=sum(score >= 40 for score in values), max_seam=max(values),
                   inspect=names[values.index(max(values))], fps_min='', repeats='', lost='', gpu_peak_ms='',
                   margin_pct='', review=' '.join(flags))
        if action.startswith('view'):
            intervals = samples[(int(names[0][1]), int(action[4:]))]
            if any(s[0] != stage for s in intervals):
                raise ValueError('Timing belongs to another scene')
            row.update(fps_min=round(min(s[1] for s in intervals), 2), repeats=sum(s[2] for s in intervals),
                       lost=sum(s[3] for s in intervals), gpu_peak_ms=max(s[4] for s in intervals),
                       margin_pct=round(min(s[5] for s in intervals), 2))
        yield row
    if frames:
        raise ValueError('Extra pictures: ' + repr(list(frames)))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('build', type=Path)
    parser.add_argument('run')
    args = parser.parse_args()
    data = list(review(args.build, args.run))
    writer = csv.DictWriter(sys.stdout, fieldnames=data[0])
    writer.writeheader()
    writer.writerows(data)
