"""Check physical room replays against the PAL survey, native Mac and Dolphin.

Replays have their own manifest and build hashes. Scene order can differ from
the original survey. Retain both readings, and keep the shorter pre-exit
measurements and the timing-instrumented intervals out of the 90-step deltas.
"""
import argparse
import csv
import io
import re
import zipfile

from PIL import Image

from check_map_frame import check as border, reference
from old_survey import ROOT, PANEL, locations, pal_frame, screen, verified
from pace import SCREEN
from pal_dolphin import difference, pixels
from pal_gallery import table
from pal_situations import checkpoint_digest, sheet
from room_budget import STARVED, checked_log, intervals, report

MEASURE = ROOT/'Documentation/measurements'
AUDIO = re.compile(r'^audio (\w+): ([\d.]+) ms per step, (including|parallel|shared) ([\d.]+) mixing, ([\d.]+) groups$',re.M)
ROUTING = re.compile(r'^routing (\w+): (\d+) of (\d+) groups on core 1$',re.M)
PROFILE_CASES = (8500,8506,8507,8508)
PART = re.compile(r'^(paint|actor) (\w+): (.+?) ([\d.]+) ms per step(?:, ([\d.]+) calls)?$',re.M)


def read_csv(name):
    with (MEASURE/name).open(encoding='utf-8-sig') as f:
        return list(csv.DictReader(f))


def replay_jobs():
    jobs=read_csv('old-rechecks-pal.csv')
    jobs.extend(j for j in read_csv('old-background-pal.csv') if j['case']=='8505')
    if len({j['run'] for j in jobs})!=len(jobs) or len({j['order'] for j in jobs})!=len(jobs):
        raise ValueError('Duplicate recheck record')
    return sorted(jobs,key=lambda j:int(j['order']))


def original(row, early):
    i=row['index']
    if early:
        record=next(r for r in read_csv('dolphin-early-states.csv') if int(r['index'])==i)
        path=ROOT/'Build/shots'/f'dolphin-zone-{i:03d}-early.png'
        state=ROOT/'Build/compare'/f'GZLP01-{i:03d}-early.sav'
        prefix='current_'
    else:
        record=read_csv('dolphin-states-pal.csv')[i]
        state=ROOT/'Build/compare'/f'GZLP01-{i:03d}.sav'
        path=ROOT/record['picture']
        if path not in (state.with_suffix('.png'),ROOT/'Build/shots'/f'dolphin-zone-{i:03d}.png'):
            raise ValueError('Unexpected PAL frame path')
        prefix='active_'
    for key in ('stage','room','point'):
        if record[key]!=str(row[key]) or record[prefix+key]!=record[key]:
            raise ValueError('Dolphin destination differs at '+str(i))
    if checkpoint_digest(path)!=record['png_sha256'] or checkpoint_digest(state)!=record['sha256']:
        raise ValueError('Wrong PAL state or frame at '+str(i))
    with Image.open(path) as f:
        return f.convert('RGB')


def expected_cases(job, rooms):
    code=int(job['case'])
    names=job['samples'].split()
    if not names or len(set(names))!=len(names):
        raise ValueError('Invalid sample list')
    early=code==8502
    if code not in (*PROFILE_CASES,8501,8502,8503,8505,8509,8510,8511,8512):
        raise ValueError('Unknown room replay')
    expected=[]
    for name in names:
        index,destination=rooms[name]
        expected.append((name,30 if early else 90,index,destination,45 if early else 120))
        if code in PROFILE_CASES:
            expected.append((f'cost{index}',45,None,None,None))
    return expected


