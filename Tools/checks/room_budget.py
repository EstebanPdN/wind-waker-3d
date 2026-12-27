"""Summarize only the physical PAL room intervals, keeping each build separate.

Use the display and peak checks in pace.py. A different arrival or a restart
remains an observation of the route, not proof of performance in that room.
"""
import argparse
import csv
from collections import Counter
import json
from pathlib import Path
import re

from old_survey import ROOT, RUNS, locations, verified
from pace import OLD_RESERVE, FRAME, check, check_reserve
from room_survey import ingest

PHASE = re.compile(r'^  (game|paint|build|gpu) +mean +([\d.]+) +95% +([\d.]+) +most +[\d.]+ ms$',re.M)
SLOWEST = re.compile(r'^slowest (\w+): clear ([\d.]+) list ([\d.]+) copies ([\d.]+) transfer ([\d.]+) ms$',re.M)
STARVED = re.compile(r'^sound (\w+): (\d+) blocks unavailable$',re.M)


def classification(matched, cadence, reserve, missed_blocks=0):
    if not matched:
        return 'Revisar transición'
    if not cadence:
        return 'Pierde refrescos'
    if reserve < OLD_RESERVE:
        return 'Sin margen suficiente'
    if missed_blocks:
        return 'Interrupción de audio'
    return 'Cumple en la muestra'


def gpu_parts(sample, peak, records):
    if len(records)!=1 or records[0][0]!=sample:
        raise ValueError('Missing or mismatched GPU sample '+sample)
    values=[float(x) for x in records[0][1:]]
    if min(values)<0 or abs(sum(values)-peak) > 0.0003:
        raise ValueError('GPU phase sum differs from the displayed peak '+sample)
    return dict(zip(('clear','list','copies','transfer'),values,strict=True))


def checked_log(job, device):
    run=job['run']
    if not re.fullmatch('[0-9a-f]{32}',run) or job['console_port']!='17484':
        raise ValueError('Invalid run or console port')
    receipt=RUNS/run/'receipt.json'
    if not receipt.exists():
        return
    meta=json.loads(receipt.read_text())
    if meta['source_sha256']!=job['source_sha256'] or meta['console']['id']!=device:
        raise ValueError('Wrong device or build '+run)
    if meta['state']!='passed':
        print('Incomplete run',run,meta['state'])
        return
    _,log=verified(run)
    if not re.search(r'^Panel test '+re.escape(job['case'])+'$',log,re.M):
        raise ValueError('Unexpected test code')
    return log


def intervals(run, log, expected, breakdown=False):
    # expected carries the room index for each regular measurement. Extra
    # instrumented intervals have no index and never enter the FPS table.
    measures,problems=check(log,model='old')
    costs,flags=check_reserve(log,OLD_RESERVE,require_presented=True)
    invalid=[p for p in problems if not p.endswith(': missed target')]+[p for p in flags if ' exceeds ' not in p]
    if invalid or [(m[0],m[2]) for m in measures]!=[(e[0],e[1]) for e in expected]:
        raise ValueError((run,invalid))
    events=STARVED.findall(log)
    if events and [name for name,_ in events]!=[m[0] for m in measures]:
        raise ValueError('Incomplete or duplicate audio interval '+run)
    blocks=dict(events)
    places=ingest(run,'old')
    starts=list(FRAME.finditer(log))
    for offset,(sample,place,steps,pictures,seconds,fps,repeats,lost) in enumerate(measures):
        _,_,index,destination,elapsed=expected[offset]
        if index is None:
            continue
        stage,room,point=destination
        if re.search(r'^(?:actor|paint) '+re.escape(sample)+r':',log,re.M):
            raise ValueError('Instrumented interval '+sample)
        visit=places[sample]
        same=(visit['start']==visit['end']==destination and visit['actual']==place==stage and
              visit['room']==visit['player']==room and visit['elapsed']==elapsed)
        stop=starts[offset+1].start() if offset+1<len(starts) else len(log)
        averages={name:(float(mean),float(p95)) for name,mean,p95 in PHASE.findall(log,starts[offset].end(),stop)}
        if len(averages)!=4:
            raise ValueError('Incomplete phase record '+sample)
        peaks={name:(peak,free) for label,name,_,_,peak,free in costs if label==sample}
        cadence=f'{sample}: missed target' not in problems
        reserve=min(free for _,free in peaks.values())
        labels={'game x1':'CPU ×1','game x2':'CPU ×2','build':'Comandos','gpu':'GPU'}
        over=', '.join(labels[k] for k,(_,free) in peaks.items() if free<OLD_RESERVE)
        parts=gpu_parts(sample,peaks['gpu'][0],SLOWEST.findall(log,starts[offset].end(),stop)) if breakdown else {}
        yield dict(index=index,observed=True,arrival=same,steps=steps,frame=visit['elapsed'],**parts,
                   status=classification(same,cadence,reserve,int(blocks.get(sample,0))),cadence=int(cadence),
                   missed_audio_blocks=blocks.get(sample,''),
                   fps=round(fps,3),repeats=repeats,lost=lost,seconds=seconds,pictures=pictures,
                   reserve=round(reserve,3),over=over,worst=labels[min(peaks,key=lambda k: peaks[k][1])],
                   cpu=averages['game'][0],paint=averages['paint'][0],
                   build=averages['build'][0],gpu=averages['gpu'][0],
                   cpu_peak=max(p for k,(p,_) in peaks.items() if k.startswith('game')),
                   build_peak=peaks['build'][0],gpu_peak=peaks['gpu'][0],
                   end_stage=visit['actual'],end_room=visit['room'],run=run)


