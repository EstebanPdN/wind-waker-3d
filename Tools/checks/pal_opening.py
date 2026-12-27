"""Check the private PAL startup and pause-transition captures from the Old.

Use paired raw frames and their phase logs. A rendered page from the host
does not count as a console result. Keep timing failures in a separate CSV.
"""
import argparse
import csv
import io
import re
import zipfile

import numpy as np
from PIL import Image
from check_map_frame import reference
from old_survey import ROOT, PANEL, screen, verified
from pal_gallery import table
from pal_queue import audit
from pal_situations import png


def page():
    data = (ROOT/'Build/convert/opening.dat').read_bytes()
    if len(data) != 77312:
        raise ValueError('Expected the private 320 x 240 page')
    palette = np.frombuffer(data,dtype='<u2',count=256)
    indices = np.frombuffer(data,dtype=np.uint8,offset=512).reshape(320,240)
    return palette[indices[:,::-1].T]


def words(image):
    rgb = np.asarray(image.convert('RGB'),dtype=np.uint16)
    return (rgb[:,:,0]>>3)<<11 | (rgb[:,:,1]>>2)<<5 | (rgb[:,:,2]>>3)


def pictures(run,code,archive):
    folder,log=verified(run)
    if code==8401 and '(RAM only)' not in log:
        raise ValueError('Expected a fresh in-memory save')
    panels=[m.groups() for line in log.splitlines() if (m:=PANEL.match(line))]
    upper=dict(screen(folder,False))
    expected=page()
    rows=[]
    for (name,raw),panel in zip(screen(folder,True),panels,strict=True):
        effect=int(panel[7])
        cover=code==8400 or (code==8401 and name in ('title','create','card','name','story','legend','arrival'))
        ok=cover==(panel[3]=='opening')
        with Image.open(io.BytesIO(raw)) as low:
            if cover:
                ok &= panel[2]=='0'
                if not effect:
                    ok &= bool(np.array_equal(words(low),expected))
            archive.writestr(f'{code}/{name}-bottom.png',png(low))
        if name in upper:
            with Image.open(io.BytesIO(upper[name])) as up:
                archive.writestr(f'{code}/{name}-top.png',png(up))
        elif name!='touched':
            raise ValueError('Missing top capture '+name)
        rows.append(dict(run=run,case=code,name=name,view=panel[3],alpha=effect,
                         cloth=int(panel[8]),screen_ok=int(ok)))
    if code in (8400,8401) and not any(r['view']=='opening' and not r['alpha'] for r in rows):
        raise ValueError('No clean opening page')
    if code==8400:
        film=re.search(r'^movie loop: (\d+) draws, frames (\d+) through (\d+) of (\d+), skipped (\d+)$',log,re.M)
        if not film or int(film[5]) or 'title returned at step ' not in log:
            print('Review movie cadence or return',run)
    if code==8402:
        if (not any(0<r['alpha']<255 for r in rows) or not any(r['cloth'] for r in rows)
                or rows[-1]['name']!='resumed' or rows[-1]['alpha']):
            print('Review pause and return',run)
    return rows


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--device',required=True)
    args=parser.parse_args()
    folder=ROOT/'Documentation/measurements'
    with (folder/'old-opening-pal.csv').open() as stream:
        jobs=list(csv.DictReader(stream))
    if [int(e['case']) for e in jobs]!=[8402,8401,8400]:
        parser.error('Unexpected opening test manifest')
    archive=ROOT/'Build/tmp/Wind-Waker-PAL-Apertura.zip'
    checked=[]; timed=[]
    with zipfile.ZipFile(archive,'w') as output:
        for entry in jobs:
            status,times=audit(entry,args.device,reference(ROOT/'Build/convert'))
            print(entry['case'],status['state'])
            if status['state']!='passed':
                continue
            checked.extend(pictures(entry['run'],int(entry['case']),output))
            timed.extend(times)
        if checked:output.writestr('frames.csv',table(checked))
        if timed:output.writestr('timings.csv',table(timed))
    if not checked:
        archive.unlink()
        return
    with zipfile.ZipFile(archive) as z:
        if z.testzip():raise ValueError('Bad opening archive')
    archive.replace(ROOT/'Documentation/pictures'/archive.name)
    (folder/'old-opening-frames-pal.csv').write_text(table(checked))
    print('Page state',sum(r['screen_ok'] for r in checked),'of',len(checked))


if __name__=='__main__':
    main()