def profile(job, rooms):
    """Report asynchronous worker costs separately from inclusive scene timings."""
    _,log=verified(job['run'])
    audio={name:(float(ms),mode,float(mix),float(groups)) for name,ms,mode,mix,groups in AUDIO.findall(log)}
    routing={name:(int(n),int(total)) for name,n,total in ROUTING.findall(log)}
    blocks=dict(STARVED.findall(log))
    durations={name:float(seconds) for name,_,seconds,_,_ in SCREEN.findall(log)}
    for name,steps,index,_,_ in expected_cases(job,rooms):
        if index is not None:
            continue
        scene=locations()[int(name[4:])]
        wall=durations[name]*1000/steps
        out=dict(order=job['order'],case=job['case'],run=job['run'],stage=scene[0],room=scene[1],
                 steps=steps,ms_per_step=round(wall,3),missed_audio_blocks=blocks.get(name,''))
        if name in audio:
            ms,mode,mix,groups=audio[name]
            expected_mode={'8507':'parallel','8508':'shared'}.get(job['case'],'including')
            if (mode!=expected_mode or min(ms,mix,groups)<=0 or
                    (mode=='including' and mix>ms)):
                raise ValueError('Invalid worker timing '+name)
            if mode=='shared':
                moved,total=routing[name]
                if not 0<=moved<=total or abs(total/steps-groups)>0.0051:
                    raise ValueError('Inconsistent group routing '+name)
                out['parallel_pct']=round(100*moved/total,3)
            label={'parallel':'worker excluding mixer','including':'worker including mixer','shared':'worker including local groups'}
            yield dict(**out,kind='audio',part=label[mode],ms=ms,calls='',
                       us_per_group=round(ms*1000/groups,3))
            yield dict(**out,kind='audio',part='mixer',ms=mix,calls=groups,
                       us_per_group=round(mix*1000/groups,3))
        for kind,label,part,ms,calls in PART.findall(log):
            if label==name:
                yield dict(**out,kind=kind,part=part,ms=float(ms),calls=calls,us_per_group='')


def slow_rooms(rows):
    """Compare the same two routes. Leave missing or redirected samples empty."""
    result={}
    labels={'8501':'Inicial','8503':'Inicial','8509':'Audio','8510':'Audio',
            '8511':'Audio y vídeo','8512':'Audio y vídeo'}
    for row in rows:
        mode=labels.get(row['case'])
        if mode is None:
            continue
        if row['steps']!=90 or row['frame']!=120 or not row['arrival']:
            continue
        key=(row['stage'],row['room'],row['point'])
        entry=result.setdefault(key,{'Escenario':key[0],'Sala':key[1],'Entrada':key[2]})
        if mode+' FPS' in entry:
            raise ValueError('Repeated route sample '+str(key))
        for field,label in [('fps','FPS'),('reserve','margen (%)'),('repeats','repeticiones'),
                            ('cpu','CPU (ms)'),('build','comandos (ms)'),('gpu','GPU (ms)'),
                            ('missed_audio_blocks','bloques de audio ausentes'),
                            ('mae_old_dolphin','diferencia con Dolphin'),('run','prueba')]:
            entry[mode+' '+label]=row[field]
        if mode!='Inicial' and 'Inicial FPS' in entry:
            entry[mode+' variación de FPS']=round(row['fps']-entry['Inicial FPS'],3)
    return sorted(result.values(),key=lambda r:r.get('Inicial FPS',float('inf')))


