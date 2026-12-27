"""Join verified Old 3DS captures to the PAL Mac reference by case and elapsed step.

Outputs raw native captures, side-by-side diagnostic sheets, frame cost and lighting
metadata. Rendering differences are for review: no threshold certifies parity.
"""
import argparse
import csv
from functools import lru_cache
import hashlib
import io
import json
import re
import sys
import zipfile
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

from old_survey import ROOT, PANEL, compare, screen, verified, pal_frame
from pace import OLD_RESERVE, check, check_reserve
sys.path.insert(0,str(ROOT/'Tools/mac'))
from pal_reference import situations
from dolphin_state import state_path

VISUAL = re.compile(r'^visual (\w+): clothes (\w+) sword (\w+) shield (\w+) boat (\d+) hour (\d+) night (\d+) rain (\d+) hidden (\d+) sky (-?\d+) (-?\d+) (-?\d+)$', re.M)
POSE = re.compile(r'^capture (\w+): stage (\w+) room (-?\d+) player (-?\d+)$',re.M)
SHOTS = re.compile(r'^shot (\w+) at step \d+, (\d+) since the player came: saved$',re.M)
LABELS = {8300:'Ropa azul',8301:'Túnica verde',8302:'Túnica verde y escudo espejo',8303:'Navegación'}
SCENES = dict(dock='Muelle de Isla Initia',house='Interior de la casa',forest='Bosque',
              town='Isla Taura',sunset='Muelle a las 17:30',stars='Noche estrellada',
              dragon='Cueva del Dragón',battle='Combate',storm='Noche perpetua',
              sailing='Mar de día',dusk='Mar a las 17:30',moon='Mar de noche',foul='Tormenta en el mar')


def png(im):
    data=io.BytesIO()
    im.save(data,format='PNG',compress_level=3)
    return data.getvalue()


def sheet(mac,upper,lower,title,legend,dolphin=None):
    # Each console pixel appears once. Match the Mac's 5:3 framebuffer
    # with a 2x2 box average, exactly as in the existing room measurements.
    offset=336 if dolphin else 0
    base=Image.new('RGB',(1200+offset,388),'#f7f3e8')
    draw=ImageDraw.Draw(base)
    def font(size, bold=False):
        path=Path('/System/Library/Fonts/Supplemental')/('Arial Bold.ttf' if bold else 'Arial.ttf')
        return ImageFont.truetype(str(path),size) if path.is_file() else ImageFont.load_default()
    draw.text((24,16),title,font=font(24,True),fill='#223f3d')
    draw.text((1175+offset,23),'WIND WAKER    /    PAL    /    GZLP01',anchor='ra',font=font(13,True),fill='#47675d')
    draw.line((24,58,1175+offset,58),fill='#ccc4ae')
    panels=[(24+offset,'Mac nativo   ·   5:3',mac.resize((400,240),Image.Resampling.BOX)),
            (440+offset,'Old 3DS   ·   superior',upper),(856+offset,'Old 3DS   ·   táctil',lower)]
    if dolphin:
        # Dolphin dumps the PAL XFB before the display's pixel aspect correction.
        panels.insert(0,(24,'Dolphin   ·   GameCube 4:3',dolphin.resize((320,240),Image.Resampling.LANCZOS)))
    for x,label,im in panels:
        draw.text((x,70),label,font=font(15,True),fill='#36504c')
        base.paste(im,(x,99))
    draw.text((24,354),legend,font=font(15),fill='#3d5148')
    return png(base)


@lru_cache(maxsize=512)
def _digest(path,size,mtime):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream,'sha256').hexdigest()


def checkpoint_digest(path):
    stat=path.stat()
    return _digest(path,stat.st_size,stat.st_mtime_ns)


