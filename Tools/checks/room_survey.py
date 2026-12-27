"""Room evidence for the port. The manifest comes from the in-game terminal.

  room_survey.py list
  room_survey.py plan FIRST LAST
  room_survey.py collect RUN [RUN ...]
  room_survey.py compare
  room_survey.py extra RUN [RUN ...]  # shots from matched cameras, alternate times or the ending

Use Python with Pillow and NumPy for compare only. Original frames stay local.
Numbers are 1-based positions in the sorted list. The capture and measurement
appear together only if the player actually appeared and a BMP was received.
"""
from pathlib import Path
import argparse
import csv
import json
import re
import struct
import zlib

ROOT = Path(__file__).resolve().parents[2]
TMP = ROOT / 'Build/tmp'
COMPARE = ROOT / 'Build/compare'
RUNS = Path.home() / 'Library/Application Support/forge.test/runs'


def rooms():
    source = (ROOT / 'Source/port/src/places.inc').read_text()
    table = re.findall(r'R\((\d+), (\d+)\)', source)
    stages = re.findall(r'S\("(\w+)", ".*?", (\d+), (\d+), \d\)', source)
    rows = [(stage, int(room), int(point)) for stage, first, count in stages
            for room, point in table[int(first):int(first) + int(count)]]
    if len(rows) != len(table) or len({r[:2] for r in rows}) != len(rows) or not stages:
        raise ValueError('Inconsistent stage and room ranges')
    return sorted(rows, key=lambda r: (r[0], r[1]))


def key(r):
    return f'{r[0]}_{r[1]}'


def plan(selected):
    # Rescue sets 2D01. Starting M2tower with the post-rescue animation
    # bank makes the original request animations that are not there.
    tower = [r for r in selected if r[0] in ('M2tower','Mjtower')]
    if tower and len(selected)!=1:
        raise ValueError('Start either fortress tower on its own before the rescue event')
    lines = ['# test-card', '# packed']
    if not tower:
        lines.append('event 2D01')
    for r in selected:
        lines += ['time 12', 'stage %s %d %d' % r, 'until player', 'wait 30',
                  f'measure {key(r)} 90', f'shot {key(r)}']
    data = '\n'.join(lines + ['end', ''])
    if not selected or len(data.encode()) >= 16384:
        raise ValueError('Empty or oversized plan')
    return data


def ingest(run, model="new"):
    if not re.fullmatch('[a-f0-9]{32}', run):
        raise ValueError('Expected a forge.test run ID')
    folder = RUNS / run
    log = (folder / 'log.txt').read_text(errors='replace')
    prefix = {'new': 'The Wind Waker for the New 3DS. New 3DS: yes.',
              'old': 'The Wind Waker for the Old 3DS. New 3DS: no.'}[model]
    if not log.startswith(prefix):
        raise ValueError('Not a hardware run')
    rows = {}
    last = None
    started = None
    for line in log.splitlines():
        if match := re.search(r'play in (\w+), room (-?\d+), point (-?\d+),', line):
            last = match[1], int(match[2]), int(match[3])
        if 'the player is there' in line:
            started = last
        if match := re.match(r'screen (\w+): (\d+) new pictures in ([\d.]+) s, ([\d.]+) fps, (\d+) repeats', line):
            name = match[1]
            rows[name] = dict(run=run, shown=int(match[2]), seconds=float(match[3]), fps=float(match[4]),
                              repeats=int(match[5]), start=started, end=last)
        if match := re.match(r'measure (\w+): (\d+) steps in (\w+); pictures late (\d+), things lost (\d+),', line):
            if match[1] in rows:
                rows[match[1]].update(steps=int(match[2]), stage=match[3], lost=int(match[5]))
        if match := re.match(r'capture (\w+): stage (\w+) room (-?\d+) player (-?\d+)', line):
            if match[1] in rows:
                rows[match[1]].update(actual=match[2], room=int(match[3]), player=int(match[4]))
        if match := re.match(r'shot (\w+) at step (\d+), (\d+) since the player came: saved', line):
            if match[1] in rows:
                rows[match[1]].update(frame=int(match[2]), elapsed=int(match[3]))
    return rows