def read_job(job, device, rooms):
    first,count=divmod(int(job['case'])-100000,100)
    if not 0<=first<first+count<=len(rooms):
        raise ValueError('Invalid range')
    log=checked_log(job,device)
    if not log:
        return
    expected=[(f'{rooms[i][0]}_{rooms[i][1]}',90,i,rooms[i],120) for i in range(first,first+count)]
    yield from intervals(job['run'],log,expected,breakdown=bool(SLOWEST.search(log)))


def report(manifest,device):
    rooms=locations()
    with manifest.open() as f:
        jobs=[j for j in csv.DictReader(f) if j['kind'] in ('zones','early-timed')]
    if len({j['source_sha256'] for j in jobs})!=1:
        raise ValueError('One build per comparison')
    source=(ROOT/'Source/port/src/places.inc').read_text()
    stages=dict(re.findall(r'S\("(\w+)", "([^"]+)"',source))
    islands=['Great Sea']+re.findall(r'I\("([^"]+)"\)',source)
    rows=[dict(index=i,stage=stage,room=room,point=point,
               location=islands[room] if stage=='sea' else stages[stage],status='Pendiente')
          for i,(stage,room,point) in enumerate(rooms)]
    for job in jobs:
        if job['kind']!='zones':
            continue
        for obs in read_job(job,device,rooms):
            row=rows[obs['index']]
            if row.get('observed'):
                raise ValueError('Duplicate room')
            row.update(obs)
    # Only the additional route uses the short interval. Preserve any
    # matched 90-step measurement even if both visits reached the room.
    for job in jobs:
        if job['kind']!='early-timed':
            continue
        log=checked_log(job,device)
        if not log:
            continue
        if job['case']!='8513':
            raise ValueError('Unexpected early interval plan')
        wanted=[int(i) for i in job['indices'].split()]
        if len(set(wanted))!=len(wanted) or any(i<0 or i>=len(rooms) for i in wanted):
            raise ValueError('Incorrect list of early samples')
        expected=[(f'{rooms[i][0]}_{rooms[i][1]}',30,i,rooms[i],45) for i in wanted]
        for obs in intervals(job['run'],log,expected,breakdown=True):
            row=rows[obs['index']]
            if obs['arrival'] and not row.get('arrival'):
                row.update(obs)
    return sorted(rows,key=lambda row:(not row.get('observed'),row.get('fps',0),row['index']))


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--device',required=True)
    parser.add_argument('--manifest',type=Path,default=ROOT/'Documentation/measurements/old-queue-pal.csv')
    parser.add_argument('--out',type=Path,default=ROOT/'Documentation/measurements/Salas-Old-3DS.csv')
    args=parser.parse_args()
    rows=report(args.manifest,args.device)
    columns=dict(index='Índice',stage='Escenario',room='Sala',point='Entrada',location='Lugar',
                 status='Resultado',steps='Pasos',frame='Paso de captura',fps='FPS',cadence='Sin pérdidas',repeats='Refrescos repetidos',
                 lost='Dibujos perdidos',reserve='Margen mínimo (%)',over=f'Fuera del margen del {OLD_RESERVE} %',
                 worst='Mayor exceso relativo',cpu='CPU media (ms)',paint='Dibujo dentro de CPU (ms)',
                 build='Comandos media (ms)',gpu='GPU media (ms)',cpu_peak='CPU pico (ms)',
                 build_peak='Comandos pico (ms)',gpu_peak='GPU pico (ms)',seconds='Segundos',
                 pictures='Fotogramas nuevos',end_stage='Escenario final',end_room='Sala final',run='Prueba')
    if any(r.get('missed_audio_blocks','')!='' for r in rows):
        columns.update(missed_audio_blocks='Bloques de audio ausentes',
                       clear='Borrado en pico GPU (ms)',list='Listas en pico GPU (ms)',
                       copies='Copias en pico GPU (ms)',transfer='Transferencia en pico GPU (ms)')
    tmp=args.out.with_suffix('.pending')
    with tmp.open('w',newline='',encoding='utf-8-sig') as f:
        writer=csv.writer(f,lineterminator='\n')
        writer.writerow(columns.values())
        writer.writerows([row.get(k,'') for k in columns] for row in rows)
    tmp.replace(args.out)
    actual=[r for r in rows if r.get('observed')]
    print('Measured',len(actual),'of',len(rows),'misses',sum(not r['cadence'] for r in actual),
          'below 30',sum(r['fps']<30 for r in actual))
    print(Counter(r['status'] for r in rows))
    print('Most over budget',Counter(r['worst'] for r in actual))


if __name__=='__main__':
    main()
