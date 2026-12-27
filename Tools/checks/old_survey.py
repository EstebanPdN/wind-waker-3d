"""Read Old 3DS panel tests from Forge receipts, without replacing New captures.

    python3 Tools/checks/old_survey.py list
    python3 Tools/checks/old_survey.py report RUN [RUN ...]
    python3 Tools/checks/old_survey.py shots RUN
"""
import argparse
import csv
import hashlib
import io
import json
import re
from collections import Counter
from pathlib import Path

from pace import OLD_RESERVE, check, check_reserve
from room_survey import COMPARE, ROOT, RUNS, ingest, unpack

PANEL = re.compile(r'^lcd: (\S*) (\d+) tab (\d+) view (\w+) zoom (\d+) floor (\d+) wallet (\d+) effect (\d+) cloth (\d+)$')
HEADER = ['index', 'stage', 'room', 'point', 'run', 'visit', 'map', 'marker_pixels', 'effect', 'scene',
          'frame', 'reference', 'scene_mae', 'full_mae', 'sky_old_black_pct', 'sky_mac_black_pct', 'fps', 'repeats', 'lost', 'logic_ms', 'builder_ms',
          'gpu_ms', 'margin_pct', 'pace_ok', 'margin_ok']


def locations():
    text = (ROOT / 'Source/port/src/places.inc').read_text()
    points = re.findall(r'R\((\d+), (\d+)\)', text)
    stages = re.findall(r'S\("(\w+)", ".*?", (\d+), (\d+), \d\)', text)
    rows = []
    for stage, first, count in stages:
        if int(first) != len(rows):
            raise ValueError('Discontinuous index')
        for a, b in points[int(first):int(first)+int(count)]:
            rows.append((stage, int(a), int(b)))
    if len(rows) != len(points) or len(set((s, r) for s, r, _ in rows)) != len(rows):
        raise ValueError('Unusable room list')
    return rows


def groups(rows, limit=24):
    if limit not in range(1, 100):
        raise ValueError('Expected 1 to 99 rooms')
    first = 0
    for i, (stage, room, _) in enumerate(rows):
        # Greatfish can start a persistent storm. Both towers need a clean
        # pre-rescue file. Start KATA_RM 3 cold after the old 2 -> 3 stall.
        alone = stage in ('M2tower', 'Mjtower') or (stage,room) in (('sea',23),('KATA_RM',3))
        # Keep the ending independent of the long route on either side.
        boundary = i and stage != rows[i-1][0] and (stage in ('sea_E','KATA_RM') or rows[i-1][0]=='sea_E')
        if i > first and (alone or boundary or i-first == limit):
            yield first, i-first
            first = i
        if alone:
            yield i, 1
            first = i + 1
    if first < len(rows):
        yield first, len(rows)-first


def verified(run):
    if not re.fullmatch('[a-f0-9]{32}', run):
        raise ValueError('Invalid run ID')
    folder = RUNS / run
    receipt = json.loads((folder/'receipt.json').read_text())
    if (receipt['run'] != run or receipt['state'] != 'passed' or
            receipt['console']['model'] not in ('3DS', '3DS XL', '2DS')):
        raise ValueError('Expected a passed Old 3DS run')
    for name in ('log.txt', 'survey.bin', 'bottom.bin'):
        if name not in receipt['files'] and name != 'log.txt' and not (folder/name).exists():
            continue
        with (folder/name).open('rb') as f:
            digest = hashlib.file_digest(f, 'sha256').hexdigest()
        if digest != receipt['files'][name]['sha256']:
            raise ValueError('Wrong digest for ' + name)
    log = (folder/'log.txt').read_text(errors='replace')
    if (not log.startswith('The Wind Waker for the Old 3DS. New 3DS: no.') or
            'Data: GZLP01,' not in log or 'Using isolated survey-pal.gci' not in log or
            'test passed: plan done' not in log or 'STOPPED:' in log or 'CRASH:' in log):
        raise ValueError('Missing physical PAL test evidence')
    return folder, log


def screen(folder, bottom):
    names = set()
    for name, raw in unpack(folder/('bottom.bin' if bottom else 'survey.bin'), 320 if bottom else 400):
        if not re.fullmatch('[a-zA-Z0-9_-]{1,47}', name) or name in names:
            raise ValueError('Invalid or repeated screenshot: ' + name)
        names.add(name)
        yield name, raw


def shots(run):
    from PIL import Image
    folder, log = verified(run)
    for bottom in (False, True):
        side = 'lower' if bottom else 'upper'
        for name, raw in screen(folder, bottom):
            path = ROOT / 'Build/shots' / f'old-{name}-{side}.png'
            with Image.open(io.BytesIO(raw)) as im:
                im.save(path)
                with Image.open(path) as result:
                    if result.tobytes() != im.tobytes():
                        raise ValueError('Unexpected image change')
            print(side, name, len(raw))
    print('\n'.join(t for t in log.splitlines() if PANEL.match(t)))


def pal_frame(stage, room, point, step, key=None):
    key = key or f"pal-{stage}_{room}@{step}"
    path = COMPARE / (key+'.png')
    receipt = path.with_suffix('.json')
    if not path.exists() or not receipt.exists():
        return None
    ref = json.loads(receipt.read_text())
    if not (ref['disc']=='GZLP01' and ref['language']=='es' and ref['aspect']=='5:3' and
            ref['iso_sha1']=='98f0a19d9a3b2ca3352621c77f47a547c97a27f1' and
            (ref['stage'],ref['room'],ref['point'])==(stage,room,point) and
            ref['captured']-ref['player_start']==ref['step']==step and
            hashlib.sha256(path.read_bytes()).hexdigest()==ref['png_sha256']):
        raise ValueError(f'Bad PAL reference record: {key}')
    return path