def unpack(path, width=400):
    if width not in (320, 400):
        raise ValueError("Expected a native 3DS screen")
    pitch = width * 3
    expected = pitch * 240
    if not path.is_file():
        return
    with path.open('rb') as f:
        while header := f.read(106):
            if len(header) != 106:
                print('Incomplete final capture header',path)
                return
            name, size, bmp = struct.unpack('<48sI54s', header)
            name = name.split(b'\0',1)[0].decode('ascii')
            if not 0 < size <= 300000:
                raise ValueError(f'{name}: invalid compressed length')
            data=f.read(size)
            if len(data)!=size:
                print('Incomplete final capture',name)
                return
            if bmp[:2] != b'BM' or struct.unpack_from('<ii', bmp, 18) != (width, 240):
                raise ValueError(f'{name}: wrong LCD dimensions')
            stream=zlib.decompressobj()
            pixels=bytearray(stream.decompress(data,expected+1))
            if not stream.eof or stream.unused_data or len(pixels)!=expected:
                raise ValueError(f'{name}: invalid compressed pixels')
            for y in range(0,len(pixels),pitch):
                for i in range(y+3,y+pitch):
                    pixels[i]=(pixels[i]+pixels[i-3])&255
            yield name,bmp+pixels


def collect(runs):
    for run in runs:
        readings = ingest(run)
        packed = dict(unpack(RUNS / run / 'survey.bin'))
        found = 0
        for r in rooms():
            name = key(r)
            m = readings.get(name)
            if not m or m.get('steps') != 90 or 'elapsed' not in m:
                continue
            shot = RUNS / run / (name + '.bmp')
            if name not in packed and not shot.exists():
                continue
            raw = packed[name] if name in packed else shot.read_bytes()
            if len(raw) != 288054 or raw[:2] != b'BM' or struct.unpack_from('<ii',raw,18) != (400,240):
                raise ValueError(f'{name}: invalid capture')
            if m['start'] != r or m['elapsed'] != 120 or m['end'] != r or m.get('actual',m['stage']) != r[0]:
                m['visit'] = 'verify transition'
            elif m.get('player',r[1]) != r[1] or m.get('room',r[1]) != r[1]:
                m['visit'] = 'verify room'
            else:
                m['visit'] = 'matched' if 'player' in m else 'entry only'
            (COMPARE / (name + '.bmp')).write_bytes(raw)
            (COMPARE / (name + '.json')).write_text(json.dumps(m,sort_keys=True)+'\n')
            found += 1
        print(run, 'captured', found, 'of', len(readings), 'timed intervals')


def extra(runs):
    for run in runs:
        ingest(run)  # Check the run ID and hardware marker before opening its files.
        log = (RUNS / run / 'log.txt').read_text(errors='replace')
        for name,bmp in unpack(RUNS / run / 'survey.bin'):
            if not re.fullmatch('[a-zA-Z0-9_-]+',name):
                raise ValueError('Unsafe capture name')
            ref=name.removesuffix('_fresh')
            if not (COMPARE / 'wide' / f'{ref}@+0.png').is_file():
                continue
            if not (name.endswith(('_early','_fixed','_fresh','-layer8')) or name=='ending-330' or re.search(r'_step\d+$',name)):
                raise ValueError('Refusing to overwrite an ordinary sample')
            elapsed = re.search(rf'shot {name} at step \d+, (\d+) since the player came: saved',log)
            if not elapsed:
                raise ValueError(f'{name}: missing capture log')
            requested = 45 if name.endswith('_early') else 30 if name.endswith('-layer8') else 120
            if name=='ending-330':
                requested=330
            if '_step' in name:
                requested=int(name.split('_step')[-1])
            if int(elapsed[1])!=requested:
                raise ValueError(f'{name}: wrong sample time')
            (COMPARE / f'{name}.bmp').write_bytes(bmp)
            print(name, run, requested)