def original_frame(row):
    zone='index' in row
    name=f"dolphin-zone-{row['index']:03d}" if zone else f"dolphin-{row['case']}-{row['name']}"
    path=ROOT/'Build/shots'/(name+'.png')
    receipt=json.loads(path.with_suffix('.json').read_text())
    raw=path.read_bytes()
    if receipt.get('method')=='savestate':
        if (not zone or receipt['emulator']!='Dolphin 2609a' or
                receipt['frame']-receipt['visible_at']!=receipt['after_visible'] or
                receipt['base_sha256']!=checkpoint_digest(ROOT/'Build/compare/GZLP01-entradas.sav') or
                receipt['save_sha256']!=checkpoint_digest(state_path(ROOT,row['index']))):
            raise ValueError('Wrong Dolphin state: '+name)
    elif receipt.get('last_input')!=2340:
        raise ValueError('Unexpected input during replay: '+name)
    if (receipt['disc']!='GZLP01' or
        hashlib.sha256(raw).hexdigest()!=receipt['png_sha256'] or
        any(receipt[key]!=row[key] for key in ('stage','room','point')) or
        receipt['hour']!=float(row.get('hour_requested',12)) or receipt['storm']!=int(row.get('forced_night',0)) or
        receipt['hero']!=(row.get('clothes')=='hero') or
        receipt['items']!=('ffff' if zone else row['sword']+row['shield'])):
        raise ValueError('Wrong Dolphin fixture or capture: '+name)
    with Image.open(io.BytesIO(raw)) as img:
        if img.size!=(724,532):raise ValueError('Unexpected PAL dump: '+name)
        return img.convert('RGB'),receipt


def comparison(row, path, up, low):
    dolphin,record=original_frame(row)
    with Image.open(path) as mac:
        title=f"{LABELS[row['case']]}   /   {SCENES[row['name']]}"
        legend=(f"Dolphin, toma {record['frame']} desde el arranque    ·    Mac y Old, paso {row['frame']} desde la entrada"
                f"    ·    Old {row['fps']:.2f} FPS    ·    {row['repeats']} repeticiones    ·    Margen mínimo {row['margin_pct']:.1f} %")
        return sheet(mac.convert('RGB'),up,low,title,legend,dolphin)