def compare(row, upper, lower, pal=False, key=None):
    import numpy as np
    from PIL import Image
    top = np.asarray(Image.open(io.BytesIO(upper)), dtype=np.int16)
    area = top[36:-36]
    row['scene'] = 'flat' if np.ptp(area, axis=(0, 1)).max() < 6 else 'captured'
    if row['map'] in ('local', 'room'):
        crop = np.asarray(Image.open(io.BytesIO(lower)))[68:196, 149:277]
        row['marker_pixels'] = int(((crop[:,:,0] > 166) & (crop[:,:,1] < 104) & (crop[:,:,2] < 82)).sum())
    # Compare the requested frame only. Do not silently pick the best offset.
    ref = COMPARE / 'wide' / f"{row['stage']}_{row['room']}@+0.png"
    row['reference'] = 'missing'
    if row['visit'] != 'matched' or (not key and row['frame'] != 120):
        row['reference'] = 'different location or step'
    if row['reference'] != 'missing':
        return
    if pal:
        ref = pal_frame(row['stage'],row['room'],row['point'],row['frame'],key)
    if ref and ref.exists():
        with Image.open(ref) as im:
            if im.size != (800, 480):
                raise ValueError('Reference has an unexpected resolution')
            target = np.asarray(im.convert('RGB').resize((400, 240), Image.Resampling.BOX), dtype=np.int16)
        error = np.abs(top-target)
        row['reference'] = 'Mac PAL +0' if pal else 'Mac USA +0'
        # An upper strip can contain a wall or cinematic bars. Flag for
        # inspection rather than inferring a missing sky from colour alone.
        for label, image in [('old', top), ('mac', target)]:
            strip = image[:78,85:318]
            row['sky_'+label+'_black_pct'] = round(float((strip.max(axis=2)<12).mean()*100),2)
        row['full_mae'] = round(float(error.mean()), 3)
        # Central area excludes HUD corners changed by the dual-screen layout.
        row['scene_mae'] = round(float(error[64:204, 92:316].mean()), 3)


def add_run(rows, run, pal=False):
    folder, log = verified(run)
    test = int(re.search(r'^Panel test (\d+)$', log, re.M)[1])
    first, count = divmod(test-100000, 100)
    if first < 0 or count < 1 or first+count > len(rows):
        raise ValueError('This is not a room survey')
    visits = ingest(run, 'old')
    screens, failures = check(log, model='old')
    costs, limits = check_reserve(log, OLD_RESERVE, require_presented=True)
    invalid = [s for s in failures if not s.endswith(': missed target')]
    invalid.extend(s for s in limits if ' exceeds ' not in s)
    if invalid:
        raise ValueError(invalid)
    panels = [p.groups() for line in log.splitlines() if (p := PANEL.match(line))]
    upper, lower = dict(screen(folder, False)), dict(screen(folder, True))
    names = [f"{r['stage']}_{r['room']}" for r in rows[first:first+count]]
    if not (names == list(upper) == list(lower) == [s[0] for s in screens] and len(panels) == count):
        raise ValueError('Incomplete or unordered room observations')
    for i, (name, status) in enumerate(zip(names, panels), first):
        v = visits[name]
        row = rows[i]
        expected = row['stage'], row['room'], row['point']
        if row.get('run'):
            raise ValueError('Repeated index ' + str(i))
        same = (v['start'] == v['end'] == expected and v['actual'] == expected[0] and
                v['player'] == v['room'] == expected[1] and v['steps'] == 90 and
                status[:3] == (expected[0], str(expected[1]), '1'))
        peaks = {k: (p, free) for sample, k, _, _, p, free in costs if sample == name}
        reserve = min(t[1] for t in peaks.values())
        row.update(run=run, visit='matched' if same else 'review', map=status[3], effect=int(status[7]),
                   frame=v['elapsed'], fps=v['fps'], repeats=v['repeats'], lost=v['lost'],
                   logic_ms=max(p for k, (p, _) in peaks.items() if k.startswith('game')),
                   builder_ms=peaks['build'][0], gpu_ms=peaks['gpu'][0], margin_pct=round(reserve, 3),
                   pace_ok=int(f'{name}: missed target' not in failures), margin_ok=int(reserve >= OLD_RESERVE))
        compare(row, upper[name], lower[name], pal=pal)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('mode', choices=('list', 'report', 'shots'))
    parser.add_argument('runs', nargs='*')
    parser.add_argument('--pal', action='store_true', help='Require matching native Mac PAL captures')
    parser.add_argument('--limit', type=int, default=24)
    args = parser.parse_args()
    rooms = locations()
    if args.mode == 'list':
        for start, length in groups(rooms, args.limit):
            print(100000 + start*100 + length, start, length, rooms[start], rooms[start+length-1])
        return
    if not args.runs:
        parser.error('Supply at least one run')
    if args.mode == 'shots':
        for run in args.runs:
            shots(run)
        return
    rows = [dict(index=i, stage=s, room=r, point=p, visit='pending') for i, (s,r,p) in enumerate(rooms)]
    for run in args.runs:
        add_run(rows, run, args.pal)
    with (ROOT/'Build/tmp/old-survey.csv').open('w',newline='') as f:
        w = csv.DictWriter(f, HEADER)
        w.writeheader()
        w.writerows(rows)
    for field in ('visit', 'scene', 'reference', 'map', 'pace_ok', 'margin_ok'):
        print(field, dict(Counter(row.get(field, 'pending') for row in rows)))


if __name__ == '__main__':
    main()
