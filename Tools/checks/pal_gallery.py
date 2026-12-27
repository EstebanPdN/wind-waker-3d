"""Package verified PAL room pictures, keeping restarts and follow-ups distinct."""
import argparse
import csv
import io
import re
import zipfile

from PIL import Image

from old_survey import ROOT, PANEL, add_run, compare, locations, pal_frame, screen, verified
from pal_situations import POSE, SHOTS, sheet, original_frame


def follow_up(run, rows):
    folder, log = verified(run)
    if not re.search(r'^Panel test 8304$', log, re.M) or re.search(r'^measure ', log, re.M):
        raise ValueError('Expected an untimed 8304 observation')
    upper, lower = dict(screen(folder, False)), dict(screen(folder, True))
    poses = {n: (s,int(r),int(p)) for n,s,r,p in POSE.findall(log)}
    steps = dict(SHOTS.findall(log))
    panels = [m.groups() for line in log.splitlines() if (m := PANEL.match(line))]
    indices = [int(i) for i in re.findall(r'^note: visual only: index (\d+),',log,re.M)]
    if len(indices)!=12 or len(set(indices))!=12 or max(indices)>=len(rows):
        raise ValueError('Unexpected early route')
    # A restart can occur earlier or later on a new build. Bind each early
    # frame to the requested index, independent of the later visit outcome.
    review = [rows[i] for i in indices]
    names = [f"{row['stage']}_{row['room']}_early" for row in review]
    if not all(list(x) == names for x in (upper,lower,poses,steps)):
        raise ValueError('Early frames do not cover the indicated locations in order')
    for row, label, panel in zip(review, names, panels, strict=True):
        stage, room, point = (row[k] for k in ('stage','room','point'))
        start = f"note: visual only: index {row['index']}, {stage} room {room} point {point}, +45"
        if start not in log or steps[label] != '45':
            raise ValueError('Missing requested early entry or offset: '+label)
        same = (poses[label] == (stage, room, room) and panel[:3] == (stage,str(room),'1'))
        early = dict(index=row['index'], stage=stage, room=room, point=point, frame=45, run=run,
                     visit='matched' if same else 'review', map=panel[3], effect=int(panel[7]))
        compare(early, upper[label], lower[label], pal=True, key=stage_key(early))
        yield early, upper[label], lower[label]


def stage_key(row):
    return f"pal-{row['stage']}_{row['room']}@{row['frame']}"


def table(entries):
    out = io.StringIO()
    writer = csv.DictWriter(out, list(dict.fromkeys(k for row in entries for k in row)))
    writer.writeheader()
    writer.writerows(entries)
    return out.getvalue()


def room_sheet(row, upper, lower, early=False, dolphin=False):
    stage, room, point = (row[k] for k in ('stage','room','point'))
    offset = 45 if early else 120
    path = pal_frame(stage,room,point,offset)
    if not path:
        raise ValueError('Missing PAL reference for '+stage_key(row))
    tag = f"{row['index']:03d}-{stage}-{room}"
    status = 'Mac y Old en la misma sala' if row['visit']=='matched' else 'Cambio de sala o reinicio'
    label = f"{status}    ·    Mac +{offset}    ·    Old +{row['frame']}"
    original = None
    if dolphin:
        original, info = original_frame(row)
        origin = 'el estado' if info.get('method')=='savestate' else 'el arranque'
        label = f"Dolphin, toma {info['frame']} desde {origin}    ·    " + label
        if 'active_stage' in info and info['active_stage'][:3]!=[stage,room,point]:
            label += '    ·    Revisar destino de Dolphin'
        row['dolphin_source']=info.get('method','boot')
        row.update(dolphin_dump=info['frame'],dolphin_sha256=info['png_sha256'],fixture_sha256=info['save_sha256'])
    if early:
        label += '    ·    Observación anterior a la transición, sin medición de FPS'
    else:
        label += f"    ·    Old {row['fps']:.2f} FPS    ·    {row['repeats']} repeticiones    ·    Margen mínimo {row['margin_pct']:.1f} %"
    with Image.open(path) as mac, Image.open(io.BytesIO(upper)) as up, Image.open(io.BytesIO(lower)) as low:
        title = f"{row['index']+1:03d}   /   {stage}   /   Sala {room}   /   Entrada {point}"
        picture = sheet(mac.convert('RGB'), up, low, title, label, original)
    return ('Paso 45/' if early else 'Recorrido/')+tag+'.png', picture


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('runs', nargs='+')
    parser.add_argument('--early')
    parser.add_argument('--dolphin',action='store_true')
    args = parser.parse_args()
    rows = [dict(index=i,stage=s,room=r,point=p,visit='pending')
            for i,(s,r,p) in enumerate(locations())]
    for run in args.runs:
        add_run(rows,run,pal=True)
    if any(r['visit']=='pending' or r['reference']=='missing' for r in rows):
        parser.error('Incomplete route or missing reference')
    review = [r for r in rows if r['visit']=='review']
    extra = list(follow_up(args.early,rows)) if args.early else []
    path = ROOT/'Documentation/pictures/Wind-Waker-PAL-Zonas.zip'
    candidate = ROOT/'Build/tmp'/path.name
    with zipfile.ZipFile(candidate, 'w') as archive:
        for run in args.runs:
            folder, _ = verified(run)
            selected = [r for r in rows if r['run']==run]
            for row,(tag,up),(bottom,low) in zip(selected,screen(folder,False),screen(folder,True),strict=True):
                if tag != bottom or tag != f"{row['stage']}_{row['room']}":
                    raise ValueError('Capture order changed')
                archive.writestr(*room_sheet(row,up,low,dolphin=args.dolphin))
        for entry in extra:
            archive.writestr(*room_sheet(*entry,early=True))
        reports = {'old-survey-pal.csv':table(rows)}
        if extra:
            reports['old-before-transition-pal.csv'] = table([e[0] for e in extra])
        for filename, data in reports.items():
            archive.writestr(filename, data)
    with zipfile.ZipFile(candidate) as archive:
        if archive.testzip() or len(archive.namelist()) != len(reports)+len(rows)+len(extra):
            raise ValueError('Archive verification failed')
    candidate.replace(path)
    for filename,data in reports.items():
        (ROOT/'Documentation/measurements'/filename).write_text(data)
    print(len(rows), 'room pairs,', len(review), 'transitions,', len(extra), 'earlier observations')


if __name__ == '__main__':
    main()
