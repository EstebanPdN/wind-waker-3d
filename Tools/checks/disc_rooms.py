"""Compare the port's stage list with the disc's rooms, exits and room-loading tables.

No inferred visit is counted as an actual visit. Loading an adjacent room can
be necessary even when it has no separate player entry.
"""
from pathlib import Path
import argparse
import csv
import json
import sys
import struct
import hashlib
import re
from collections import Counter, defaultdict

from room_survey import ROOT, COMPARE, rooms

MAC=ROOT/'Upstream/SwitchWaker'
sys.path.insert(0,str(MAC/'native/tools'))
import room_sweep


def audit(manifest):
    files={f['path']:f for f in manifest['files']}
    stages,archives,points,exits=room_sweep.spawn_points(manifest)
    visited={(s,n):p for s,n,p in rooms()}
    for s in stages:
        dzs=room_sweep.boot_sweep.stage_file(files[f'/res/Stage/{s}/Stage.arc'])
        loads=next((t['entries'] for t in (dzs or {}).get('records',{}).values() if t['tag']=='RTBL'),[])
        for n in sorted(set(archives.get(s,[]))|set(points[s])):
            entry=files.get(f'/res/Stage/{s}/Room{n}.arc')
            starts=points[s].get(n,[])
            chosen=visited.get((s,n))
            if chosen is not None and (not entry or chosen not in starts):
                raise ValueError(f'Invalid catalog entry {s} {n} {chosen}')
            group=('terminal' if chosen is not None else 'no archive' if not entry else
                   'no spawn' if not starts else 'ending layer 8' if s=='ENDumi' else 'debug exception')
            neighbours=[i for i,t in enumerate(loads) if i!=n and any(v & 63 == n for v in t['rooms'])]
            models=[f['path'] for f in (entry or {}).get('files',[]) if f['path'].lower().endswith(('.bmd','.bdl'))]
            yield dict(stage=s,room=n,category=group,room_archive=int(entry is not None),point='' if chosen is None else chosen,
                       all_points=' '.join(map(str,starts)),exit_targets=' '.join(str(p) for p in starts if (s,n,p) in exits),
                       room_table_neighbours=' '.join(map(str,neighbours)),models=' '.join(models))


def inspect_archives(entries, iso, manifest):
    """Check the disc directly. Retain full member paths (bdl/ and bdl2/ may both contain model.bdl)."""
    by_path={f['path']:f for f in manifest['files']}
    dm=room_sweep.boot_sweep_dm()
    groups=defaultdict(list)
    with iso.open('rb') as stream:
        disc = manifest['disc']
        if (disc['game_id'] not in ('GZLE01', 'GZLP01') or disc['revision'] != 0 or
                stream.read(8) != disc['game_id'].encode() + bytes(2)):
            raise ValueError('Expected the revision 0 disc matching the manifest')
        stream.seek(0)
        if hashlib.file_digest(stream, 'sha1').hexdigest() != disc['sha1']:
            raise ValueError('Use a manifest generated from this exact ISO. Offsets can change with padding.')
        for entry in entries:
            entry.update(collision_faces=0,models_checked=0,model_headers='',same_models_as='',dzr=False)
            if not entry['room_archive']:
                continue
            path='/res/Stage/{stage}/Room{room}.arc'.format(**entry)
            arc=by_path[path]
            stream.seek(arc['offset'])
            data=stream.read(arc['size'])
            if data[:4]==b'Yaz0':
                data=dm.yaz0_decompress(data)
            if data[:4]!=b'RARC':
                raise ValueError(f'{path}: bad archive')
            base=32+dm.u32(data,12)
            models=[]
            for f in arc['files']:
                name=f['path']
                start=base+f['offset']
                blob=data[start:start+f['size']]
                if len(blob)!=f['size']:
                    raise ValueError(f'{path}/{name}: outside archive')
                if blob[:4]==b'Yaz0':
                    blob=dm.yaz0_decompress(blob)
                if name.lower().endswith(('.bdl','.bmd')):
                    models.append(hashlib.sha256(blob).digest())
                    entry['model_headers']+=blob[:8].decode('ascii',errors='replace')+' '
                if name.lower().endswith('.dzr'):
                    entry['dzr']=True
                if name.lower().endswith('.dzb'):
                    nv,vo,nt,to=struct.unpack_from('>4I',blob)
                    if vo+12*nv>len(blob) or to+10*nt>len(blob):
                        raise ValueError(f'{path}/{name}: collision table outside member')
                    for i in range(nt):
                        if max(struct.unpack_from('>3H',blob,to+10*i))>=nv:
                            raise ValueError(f'{path}/{name}: invalid triangle {i}')
                    entry['collision_faces']+=nt
            entry['models_checked']=len(models)
            entry['model_headers']=entry['model_headers'].strip()
            if models:
                groups[tuple(sorted(models))].append(entry)
    for group in groups.values():
        names=[f"{r['stage']}_{r['room']}" for r in group if r['category']=='terminal']
        for r in group:
            if r['category']!='terminal':
                r['same_models_as']=' '.join(names)


