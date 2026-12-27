"""Take matched PAL reference frames with the local Mac build of SwitchWaker.

Set COS_BUILD_DIR to an existing GZLP01 build with the comparison patch.
Use a fresh temporary run directory per process. Keep only the source frame
and its provenance in Build/compare. The USA reference remains unchanged.
"""
import argparse
import concurrent.futures
import hashlib
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import sys
import tempfile

from compare import ROOT, STEPS

sys.path.insert(0, str(ROOT / 'Tools/checks'))
from old_survey import locations
from room_survey import COMPARE

DISC = ROOT / 'The Wind Waker EU.iso'
NAME = re.compile(r'The player in (\w+) room (-?\d+) at frame (\d+): .*? room (-?\d+)')
EXPECTED = '98f0a19d9a3b2ca3352621c77f47a547c97a27f1'


def situations():
    table = ROOT/'Source/platforms/3ds/system/visual_cases.inc'
    for test in range(8300,8304):
        for line in table.read_text().splitlines():
            if not line or line.startswith('//'):
                continue
            kind, params = line[:-1].split('(')
            name, stage, room, point, hour, step, storm = params.split(', ')
            if (kind == 'BOAT') != (test == 8303):
                continue
            yield (stage,int(room),int(point)), (test,name,hour,int(step),int(storm))


def reusable(output, receipt, request):
    """A room number alone cannot identify an outfit, story layer or time of day."""
    try:
        record = json.loads(receipt.read_text())
        return (all(record.get(k) == v for k,v in request.items()) and
                record['captured'] - record['player_start'] == request['step'] and
                record['png_sha256'] == hashlib.sha256(output.read_bytes()).hexdigest())
    except (FileNotFoundError, KeyError, AttributeError, ValueError, TypeError):
        return False


def capture(room, exe_hash, build, step=STEPS, situation=None):
    stage, number, point = room
    events = '' if stage in ('Mjtower', 'M2tower') else '2D01'
    hour, items, preset = '12', '', ''
    key = f'pal-{stage}_{number}@{step}'
    if situation:
        code, scene, hour, step, storm = situation
        events = '2D01' + (',2A80' if code != 8300 else '') + (',0A02' if storm else '')
        if code == 8303:
            preset = 'sailing'
        else:
            items = '3E,3C' if code == 8302 else '38,3B'
        key = f'pal-{code}-{scene}'
    output, receipt = COMPARE/(key+'.png'), COMPARE/(key+'.json')
    request = dict(stage=stage,room=number,point=point,step=step,language='es',aspect='5:3',
                   disc='GZLP01',iso_sha1=EXPECTED,boot_hour=float(hour),events=events,
                   items=items,preset=preset,exe_sha256=exe_hash)
    if reusable(output, receipt, request):
        return key + ' cached'
    target = 291+step  # Observed PAL start. Verify against the run log below.
    for attempt in range(3):
        with tempfile.TemporaryDirectory(prefix='ww-reference-') as scratch:
            env = dict(os.environ, COS_BUILD_DIR=str(build), COS_DISC=str(DISC),
                       COS_GAME_LANGUAGE='es', COS_ASPECT='5:3', SCALE='1', COS_BOOT_TIME=hour, COS_BOOT_ITEMS=items, COS_BOOT_PRESET=preset,
                       COS_BOOT_EVENTS=events, COS_SYNC_PIPELINES='1', SDL_AUDIO_DRIVER='dummy',
                       SDL_AUDIODRIVER='dummy', WW_REFERENCE_TMP=scratch, TIMEOUT='75')
            # A manual camera, replay or cleared event bit changes the scene even
            # though the selected entrance, language and framebuffer still match.
            for var in ('COS_BOOT_EVENTS_OFF','COS_CAMERA','COS_INPUT','COS_SMOKE','COS_CARD_DIR'):
                env.pop(var, None)
            offsets = range(-4, 13)
            shots = ','.join(str(target+n) for n in offsets)
            r = subprocess.run([str(ROOT/'Tools/mac/reference.sh'), 'screen', '--stage', f'{stage}:{number}:{point}',
                                '--frames', str(target+14), '--shot', shots, '--quiet'],
                               env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
            folder = Path(scratch)/'screen'
            f = folder/'run.log'
            log = f.read_text(errors='replace') if f.exists() else r.stdout
            entry = NAME.search(log)
            if not entry:
                return f'{key} no player, exit {r.returncode}: {log[-240:]}'
            actual, room_no, frame, player = entry.groups()
            if actual != stage or int(room_no) != number or int(player) != number:
                return f'{key} different entry: {entry[0]}'
            if 'GZLP01 revision 0' not in log or 'language: Español' not in log or 'aspect: 5:3' not in log:
                return key + ' wrong disc, language or aspect'
            if f'PLAY scene starts stage {stage} room {number} point {point} ' not in log:
                return key + ' wrong start point'
            offset=int(frame)+step-target
            target=int(frame)+step
            if offset not in offsets:
                continue
            shot = folder/f'shot-{target:06d}.png'
            if r.returncode or not shot.exists():
                return f'{key} exit {r.returncode}, no verified shot: {log[-240:]}'
            raw = shot.read_bytes()
            if raw[:8] != b'\x89PNG\r\n\x1a\n' or struct.unpack('>II',raw[16:24]) != (800,480):
                return key + ' unexpected screen format'
            output.write_bytes(raw)
            receipt.write_text(json.dumps(dict(request,player_start=int(frame),captured=target,
                verified_at_entry=entry[0],png_sha256=hashlib.sha256(raw).hexdigest()),sort_keys=True)+'\n')
            return f'{key} ok'
    return key + ' variable entry time'


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('indices', nargs='*', type=int)
    parser.add_argument('--situations',action='store_true')
    parser.add_argument('--workers',type=int,choices=(1,2),default=1)
    parser.add_argument('--step',type=int,default=STEPS)
    args=parser.parse_args()
    build=Path(os.environ['COS_BUILD_DIR']).resolve()
    if 'COS_GAME_ID:STRING=GZLP01' not in (build/'CMakeCache.txt').read_text():
        parser.error('Expected a GZLP01 build')
    with DISC.open('rb') as f:
        if hashlib.file_digest(f,'sha1').hexdigest()!=EXPECTED:
            parser.error('Unexpected PAL disc')
    with (build/'switchwaker').open('rb') as f:
        exe_hash=hashlib.file_digest(f,'sha256').hexdigest()
    rows=locations()
    ids=args.indices or range(len(rows))
    if len(set(ids))!=len(ids) or any(i<0 or i>=len(rows) for i in ids) or args.step<=0:
        parser.error('Invalid stage indices or step offset')
    COMPARE.mkdir(exist_ok=True)
    with concurrent.futures.ThreadPoolExecutor(args.workers) as pool:
        good=0
        work = list(situations()) if args.situations else [(rows[i],None) for i in ids]
        for i, result in enumerate(pool.map(lambda pair:capture(pair[0],exe_hash,build,args.step,pair[1]),work)):
            print(i,result,flush=True)
            good+=result.endswith((' ok',' cached'))
    print('Verified',good,'of',len(work))
    return 0 if good==len(work) else 1


if __name__=='__main__':
    raise SystemExit(main())
