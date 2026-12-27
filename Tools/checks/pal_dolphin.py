"""Compare both ports to the owner's original PAL game at LCD scale.

Use the fixed Dolphin dump specified by the fixture, never a best match.
The ports extend the horizontal field of view. Only their central 320 pixels
overlap the PAL display. Scores prioritize manual review and cannot certify
matching animation times, story state or pixel fidelity.
"""
import argparse
import csv
import hashlib
import io
import json
import zipfile
from pathlib import Path

import numpy as np
from PIL import Image

from old_survey import ROOT, locations, pal_frame, screen, verified
from pal_situations import original_frame, situations, sheet
from pal_gallery import follow_up


def common_area():
    # Exclude screen corners occupied by the original HUD. The 3DS moves
    # the wallet and the minimap to its second screen.
    mask = np.ones((240,320),dtype=bool)
    mask[:55,:90] = False
    mask[:101,218:] = False
    mask[136:,:94] = False
    mask[177:,230:] = False
    return mask


MASK = common_area()


def pixels(image, source):
    rgb = image.convert('RGB')
    if source == 'dolphin' and rgb.size == (724,532):
        # The raw PAL framebuffer has non-square pixels.
        rgb = rgb.resize((320,240),Image.Resampling.LANCZOS)
    elif source == 'mac' and rgb.size == (800,480):
        rgb = rgb.resize((400,240),Image.Resampling.BOX).crop((40,0,360,240))
    elif source == 'old' and rgb.size == (400,240):
        rgb = rgb.crop((40,0,360,240))
    else:
        raise ValueError(f'Unexpected framebuffer {source} {rgb.size}')
    return np.asarray(rgb,dtype=np.int16)


def difference(base, target):
    error = np.abs(base[MASK] - target[MASK])
    return round(float(error.mean()),3)


def dark_strip(image):
    # Also includes ceilings and cinematic bars. A difference is a flag
    # for inspection, never a conclusion that the sky shader failed.
    strip = image[:80,90:218]
    return round(float((strip.max(axis=2)<12).mean()*100),2)


def cases():
    for i,(stage,room,point) in enumerate(locations()):
        yield f'zone-{i:03d}',f'{stage}_{room}',dict(index=i,stage=stage,room=room,point=point,frame=120)
    for (stage,room,point),(code,name,hour,step,storm) in situations():
        sword,shield={8300:('38','3b'),8301:('38','3b'),8302:('3e','3c'),8303:('ff','ff')}[code]
        yield f'{code}-{name}',name,dict(case=code,name=name,stage=stage,room=room,point=point,frame=step,
            clothes='casual' if code==8300 else 'hero', sword=sword, shield=shield,
            hour_requested=hour,forced_night=storm)


def observations():
    # Only pairs previously accepted by the receipt and scene validator.
    with (ROOT/'Documentation/measurements/pal-comparisons.csv').open() as f:
        pairs=list(csv.DictReader(f))
    result={}
    for row in pairs:
        tag = 'zone-'+row['entry'].zfill(3) if row['entry'] else Path(row['file']).stem
        if tag in result:
            raise ValueError('Repeated pairing '+tag)
        result[tag]=row
    return result


def compare_all():
    pairs=observations()
    run,raw=None,{}
    for tag,name,expected in cases():
        src=ROOT/'Build/shots'/('dolphin-'+tag+'.png')
        if not src.with_suffix('.json').exists():
            continue
        original,ticket=original_frame(expected)
        stage,room,point,step=(expected[k] for k in ('stage','room','point','frame'))
        ref=pal_frame(stage,room,point,step,None if 'index' in expected else 'pal-'+tag)
        if not ref:
            raise ValueError('Missing Mac PAL shot '+tag)
        with Image.open(ref) as image:
            mac=pixels(image,'mac')
        game=pixels(original,'dolphin')
        flat=bool(np.ptp(game[50:190,70:250],axis=(0,1)).max()<6)
        actual=ticket.get('active_stage')
        redirected=actual is not None and actual[:3]!=[stage,room,point]
        row=dict(id=tag,stage=stage,room=room,point=point,dump=ticket['frame'],
                 dolphin_source=ticket.get('method','boot'),after_visible=ticket.get('after_visible',''),
                 dolphin_scene=' '.join(map(str,actual)) if actual else '',
                 dolphin_redirected=int(redirected) if actual else '',
                 source_sha256=ticket['png_sha256'],fixture_sha256=ticket['save_sha256'],
                 step=step,old_run='',old_visit='pending',dolphin_flat=int(flat),
                 dark_dolphin_pct=dark_strip(game),dark_mac_pct=dark_strip(mac),dark_old_pct='',
                 mae_dolphin_mac='' if flat or redirected else difference(game,mac),mae_dolphin_old='',mae_mac_old='')
        pair=pairs.get(tag)
        if pair:
            if (pair['dolphin_sha256']!=ticket['png_sha256'] or
                    pair['mac_exe']!=json.loads(ref.with_suffix('.json').read_text())['exe_sha256'] or
                    (pair['stage'],int(pair['room']),int(pair['point']))!=(stage,room,point)):
                raise ValueError('Stale or mismatched comparison '+tag)
            row.update(old_run=pair['run'],old_visit=pair['visit'])
            if pair['visit']=='matched' and int(pair['old_frame'])==step and not flat and not redirected:
                if run!=pair['run']:
                    run=pair['run']
                    folder,_=verified(run)
                    raw=dict(screen(folder,False))
                with Image.open(io.BytesIO(raw[name])) as image:
                    old=pixels(image,'old')
                row.update(dark_old_pct=dark_strip(old),mae_dolphin_old=difference(game,old),
                           mae_mac_old=difference(mac,old))
        yield row,src


