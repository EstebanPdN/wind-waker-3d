"""Reconcile PAL room archives with physical observations and load-table links.

An archive loaded by a neighbour has no independent timing until the player
enters it. Never borrow the FPS of the neighbouring room.
"""
import argparse
from collections import Counter
import csv
import re

from check_map_frame import reference
from old_survey import ROOT, locations, screen, verified
from pal_queue import audit
from room_budget import checked_log, intervals, report
from room_followup import MEASURE, expected_cases, read_csv, replay_jobs

RESIDENT = re.compile(r'^resident (\w+): (\w+) room (\d+) displayed ([01])$',re.M)


def extras(device, rooms):
    paper=reference(ROOT/'Build/convert')
    resident={}
    ending=None
    for job in read_csv('old-background-pal.csv'):
        log=checked_log(job,device)
        if not log:
            continue
        run=job['run']
        audit(job,device,paper)
        folder,_=verified(run)
        names=job['samples'].split()
        ending_run=job['case']=='8504'
        captures=['ending30','ending'] if ending_run else names
        for bottom in (False,True):
            if [n for n,_ in screen(folder,bottom)]!=captures:
                raise ValueError('Unmatched LCD captures '+run)
        if ending_run:
            if not re.search(r'play in ENDumi, room 0, point 0, layer 8\b',log):
                raise ValueError('Wrong ending layer')
            ending,=intervals(run,log,[('ending',270,-1,('ENDumi',0,0),330)],True)
            continue
        observed=list(intervals(run,log,expected_cases(job,rooms),True))
        for name,obs in zip(names,observed,strict=True):
            stage,room,_=rooms[name][1]
            if not obs['arrival']:
                raise ValueError('Changed room while checking '+name)
            records=[(int(n),int(shown)) for marker,s,n,shown in RESIDENT.findall(log)
                     if marker==name and s==stage]
            present=dict(records)
            if len(records)!=len(present) or room not in present:
                raise ValueError('Unexpected resident room list for '+name)
            for n,shown in records:
                resident[stage,n,room]=(run,shown)
    return resident,ending


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--device',required=True)
    args=parser.parse_args()
    with (ROOT/'Build/compare/disc-rooms-pal.csv').open() as f:
        assets=[r for r in csv.DictReader(f) if int(r['room_archive'])]
    base={(r['stage'],r['room']):r for r in report(MEASURE/'old-queue-pal.csv',args.device)}
    rooms={f'{r[0]}_{r[1]}':(i,r) for i,r in enumerate(locations())}
    if set(base)!={(r['stage'],int(r['room'])) for r in assets if r['category']=='terminal'}:
        raise ValueError('Room manifest differs from the port')
    resident,ending=extras(args.device,rooms)
    visuals={int(r['index']):r for r in read_csv('dolphin-state-frames.csv')}
    short={}
    latest={}
    identifiers={j['run']:j for j in replay_jobs()}
    for row in read_csv('old-room-rechecks.csv'):
        job=identifiers[row['run']]
        if job['case']!=row['case'] or job['source_sha256']!=row['source_sha256']:
            raise ValueError('Wrong recheck receipt or image')
        if row['arrival']!='True':
            continue
        key=row['stage'],int(row['room'])
        if int(row['point'])!=base[key]['point']:
            raise ValueError('Recheck changed entrance')
        if row['case']=='8502':
            if row['steps']!='30' or row['frame']!='45' or base[key]['arrival']:
                raise ValueError('Unexpected early sample')
            short[key]=row
        elif row['steps']=='90' and row['frame']=='120':
            # Only the latest comparison by manifest order. Do not select
            # the single fastest measurement or replace the reference build.
            latest[key]=row
    result=[]
    for entry in assets:
        s,n=entry['stage'],int(entry['room'])
        kind=entry['category']
        via=[int(m) for m in entry['room_table_neighbours'].split() if (s,int(m)) in base]
        obs=None
        parent=shown=run=''
        if kind=='terminal':
            obs=base[s,n]
            if not obs.get('arrival'):
                obs=short.get((s,n))
            status='Entrada verificada' if obs else 'Cambio de sala o reinicio'
        elif kind=='ending layer 8':
            obs=ending if ending and ending['arrival'] else None
            status='Epílogo verificado' if obs else 'Epílogo pendiente'
        elif kind=='debug exception':
            status='Depuración sin validar'
        elif kind=='no spawn':
            status='Sin entrada directa' if not via else 'Carga vecina sin confirmar'
            for m in via:
                if (s,n,m) in resident:
                    parent=m
                    run,shown=resident[s,n,m]
                    status='Cargada desde otra sala'
                    break
        else:
            raise ValueError(kind)
        row=obs or {}
        replay=latest.get((s,n),{})
        image=error=source=''
        if kind=='terminal' and obs:
            index=base[s,n]['index']
            if (s,n) in short:
                source='Wind-Waker-Salas-Repetidas.zip'
                image=f"8502-{obs['run'][:8]}/{index:03d}-{s}-{n}.png"
                error=obs['mae_old_dolphin']
            else:
                ref=visuals[index]
                if (ref['old_run']!=obs['run'] or ref['matches']!='1' or
                        (ref['active'],int(ref['room']),int(ref['point']))!=(s,n,obs['point'])):
                    raise ValueError('Mismatched visual checkpoint '+str(index))
                source='Wind-Waker-Capturas-desde-estados.zip'
                image=f'Comparaciones/{index:03d}-{s}-{n}.png'
                error=ref['mae_old']
        result.append([s,n,status,entry['all_points'],' '.join(map(str,via)),parent,shown,
                       row.get('steps',''),row.get('fps',''),row.get('reserve',''),row.get('status',''),
                       row.get('run',run),row.get('repeats',''),row.get('lost',''),row.get('worst',''),
                       row.get('cpu_peak',''),row.get('build_peak',''),row.get('gpu_peak',''),
                       replay.get('fps',''),replay.get('reserve',''),replay.get('status',''),
                       replay.get('run',''),replay.get('missed_audio_blocks',''),
                       entry['models_checked'],entry['collision_faces'],entry['same_models_as'],
                       source,image,error])
    if len(result)!=497 or len({tuple(x[:2]) for x in result})!=497:
        raise ValueError('Unexpected PAL archive count')
    output=MEASURE/'Cobertura-salas-PAL.csv'
    tmp=output.with_suffix('.pending')
    with tmp.open('w',newline='',encoding='utf-8-sig') as f:
        writer=csv.writer(f,lineterminator='\n')
        writer.writerow(['Escenario','Sala','Cobertura','Puntos del disco','Salas de acceso posibles',
                         'Cargada desde','Visible según motor','Pasos','FPS','Margen mínimo (%)','Resultado','Prueba',
                         'Refrescos repetidos','Dibujos perdidos','Mayor exceso relativo','CPU pico (ms)',
                         'Comandos pico (ms)','GPU pico (ms)','FPS en repetición','Margen en repetición (%)',
                         'Resultado en repetición','Prueba de repetición','Bloques de audio ausentes en repetición',
                         'Modelos del disco','Caras de colisión','Modelos compartidos con',
                         'Archivo de capturas','Comparación','Diferencia media Old y Dolphin (0 a 255)'])
        writer.writerows(result)
    tmp.replace(output)
    print(Counter(x[2] for x in result))


if __name__=='__main__':
    main()