def trial(job, device, rooms, baseline, paper):
    log=checked_log(job,device)
    if not log:
        return
    run=job['run']
    folder,_=verified(run)
    expected=expected_cases(job,rooms)
    if bool(re.search(r'^sound: (?:testing )?mixer on core 1$',log,re.M))!=(job['case']=='8507'):
        raise ValueError('Audio worker differs from plan '+run)
    if bool(re.search(r'^sound: (?:testing )?mixer between command lists$',log,re.M))!=(int(job['case'])>=8508):
        raise ValueError('Audio scheduling differs from plan '+run)
    events=STARVED.findall(log)
    blocks=dict(events)
    if (events or int(job['case'])>=8507) and [n for n,_ in events]!=[s[0] for s in expected]:
        raise ValueError('Missing audio block observations '+run)
    if ('Video uploads limited to three per picture' in log)!=(job['case'] in ('8506','8511','8512')):
        raise ValueError('Upload policy differs from plan '+run)
    diagnostics=[sample for sample,_,idx,_,_ in expected if idx is None]
    if blocks and [row[0] for row in AUDIO.findall(log)]!=diagnostics:
        raise ValueError('Missing or duplicate audio timing '+run)
    for kind in ('paint','actor'):
        seen=list(dict.fromkeys(re.findall(r'^'+kind+r' (\w+):',log,re.M)))
        if seen!=diagnostics:
            raise ValueError(f'Unexpected {kind} instrumentation in {run}: {seen}')
    measurements=list(intervals(run,log,expected,breakdown=True))
    upper,lower=(dict(screen(folder,bottom)) for bottom in (False,True))
    panels=[m.groups() for line in log.splitlines() if (m:=PANEL.match(line))]
    names=job['samples'].split()
    if names!=list(upper) or names!=list(lower):
        raise ValueError('Mismatched captures '+run)
    for name,m,panel in zip(names,measurements,panels,strict=True):
        i,destination=rooms[name]
        stage,room,point=destination
        early=m['steps']==30
        base=baseline[i]
        if m['index']!=i or not base.get('observed'):
            raise ValueError('Missing baseline for '+name)
        if panel[:3]!=(stage,str(room),'1'):
            raise ValueError('Unexpected map at '+name)
        up=Image.open(io.BytesIO(upper[name])).convert('RGB')
        low=Image.open(io.BytesIO(lower[name])).convert('RGB')
        frame_errors=''
        if panel[3] in ('room','floor','local') and panel[7]=='0':
            frame_errors=border(low,paper)
        pair=m['arrival'] and not early and base['arrival']
        mac_error=dolphin_error=''
        composite=None
        if m['arrival']:
            dolphin=original(base,early)
            with Image.open(pal_frame(*destination,m['frame'])) as mac:
                screen_pixels=pixels(up,'old')
                mac_error=difference(pixels(mac,'mac'),screen_pixels)
                dolphin_error=difference(pixels(dolphin,'dolphin'),screen_pixels)
                title=f"{stage}   /   Sala {room}   ·   Entrada {point}"
                line=(f"Dolphin desde estado    ·    Mac y Old +{m['frame']}    ·    {m['steps']} pasos"
                      f"    ·    Old {m['fps']:.2f} FPS    ·    {m['repeats']} repeticiones"
                      f"    ·    Margen mínimo {m['reserve']:.1f} %")
                composite=sheet(mac.convert('RGB'),up,low,title,line,dolphin)
        yield dict(order=job['order'],case=job['case'],source_sha256=job['source_sha256'],stage=stage,room=room,
                   point=point,**m,baseline_run=base['run'],baseline_fps=base['fps'] if pair else '',
                   delta_fps=round(m['fps']-base['fps'],3) if pair else '',
                   delta_cpu_ms=round(m['cpu']-base['cpu'],2) if pair else '',
                   map=panel[3],effect=panel[7],border_errors=frame_errors,
                   mae_old_mac=mac_error,mae_old_dolphin=dolphin_error),composite


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--device',required=True)
    args=parser.parse_args()
    rooms={f'{r[0]}_{r[1]}':(i,r) for i,r in enumerate(locations())}
    baseline={r['index']:r for r in report(MEASURE/'old-queue-pal.csv',args.device)}
    paper=reference(ROOT/'Build/convert')
    rows=[]
    profiles=[]
    path=ROOT/'Documentation/pictures/Wind-Waker-Salas-Repetidas.zip'
    tmp=path.with_suffix('.pending')
    with zipfile.ZipFile(tmp,'w') as archive:
        for job in replay_jobs():
            first=len(rows)
            for row,picture in trial(job,args.device,rooms,baseline,paper):
                rows.append(row)
                print(row['case'],row['index'],row['stage'],row['room'],row['fps'],row['delta_fps'],
                      row['reserve'],row['status'])
                if picture:
                    archive.writestr(f"{row['case']}-{row['run'][:8]}/{row['index']:03d}-{row['stage']}-{row['room']}.png",picture)
            if len(rows)>first and int(job['case']) in PROFILE_CASES:
                profiles.extend(profile(job,rooms))
        if rows:
            archive.writestr('mediciones.csv',table(rows))
        if profiles:
            archive.writestr('diagnostico.csv',table(profiles))
        comparison=slow_rooms(rows)
        if comparison:
            archive.writestr('Comparativa-17-salas.csv',table(comparison))
    if not rows:
        tmp.unlink()
        return
    tmp.replace(path)
    (MEASURE/'old-room-rechecks.csv').write_text(table(rows),encoding='utf-8-sig')
    if profiles:
        (MEASURE/'old-room-profile.csv').write_text(table(profiles),encoding='utf-8-sig')
    if comparison:
        (MEASURE/'Comparativa-17-salas.csv').write_text(table(comparison),encoding='utf-8-sig')


if __name__=='__main__':
    main()
