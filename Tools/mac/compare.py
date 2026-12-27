#!/usr/bin/env python3
"""Compare rooms of the port with the Mac reference, picture by picture.

compare.py plan  <list> <plan.txt>             write the plan for the port (one shot per room)
compare.py shoot <list> <folder>               let the reference take the same pictures (two at a time)
compare.py sheet <list> <ours> <folder> <out>  ours, reference and difference side by side, and a table

The list has one room per line: stage room point [hour]. A picture is taken so many steps after the room has its player
(STEPS), on both sides, in the shape of the 3DS's upper screen, 5:3. The reference draws 800x480, as many lines as the
original, and four of its pixels make one of 400x240; it takes the steps around the wanted one too, because animations
can stand some steps apart. The table is sorted by the mean difference of a pixel (0 to 255).
"""
import os
import pathlib
import re
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

ROOT = pathlib.Path(__file__).resolve().parents[2]
STEPS = 120
FIRST = 301  # The frame at which the reference's player usually is there


def rooms(path):
    for line in open(path):
        word = line.split()
        if word and not line.startswith('#'):
            yield word[0], int(word[1]), int(word[2]), word[3] if len(word) > 3 else '12'


def plan(path, out):
    selected = list(rooms(path))
    before_rescue = any(r[0] in ('Mjtower', 'M2tower') for r in selected)
    if before_rescue and len(selected) != 1:
        raise ValueError('Use a separate launch for each pre-rescue tower')
    with open(out, 'w') as f:
        if not before_rescue:
            f.write('event 2D01\n')
        for stage, room, point, hour in selected:
            f.write(f'time {hour}\nstage {stage} {room} {point}\nuntil player\nwait {STEPS}\nshot {stage}_{room}\n')
        f.write('end\n')


def shoot_one(room, folder, first=FIRST):
    with tempfile.TemporaryDirectory(prefix='ww-ref-') as scratch:
        return capture(room, folder, first, pathlib.Path(scratch))


def capture(room, folder, first, scratch):
    stage, number, point, hour = room
    name = f'{stage}_{number}'
    run = f'cmp-{name}'
    frames = ','.join(str(first + STEPS + d) for d in range(-6, 13))
    events = '' if stage in ('Mjtower', 'M2tower') else '2D01'
    env = dict(os.environ, SCALE='1', COS_ASPECT='5:3', COS_BOOT_TIME=hour, COS_BOOT_EVENTS=events, TIMEOUT='60',
               WW_REFERENCE_TMP=str(scratch))
    r = subprocess.run([str(ROOT / 'Tools/mac/reference.sh'), run, '--stage', f'{stage}:{number}:{point}', '--frames', str(first + STEPS + 14), '--shot', frames, '--quiet'],
                       env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    where = scratch / run
    log = (where / 'run.log').read_text(errors='replace') if (where / 'run.log').exists() else ''
    began = re.search(r'The player in .* at frame (\d+)', log)
    if not began:
        return f'{name}: no scene (exit {r.returncode})'
    want = int(began.group(1)) + STEPS
    shots = {int(p.stem.split('-')[1]): p for p in where.glob('shot-*.png')}
    if want not in shots and first == FIRST:
        return shoot_one(room, folder, int(began.group(1)))  # Now it is known when the player comes
    if not shots:
        return f'{name}: no picture (exit {r.returncode})'
    for n, p in shots.items():
        (folder / f'{name}@{n - want:+d}.png').write_bytes(p.read_bytes())
    return '' if want in shots else f'{name}: the picture of step {STEPS} is missing'


def shoot(path, folder):
    folder = pathlib.Path(folder)
    folder.mkdir(parents=True, exist_ok=True)
    selected = list(rooms(path))
    todo = [r for r in selected if not (folder / f'{r[0]}_{r[1]}@+0.png').is_file()]
    with ThreadPoolExecutor(2) as pool:
        for text in pool.map(lambda r: shoot_one(r, folder), todo):
            if text:
                print(text, flush=True)
    count = sum((folder / f'{s}_{n}@+0.png').is_file() for s, n, *_ in selected)
    print(count, 'of', len(selected), 'requested rooms have the requested frame')


def sheet(path, ours, theirs, out):
    import numpy as np
    from PIL import Image, ImageDraw
    rows = []
    for stage, number, *_ in rooms(path):
        name = f'{stage}_{number}'
        a, shots = pathlib.Path(ours) / f'{name}.bmp', sorted(pathlib.Path(theirs).glob(f'{name}@*.png'))
        if not a.exists() or not shots:
            print(name, 'missing:', 'ours' if not a.exists() else 'reference')
            continue
        x = Image.open(a).convert('RGB')
        best = None
        for shot in shots:  # The animations may stand some steps apart: the reference's picture that fits best counts
            if not -6 <= int(shot.stem.split('@')[1]) <= 12:
                continue
            y = Image.open(shot).convert('RGB').resize((400, 240), Image.BOX)
            d = np.abs(np.asarray(x, int) - np.asarray(y, int))
            if not best or d.mean() < best[0]:
                best = d.mean(), shot.stem, x, y, Image.fromarray(np.clip(d * 2, 0, 255).astype('uint8'))
        if best:
            rows.append(best)
        else:
            print(name, 'missing: reference inside the search window')
    rows.sort(key=lambda r: -r[0])
    for at in range(0, len(rows), 12):
        part = rows[at:at + 12]
        image = Image.new('RGB', (2 * 1206, 254 * ((len(part) + 1) // 2)), (40, 40, 40))
        draw = ImageDraw.Draw(image)
        for i, (score, name, *three) in enumerate(part):
            left, top = i % 2 * 1208, i // 2 * 254
            draw.text((left + 2, top + 1), f'{name}  difference {score:.1f}   (3DS port, Mac reference, difference x2)', fill=(255, 255, 0))
            for k, picture in enumerate(three):
                image.paste(picture, (left + k * 401, top + 13))
        image.save(f'{out}-{at // 12 + 1:02d}.png')
    with open(f'{out}.csv', 'w') as f:
        for score, name, *_ in rows:
            f.write(f'{name},{score:.2f}\n')
    print(len(rows), 'rooms; mean difference', round(sum(r[0] for r in rows) / max(len(rows), 1), 2))


if __name__ == '__main__':
    {'plan': plan, 'shoot': shoot, 'sheet': sheet}[sys.argv[1]](*sys.argv[2:])