def early_frames(archive,folder,run):
    """Keep fixed early checkpoints for exits and restarts, separate from timed shots."""
    rows=[dict(index=i,stage=s,room=r,point=p) for i,(s,r,p) in enumerate(locations())]
    count=0
    for row,top,bottom in follow_up(run,rows):
        i=row['index']
        base=ROOT/'Build/shots'/f'dolphin-zone-{i:03d}.json'
        if not base.is_file():
            continue
        record=json.loads(base.read_text())
        ref=pal_frame(row['stage'],row['room'],row['point'],45)
        if not ref:
            raise ValueError('Missing early Mac frame')
        restored=record.get('method')=='savestate'
        for tick in ((25,45) if restored else (865,895)):
            fmt='state-' if restored else ''
            path=folder/f'candidate-zone-{i:03d}-{fmt}{tick}.png'
            if not path.with_suffix('.json').exists():
                continue
            info=json.loads(path.with_suffix('.json').read_text())
            blob=path.read_bytes()
            if ((info['after_visible'] if restored else info['frame'])!=tick or info['id']!=i or
                    any(info[k]!=record[k] for k in ('stage','room','point','save_sha256','disc')) or
                    hashlib.sha256(blob).hexdigest()!=info['png_sha256']):
                raise ValueError('Invalid early Dolphin capture: '+path.name)
            with (Image.open(ref) as mac,Image.open(io.BytesIO(top)) as up,
                  Image.open(io.BytesIO(bottom)) as low,Image.open(io.BytesIO(blob)) as original):
                label=f"{i+1:03d}   /   {row['stage']}   /   Sala {row['room']}   /   Entrada {row['point']}"
                origin='la primera imagen visible' if restored else 'el arranque'
                note=f'Dolphin, toma {tick} desde {origin}    ·    Mac y Old, paso 45 desde la entrada    ·    Transición sin medición de FPS'
                board=sheet(mac.convert('RGB'),up,low,label,note,original.convert('RGB'))
            prefix=f'Transiciones/{i:03d}-{tick}'
            archive.writestr(prefix+'-Dolphin.png',blob)
            archive.writestr(prefix+'-comparacion.png',board)
            archive.writestr(prefix+'.json',json.dumps(info,sort_keys=True))
            count+=1
    return count


def export(early=None,run=None):
    shots=list(compare_all())
    if not shots:
        raise ValueError('No original frames')
    rows=[r for r,_ in shots]
    text=io.StringIO()
    writer=csv.DictWriter(text,fieldnames=list(rows[0]),lineterminator='\n')
    writer.writeheader()
    writer.writerows(rows)
    data=text.getvalue()
    index='dolphin-pal.csv'
    out=ROOT/'Build/tmp/Wind-Waker-Dolphin-PAL.zip'
    extra=0
    with zipfile.ZipFile(out,'w') as z:
        z.writestr(index,data)
        for row,src in shots:
            prefix='Zonas' if row['id'].startswith('zone-') else 'Situaciones'
            path=f"{prefix}/{row['id']}-{row['stage']}-{row['room']}.png"
            raw=src.read_bytes()
            if hashlib.sha256(raw).hexdigest()!=row['source_sha256']:
                raise ValueError('Dolphin image changed during export')
            z.writestr(path,raw)
        if early:
            extra=early_frames(z,early,run)
    with zipfile.ZipFile(out) as z:
        if len(z.namelist())!=len(shots)+1+3*extra or z.testzip():
            raise ValueError('Bad archive')
    out.replace(ROOT/'Documentation/pictures'/out.name)
    tmp=ROOT/'Build/tmp'/index
    tmp.write_text(data)
    tmp.replace(ROOT/'Documentation/measurements'/index)
    print('Dolphin',len(rows),'zones',sum(r['id'].startswith('zone-') for r in rows),
          'three systems scored',sum(r['mae_dolphin_old']!='' for r in rows),
          'flat',sum(r['dolphin_flat'] for r in rows),'earlier checkpoints',extra,flush=True)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--early',type=Path)
    parser.add_argument('--run',help='Old 3DS case 8304 receipt')
    args=parser.parse_args()
    if bool(args.run)!=bool(args.early):
        parser.error('Supply both --early and --run')
    export(args.early,args.run)
