"""Audit the 96 pictures from the New 3DS interface isolation case (8612).

hd_interface.py BUILD.cia RUN > report.csv
Identical captures, skipped refreshes and edge outliers need visual review.
The 4:3 view has black bars so its live image starts at column 40.
"""
import argparse
import csv
from pathlib import Path
import re
import sys

import numpy as np

from hd_foam import digest
from motion_survey import burst, clipped_edge, consecutive, verified_frames


def report(build, run):
    case, log, frames = verified_frames(run, digest(build))
    if case != 8612 or len(frames) != 96:
        raise ValueError('Expected all 96 pictures of case 8612')
    displayed = {k: tuple(map(int, ids.split())) for k, ids in re.findall(
        r'^burst (\S+)_a: shown (\d+ \d+ \d+)$', log, re.M)}
    refresh = {k: tuple(map(int, ids.split())) for k, ids in re.findall(
        r'^refresh (\S+)_a: (\d+ \d+ \d+)$', log, re.M)}
    for i, (stage, room, label) in enumerate([('sea', 11, 'port'), ('M_NewD2', 0, 'cavern'), ('sea', 11, 'boat')]):
        for hd in (0, 1):
            for wide in (1, 0):
                start = 0 if wide else 40
                for hud in (1, 0):
                    suffix = f'{i}{hd}{wide}{hud}'
                    view, turn = 's' + suffix, 'r' + suffix
                    still = frames.pop(view)
                    group = [frames.pop(turn + '_' + c) for c in 'abc']
                    flags = []
                    if (f'capture {view}: stage {stage} room {room} player {room}\n' not in log or
                            f'position {view}: hd {hd} xyz ' not in log):
                        raise ValueError('Unexpected place or graphics mode ' + view)
                    if i == 2 and not re.search(rf'^visual {view}: .* boat 1 ', log, re.M):
                        flags.append('not_sailing')
                    if not wide and any(f[:, :40].any() or f[:, -40:].any() for f in [still] + group):
                        flags.append('side_bars')
                    live = [f[:, start:400-start] for f in group]
                    left, right, duplicates = burst(live)
                    ids = consecutive(displayed.get(turn))
                    ticks = consecutive(refresh.get(turn))
                    if not ids or duplicates:
                        flags.append('repeat_or_gap')
                    if turn in refresh and not ticks:
                        flags.append('refresh_gap')
                    if max(left, right) >= 24:
                        flags.append('edge')
                    seam = max(clipped_edge(f) for f in [still] + group)
                    if seam >= 40:
                        flags.append('scissor')
                    hearts = ''
                    if i == 0:
                        r, g, b = still[:40, start:start+75].astype(np.int16).transpose(2, 0, 1)
                        hearts = int(((r > 168) & (r-g > 80) & (r-b > 60)).sum())
                        if hud and hearts < 55:
                            flags.append('hearts')
                    yield dict(run=run, sample=view, scene=label, hd=hd, wide=wide, hud=hud,
                               red_pixels=hearts, seam=seam, consecutive_images=int(ids),
                               consecutive_refreshes=int(ticks) if turn in refresh else '',
                               duplicates=duplicates, left=left, right=right, review=' '.join(flags))
    if frames:
        raise ValueError('Unexpected pictures')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('build', type=Path)
    parser.add_argument('run')
    args = parser.parse_args()
    rows = list(report(args.build, args.run))
    writer = csv.DictWriter(sys.stdout, fieldnames=rows[0], lineterminator='\n')
    writer.writeheader()
    writer.writerows(rows)
