"""Audit the queue against local Forge receipts. Does not control any console.

Read the immutable queue manifest and only accept results from that exact
test image on the selected Old. A returned job is independent of the frame
budget. Generate a separate timing table and flag interrupted runs for review.
"""
import argparse
import csv
import io
import json
import re

from PIL import Image

from old_survey import ROOT, RUNS, PANEL, screen, verified
from check_map_frame import check as border, reference
from pace import OLD_RESERVE, check, check_reserve
from pal_gallery import table


def audit(entry, device, paper):
    run = entry['run']
    if not re.fullmatch('[0-9a-f]{32}',run):
        raise ValueError('Invalid receipt identifier')
    result = dict(order=entry['order'],case=entry['case'],run=run,state='pending',
                  top='',bottom='',timings='',at_refresh='',with_reserve='',frames_checked='',overwrites='')
    path = RUNS/run/'receipt.json'
    if not path.is_file():
        return result,[]
    data = json.loads(path.read_text())
    if (data['run']!=run or data['console']['id']!=device or
            data['source_sha256']!=entry['source_sha256']):
        raise ValueError('Wrong device, run or build '+run)
    result['state'] = data['state']
    if data['state']!='passed':
        return result,[]
    folder,log = verified(run)
    if not re.search('^Panel test '+re.escape(entry['case'])+'$',log,re.M):
        raise ValueError('Wrong test '+run)
    panels=[m.groups() for line in log.splitlines() if (m:=PANEL.match(line))]
    checked=overwrites=0
    for side in ('top','bottom'):
        n=int(entry[side])
        filename=folder/('survey.bin' if side=='top' else 'bottom.bin')
        items=list(screen(folder,side=='bottom')) if filename.exists() else []
        if len(items)!=n:
            raise ValueError(f'{run}: expected {n} pictures on {side}, found {len(items)}')
        result[side]=n
        if side=='bottom':
            for (_,bmp),panel in zip(items,panels,strict=True):
                if panel[3] in ('local','room','floor') and panel[7]=='0':
                    with Image.open(io.BytesIO(bmp)) as picture:
                        overwrites+=border(picture,paper)
                    checked+=1
    result.update(frames_checked=checked,overwrites=overwrites)
    rows=[]
    if int(entry['timings']):
        measures,errors=check(log,model='old')
        costs,limits=check_reserve(log,OLD_RESERVE,require_presented=True)
        invalid=[e for e in errors if not e.endswith(': missed target')]+[e for e in limits if ' exceeds ' not in e]
        if invalid or len(measures)!=int(entry['timings']):
            raise ValueError(f'{run}: incomplete timing evidence {invalid}')
        for name,stage,steps,pictures,seconds,fps,repeats,lost in measures:
            peaks={kind:(cost,free) for key,kind,_,_,cost,free in costs if key==name}
            reserve=min(free for _,free in peaks.values())
            ontime=f'{name}: missed target' not in errors
            rows.append(dict(case=entry['case'],run=run,sample=name,stage=stage,steps=steps,
                             pictures=pictures,seconds=seconds,fps=round(fps,3),repeats=repeats,lost=lost,
                             logic_peak_ms=max(t for k,(t,_) in peaks.items() if k.startswith('game')),
                             build_peak_ms=peaks['build'][0],gpu_peak_ms=peaks['gpu'][0],
                             margin_pct=round(reserve,3),required_pct=OLD_RESERVE,at_refresh=int(ontime),with_reserve=int(ontime and reserve>=OLD_RESERVE)))
    result.update(timings=len(rows),at_refresh=sum(r['at_refresh'] for r in rows),
                  with_reserve=sum(r['with_reserve'] for r in rows))
    return result,rows


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--device',required=True)
    args=parser.parse_args()
    folder=ROOT/'Documentation/measurements'
    with (folder/'old-queue-pal.csv').open() as stream:
        jobs=list(csv.DictReader(stream))
    codes=json.loads((ROOT/'Tools/3ds/forge_panel.json').read_text())['sets']['old-pal']
    if ([int(j['case']) for j in jobs]!=codes or len(set(j['run'] for j in jobs))!=len(jobs)
        or len({j['source_sha256'] for j in jobs})!=1):
        parser.error('Queue differs from the validated PAL set')
    paper=reference(ROOT/'Build/convert')
    status,intervals=[],[]
    for job in jobs:
        receipt,times=audit(job,args.device,paper)
        status.append(receipt)
        intervals.extend(times)
    for name,entries in [('old-results-pal.csv',status),('old-timings-pal.csv',intervals)]:
        if entries:
            tmp=ROOT/'Build/tmp'/name
            tmp.write_text(table(entries))
            tmp.replace(folder/name)
    print('Verified',sum(s['state']=='passed' for s in status),'of',len(jobs),
          'intervals',len(intervals),'full rate',sum(r['at_refresh'] for r in intervals),
          f'with {OLD_RESERVE}% reserve',sum(r['with_reserve'] for r in intervals))
    print('Undimmed maps',sum(s['frames_checked'] or 0 for s in status),
          'overwritten border pixels',sum(s['overwrites'] or 0 for s in status))
    problem=[(s['case'],s['state']) for s in status if s['state'] not in ('passed','pending') or s['overwrites']]
    if problem:
        print('Review',problem)
        return 1
    return 0


if __name__=='__main__':
    raise SystemExit(main())