def read(run):
    folder,log=verified(run)
    code=int(re.search(r'^Panel test (\d+)$',log,re.M)[1])
    names=[(room,case) for room,case in situations() if case[0]==code]
    upper,lower=dict(screen(folder,False)),dict(screen(folder,True))
    shots=dict(SHOTS.findall(log))
    visits={n:(s,int(r),int(p)) for n,s,r,p in POSE.findall(log)}
    states={n[0]:n[1:] for n in VISUAL.findall(log)}
    panel=[m.groups() for line in log.splitlines() if (m:=PANEL.match(line))]
    timing,errors=check(log,model='old')
    costs,limits=check_reserve(log,OLD_RESERVE,True)
    invalid=[x for x in errors if not x.endswith(': missed target')]+[x for x in limits if ' exceeds ' not in x]
    if invalid: raise ValueError(invalid)
    expected=[n[1][1] for n in names]
    if not expected or not all(list(x)==expected for x in (upper,lower,shots,states,visits)) or len(panel)!=len(expected):
        raise ValueError('Missing or unordered evidence in '+run)
    for (room,case),lcd,reading in zip(names,panel,timing,strict=True):
        stage,number,point=room
        code,name,hour,step,storm=case
        t,measured_stage,steps,shown,seconds,fps,repeats,lost=reading
        if t!=name or steps!=90:raise ValueError('Timing not aligned: '+name)
        outfit,sword,shield,boat,clock,night,rain,hidden,r,g,b=states[name]
        peaks=[free for label,_,_,_,_,free in costs if label==name]
        expected_gear={8300:('casual','38','3b'),8301:('hero','38','3b'),8302:('hero','3e','3c')}
        matched=(visits[name]==(stage,number,number) and step==int(shots[name]) and lcd[:3]==(stage,str(number),'1') and
                 (code==8303 and boat=='1' and outfit=='hero' or
                  code!=8303 and boat=='0' and expected_gear[code]==(outfit,sword,shield)) and
                 int(night)==storm and int(clock)==(0 if storm else int(float(hour))))
        row=dict(run=run,case=code,name=name,stage=stage,room=number,point=point,frame=int(shots[name]),
                 visit='matched' if matched else 'review',clothes=outfit,sword=sword,shield=shield,boat=boat,
                 hour_requested=hour,hour_game=clock,forced_night=night,rain=rain,sky_hidden=hidden,sky_rgb=f'{r}/{g}/{b}',
                 map=lcd[3],effect=lcd[7],fps=round(fps,2),repeats=repeats,lost=lost,margin_pct=round(min(peaks),2),required_pct=OLD_RESERVE,
                 passed=int(matched and min(peaks)>=OLD_RESERVE and f'{name}: missed target' not in errors))
        key=f'pal-{code}-{name}'
        compare(row,upper[name],lower[name],pal=True,key=key)
        ref=pal_frame(stage,number,point,step,key)
        if not ref:raise ValueError('Missing Mac reference '+key)
        yield row,ref,upper[name],lower[name]


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--dolphin',action='store_true',help='Require a checked original-game fixture for each scene')
    parser.add_argument('runs',nargs='+')
    args=parser.parse_args()
    photos=ROOT/'Documentation/pictures'
    dest=photos/('Wind-Waker-PAL-Tres-Sistemas.zip' if args.dolphin else 'Wind-Waker-PAL-Situaciones.zip')
    entries=[entry for run in args.runs for entry in read(run)]
    if len(set((r['case'],r['name']) for r, *_ in entries))!=len(entries):
        raise ValueError('Duplicate cases')
    rows=[r for r,*_ in entries]
    if args.dolphin:
        for row in rows:
            _,record=original_frame(row)
            row.update(dolphin_dump=record['frame'],dolphin_sha256=record['png_sha256'],
                       fixture_sha256=record['save_sha256'])
    stream=io.StringIO()
    columns=list(dict.fromkeys(k for r in rows for k in r))
    writer=csv.DictWriter(stream,columns)
    writer.writeheader()
    writer.writerows(rows)
    report=ROOT/'Documentation/measurements'/('three-systems-pal.csv' if args.dolphin else 'old-situations-pal.csv')
    report.write_text(stream.getvalue())
    with zipfile.ZipFile(dest,'w') as z:
        z.writestr('resultados.csv',stream.getvalue())
        for i,(r,path,top,bottom) in enumerate(entries,1):
            name,code=r['name'],r['case']
            tag=f'{i:02d}-{code}-{name}'
            with Image.open(path) as original, Image.open(io.BytesIO(top)) as up, Image.open(io.BytesIO(bottom)) as low:
                mac=original.convert('RGB')
                title=f"{LABELS[code]}   /   {SCENES[name]}"
                status='Revisar el estado de la escena' if r['visit']!='matched' else 'Entrada y estado comprobados'
                legend=(f"{status}    ·    Paso {r['frame']}    ·    {r['fps']:.2f} FPS    ·    {r['repeats']} repeticiones    ·    "
                        f"Margen mínimo {r['margin_pct']:.1f} %")
                if args.dolphin:
                    z.writestr('Capturas/'+tag+'-dolphin.png',(ROOT/'Build/shots'/f'dolphin-{code}-{name}.png').read_bytes())
                    plate=comparison(r,path,up,low)
                else:
                    plate=sheet(mac,up,low,title,legend)
                z.writestr('Comparaciones/'+tag+'.png',plate)
                for kind,img in [('mac',mac),('superior',up),('tactil',low)]:
                    z.writestr('Capturas/'+tag+'-'+kind+'.png',png(img))
                if name in ('dock','storm','stars','sailing','moon'):
                    prefix='pal-' if args.dolphin else ''
                    (photos/'2026-12-25'/f'{prefix}{code}-{name}.png').write_bytes(plate)
    print('Cases',len(rows),'state verified',sum(r['visit']=='matched' for r in rows),'performance pass',sum(r['passed'] for r in rows))
    for r in rows:
        print(r['case'],r['name'],r['visit'],r['clothes'],r['sword'],r['shield'],r['hour_game'],r['rain'],r['fps'],r.get('scene_mae'))


if __name__=='__main__':
    main()