def tuner_switches(manifest):
    """Match the room's agbTBOX switch with the stage treasure record, including signed angles."""
    files=manifest['files']
    targets=defaultdict(set)
    switches=[]
    for archive in files:
        match=re.fullmatch(r'/res/Stage/(\w+)/(?:Stage|Room(\d+))\.arc',archive['path'])
        if not match:
            continue
        stage, room = match.groups()
        for member in archive.get('files',[]):
            for tag,actors in member.get('actors',{}).items():
                for a in actors:
                    x,_,z=a['angle']
                    if room is not None and a['name']=='agbTBOX' and z & 255 == 6:
                        switches.append((stage,int(room),a['params']>>16 & 255))
                    elif tag.startswith('TRE'):
                        targets[stage,int(room) if room is not None else x & 63,a['params']>>12 & 255].add(z>>8 & 255)
    for key in sorted(switches):
        items=sorted(targets[key])
        yield dict(stage=key[0],room=key[1],switch=f'{key[2]:02X}',items=' '.join(f'{item:02X}' for item in items),
                   statue=' '.join(str(item-0xa2) for item in items if 0xa3<=item<=0xa7))


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--manifest',type=Path,default=MAC/'build/native-mac/disc_manifest.json')
    parser.add_argument('--iso',type=Path)
    args=parser.parse_args()
    manifest=json.loads(args.manifest.read_text())
    pal=manifest['disc']['game_id']=='GZLP01'
    iso=args.iso or ROOT/('The Wind Waker EU.iso' if pal else 'The Wind Waker USA.iso')
    if not args.iso and not pal and not iso.exists():
        iso=ROOT/'The Wind Waker.iso'
    suffix='-pal' if pal else ''
    entries=list(audit(manifest))
    inspect_archives(entries,iso,manifest)
    if {r[:2] for r in rooms()} != {(e['stage'],e['room']) for e in entries if e['category']=='terminal'}:
        raise ValueError('Terminal rooms missing from the disc')
    COMPARE.mkdir(parents=True,exist_ok=True)
    with (COMPARE/f'disc-rooms{suffix}.csv').open('w',newline='') as f:
        table=csv.DictWriter(f,fieldnames=list(entries[0]))
        table.writeheader()
        table.writerows(entries)
    print(Counter(e['category'] for e in entries))
    print('Archive count',sum(e['room_archive'] for e in entries))
    print('Models',sum(e['models_checked'] for e in entries),'collision faces',sum(e['collision_faces'] for e in entries))
    print('Non-terminal groups',Counter((e['category'],bool(e['models']),bool(e['room_table_neighbours'])) for e in entries if e['category']!='terminal'))
    switches=list(tuner_switches(manifest))
    with (COMPARE/f'tuner-switches{suffix}.csv').open('w',newline='') as f:
        table=csv.DictWriter(f,fieldnames=['stage','room','switch','items','statue'])
        table.writeheader()
        table.writerows(switches)
    print('Tuner switch records',len(switches),'with statue',sum(bool(s['statue']) for s in switches))