def score(ours, frames):
    import numpy as np
    from PIL import Image
    with Image.open(ours) as im:
        if im.size != (400,240):
            raise ValueError(f'{ours}: wrong screen size')
        x=np.asarray(im.convert('RGB'),dtype=np.int16)
    # Cinematic black bars alone must not make a blank fade count as scenery.
    def flat(picture):
        area=picture[36:-36]
        return np.max(np.ptp(area,axis=(0,1)))<6
    result=dict(capture='flat' if flat(x) else 'saved')
    best=None
    for f in sorted(frames):
        offset=int(f.stem.split('@')[1])
        if not -6 <= offset <= 12:
            continue
        with Image.open(f) as im:
            if im.size != (800,480):
                raise ValueError(f'{f}: wrong reference dimensions {im.size}')
            y=np.asarray(im.convert('RGB').resize((400,240),Image.Resampling.BOX),dtype=np.int16)
        delta=np.abs(x-y)
        error=float(delta.mean())
        if not offset:
            result.update(exact_mae=round(error,4),reference_flat=int(flat(y)))
        if best is None or (error,abs(offset)) < best[:2]:
            best=error,abs(offset),offset,float((delta.max(axis=2)>16).mean()*100)
    if best:
        result.update(best_mae=round(best[0],4),offset=best[2],pixels_over_16_pct=round(best[3],3))
    return result


def compare():
    grouped={}
    for path in (COMPARE/'wide').glob('*@*.png'):
        grouped.setdefault(path.stem.split('@')[0],[]).append(path)
    reports = []
    for i, r in enumerate(rooms(), 1):
        name = key(r)
        ours = COMPARE / (name + '.bmp')
        evidence = COMPARE / (name + '.json')
        frames = grouped.get(name,[])
        row = dict(index=i, stage=r[0], room=r[1], point=r[2], reference=len(frames),
                   capture='missing', visit='', fps='', repeats='', lost='', exact_mae='', best_mae='',
                   offset='', pixels_over_16_pct='', reference_flat='', run='')
        reports.append(row)
        if not ours.exists() or not evidence.exists():
            continue
        m = json.loads(evidence.read_text())
        for k in ('visit','fps','repeats','lost','run'):
            row[k]=m[k]
        row.update(score(ours,frames))
    with (COMPARE/'survey.csv').open('w', newline='') as f:
        writer=csv.DictWriter(f,fieldnames=list(reports[0]))
        writer.writeheader()
        writer.writerows(reports)
    compared=[r for r in reports if r['exact_mae']!='']
    print('Locations',len(reports),'port',sum(r['capture']!='missing' for r in reports),
          'reference',sum(r['reference']>0 for r in reports),'paired',len(compared))
    for r in sorted(compared,key=lambda row: -row['best_mae'])[:8]:
        print(r['stage'],r['room'],r['visit'],r['fps'],r['exact_mae'],r['best_mae'],r['offset'])
    with (COMPARE/'follow-up.csv').open('w',newline='') as output:
        table=csv.DictWriter(output,fieldnames=['name','capture','exact_mae','best_mae','offset','pixels_over_16_pct','reference_flat'])
        table.writeheader()
        for ours in sorted(COMPARE.glob('*.bmp')):
            name=ours.stem
            if name.endswith(('_early','_fixed','_fresh','-layer8')) or '_step' in name or name=='ending-330':
                table.writerow(dict(name=name,**score(ours,grouped[name.removesuffix('_fresh')])))


if __name__ == '__main__':
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('action', choices=('list','plan','collect','compare','extra'))
    cli.add_argument('params', nargs='*')
    args=cli.parse_args()
    if args.action == 'list':
        print(''.join('%s\t%d\t%d\n' % r for r in rooms()),end='')
    elif args.action == 'plan':
        first,last=map(int,args.params)
        if not 1 <= first <= last <= len(rooms()):
            cli.error('Invalid range')
        print(plan(rooms()[first-1:last]),end='')
    elif args.action == 'collect':
        collect(args.params)
    elif args.action == 'extra':
        extra(args.params)
    else:
        compare()
