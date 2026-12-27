"""Check the foam around the pier posts in a New 3DS case 8604 receipt.

Usage: hd_foam.py RUN BUILD.cia
The two modes sample different phases of the animation. Compare the area
of bright pixels in the same small windows, not identical pixel locations.
"""
import argparse
import hashlib
import io
import json
from pathlib import Path
import re

import numpy as np
from PIL import Image

from room_survey import RUNS, unpack


# Only water and the post, away from the HUD and the player's ripples.
WINDOWS = {
    120: [(76, 47, 162, 85)],
    180: [(105, 43, 176, 76), (216, 43, 291, 76)],
    240: [(235, 48, 312, 84)],
}


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def read(run, build):
    if not re.fullmatch('[a-f0-9]{32}', run):
        raise ValueError('Expected a full forge.test receipt ID')
    folder = RUNS / run
    receipt = json.loads((folder / 'receipt.json').read_text())
    if (receipt['run'] != run or receipt['state'] != 'passed' or
            not receipt['console']['model'].startswith('New ') or
            receipt['source_sha256'] != digest(build)):
        raise ValueError('Unfinished test, wrong console or different build')
    for name in ('log.txt', 'survey.bin'):
        if digest(folder / name) != receipt['files'][name]['sha256']:
            raise ValueError('Changed test output: ' + name)
    log = (folder / 'log.txt').read_text(errors='replace')
    if 'Panel test 8604\n' not in log or 'test passed: plan done' not in log:
        raise ValueError('Expected completed pier test')
    frames = {}
    for name, raw in unpack(folder / 'survey.bin', 400):
        if name in frames or f'capture {name}: stage sea room 44 player 44\n' not in log:
            raise ValueError('Repeated or misplaced capture: ' + name)
        image = raw if isinstance(raw, Image.Image) else Image.open(io.BytesIO(raw))
        frames[name] = np.asarray(image.convert('RGB'))
    expected = {f'{mode}_{view}{angle}' for angle in range(0, 360, 60)
                for mode in 'nh' for view in ('low', 'swim')}
    if frames.keys() != expected or any(f.shape != (240, 400, 3) for f in frames.values()):
        raise ValueError('Expected all 24 frames at native resolution')
    return frames


def check(frames):
    ok = True
    for angle, windows in WINDOWS.items():
        for x, y, right, bottom in windows:
            counts = []
            for mode in 'nh':
                box = frames[f'{mode}_swim{angle}'][y:bottom, x:right]
                counts.append(int((box.min(axis=2) >= 185).sum()))
            normal, hd = counts
            # At least 100 bright pixels in each mode. Allow for animation
            # and the difference between the two noon palettes.
            good = normal >= 100 and hd >= 100 and 0.35 * normal <= hd <= 2 * normal
            print(f'{angle}° x={x}: normal {normal}, HD {hd}', 'OK' if good else 'FAIL')
            ok &= good
    return ok


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('run')
    parser.add_argument('build', type=Path)
    args = parser.parse_args()
    raise SystemExit(0 if check(read(args.run, args.build)) else 1)
