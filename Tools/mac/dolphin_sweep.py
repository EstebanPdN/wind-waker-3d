"""Resume the PAL reference survey from one private Dolphin 2609a state.

Uses the emulator's Pipe input device in an isolated user directory. The
movie/controller script, file selector and GameCube save are unnecessary.
The PAL checkpoint and all captured states stay in the ignored Build tree.
"""
import argparse
import csv
import fcntl
import hashlib
import json
import os
from pathlib import Path
import shutil
import signal
import struct
import subprocess
import sys
import tempfile
import time

from dolphin_state import EntryState, active_stage, state_path
from pal_reference import ROOT, DISC, EXPECTED, locations

EXE = Path('/Applications/Dolphin.app/Contents/MacOS/Dolphin')
SHOTS = ROOT/'Build/shots'
BASE = ROOT/'Build/compare/GZLP01-entradas.sav'
EARLY = {15,20,31,40,51,101,137,140,144,147,314,315}


def digest(path):
    with path.open('rb') as f:
        return hashlib.file_digest(f,'sha256').hexdigest()


def publish(path,data):
    tmp=path.with_suffix(path.suffix+'.pending')
    tmp.write_bytes(data)
    tmp.replace(path)


def instances():
    """Only Wind Waker is exclusive. Do not interfere with other games."""
    processes=subprocess.check_output(['/bin/ps','-axo','pid=,command='],text=True)
    result=set()
    for line in processes.splitlines():
        fields=line.split(None,1)
        if len(fields)!=2 or not fields[1].startswith(str(EXE)+' '):
            continue
        if any(name in fields[1].lower() for name in ('wind waker','windwaker','gzlp01','gzle01')):
            result.add(int(fields[0]))
    return result


def profile(folder):
    cfg=folder/'Config'
    cfg.mkdir()
    (folder/'Pipes').mkdir()
    pipe=folder/'Pipes/WWCapture'
    os.mkfifo(pipe,0o600)
    (cfg/'Dolphin.ini').write_text(
        '[Core]\nCPUThread = False\nEnableCheats = False\nEnableSaveStates = True\n'
        'SelectedLanguage = 3\nGFXBackend = Metal\nEmulationSpeed = 0.0\n'
        '[Input]\nBackgroundInput = True\n[General]\nHotkeysRequireFocus = False\n'
        '[Analytics]\nEnabled = False\nPermissionAsked = True\n'
        '[Interface]\nConfirmStop = False\nOnScreenDisplayMessages = False\n'
        '[DSP]\nBackend = No Audio Output\nVolume = 0\nMuted = True\n'
        '[Movie]\nDumpFrames = True\nDumpFramesSilent = True\n')
    (cfg/'GFX.ini').write_text(
        '[Settings]\nInternalResolution = 1\nAspectRatio = 2\nDumpFramesAsImages = True\n'
        'FrameDumpsResolutionType = 1\nHiresTextures = False\n')
    device='Device = Pipe/0/WWCapture\n'
    (cfg/'GCPadNew.ini').write_text('[GCPad1]\n'+device)
    (cfg/'Hotkeys.ini').write_text(
        '[Hotkeys]\n'+device+'Save State/Save State Slot 1 = `Button X`\n'
        'Load State/Load State Slot 3 = `Button D_DOWN`\nGeneral/Toggle Pause = `Button L`\n')
    return pipe


class Session:
    def __init__(self,folder):
        self.frames=folder/'Dump/Frames'
        self.frames.mkdir(parents=True)
        self.slots=folder/'StateSaves'
        self.slots.mkdir()
        self.fd=os.open(profile(folder),os.O_RDWR|os.O_NONBLOCK)
        self.proc=None

    def start(self,initial):
        if instances():
            raise RuntimeError('Wind Waker already running')
        self.proc=subprocess.Popen([str(EXE),'-u',str(self.slots.parent),'-b','-e',str(DISC),
                                    '-s',str(initial),'-C','Dolphin.DSP.Muted=True',
                                    '-C','Dolphin.DSP.Volume=0','-C','Dolphin.DSP.Backend=No Audio Output'])
        self.wait_for(10)
        self.pause()

    def close(self):
        os.close(self.fd)
        if self.proc and self.proc.poll() is None:
            self.proc.send_signal(signal.SIGINT)
            try:
                self.proc.wait(6)
            except subprocess.TimeoutExpired:
                self.proc.terminate()
                self.proc.wait(6)

    def key(self,button,seconds=.08):
        os.write(self.fd,f'PRESS {button}\n'.encode())
        time.sleep(seconds)
        os.write(self.fd,f'RELEASE {button}\n'.encode())
        time.sleep(.045)

    def frame(self,n):
        return self.frames/f'framedump_{n}.png'

    def latest(self):
        return max((int(p.stem[10:]) for p in self.frames.glob('framedump_*.png')),default=0)

    def wait_for(self,n):
        limit=time.monotonic()+40
        while not self.frame(n).is_file():
            if self.proc.poll() is not None or time.monotonic()>=limit:
                raise RuntimeError(f'No Dolphin frame {n}')
            time.sleep(.012)

    def pause(self):
        self.key('L')
        time.sleep(.16)
        last=self.latest()
        time.sleep(.12)
        if self.latest()!=last:
            raise RuntimeError('Emulator did not pause')
        return last

    def save(self):
        slot=self.slots/'GZLP01.s01'
        prev=slot.stat().st_mtime_ns if slot.is_file() else 0
        self.key('X')
        limit=time.monotonic()+6
        while time.monotonic()<limit:
            if slot.exists() and slot.stat().st_mtime_ns>prev and slot.stat().st_size>100000:
                time.sleep(.20)
                return slot
            time.sleep(.04)
        raise RuntimeError('No fresh checkpoint in the private slot')

    def capture(self,base,index,entry,supplement=False):
        start=time.monotonic()
        if instances()!={self.proc.pid}:
            raise RuntimeError('Expected exactly one Wind Waker instance')
        first=self.latest()
        base.prepare(entry,self.slots/'GZLP01.s03')
        self.key('D_DOWN',.14)
        time.sleep(.39)
        origin=self.latest()
        if origin-first>2:
            raise RuntimeError('Emulation resumed while loading a state')
        self.key('L')
        # Ignore the loading blackout. This offset counts original game dumps,
        # not game logic steps or LCD refreshes.
        for visible in range(origin+10,origin+350):
            self.wait_for(visible+1)
            if self.frame(visible).stat().st_size>4608:
                break
        else:
            raise RuntimeError('No visible scene after restore')
        self.wait_for(visible+103)
        last=self.pause()
        if not 103<=last-visible<=113:
            raise RuntimeError('Missed the observation window')
        snapshot=self.save()
        actual=active_stage(snapshot,entry)
        if actual[0]=='Name':
            raise RuntimeError('Still in the file selector')
        photo=self.frame(last).read_bytes()
        if photo[:8]!=b'\x89PNG\r\n\x1a\n' or struct.unpack_from('>II',photo,16)!=(724,532):
            raise ValueError('Wrong framebuffer')
        state=state_path(ROOT,index)
        publish(state,snapshot.read_bytes())
        record=dict(method='savestate',disc='GZLP01',emulator='Dolphin 2609a',
                    stage=entry[0],room=entry[1],point=entry[2],active_stage=actual,
                    frame=last-origin,visible_at=visible-origin,after_visible=last-visible,
                    items='ffff',hero=False,hour=12,storm=0,base_sha256=base.digest,
                    save_sha256=digest(state),png_sha256=hashlib.sha256(photo).hexdigest(),
                    wall_seconds=round(time.monotonic()-start,3))
        if index in EARLY and not supplement:
            for offset in (25,45):
                data=self.frame(visible+offset).read_bytes()
                path=SHOTS/f'candidate-zone-{index:03d}-state-{offset}.png'
                info=dict(record,id=index,after_visible=offset,frame=visible-origin+offset,
                          png_sha256=hashlib.sha256(data).hexdigest())
                publish(path,data)
                publish(path.with_suffix('.json'),json.dumps(info,sort_keys=True).encode())
        # An older boot comparison is immutable. Keep the corresponding
        # state-era frame next to the new state, under a different path.
        path=state.with_suffix('.png') if supplement else SHOTS/f'dolphin-zone-{index:03d}.png'
        publish(path,photo)
        publish(path.with_suffix('.json'),json.dumps(record,sort_keys=True).encode())
        for n in range(first+1,last-2):
            self.frame(n).unlink(missing_ok=True)
        return record


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('indices',type=int,nargs='*')
    parser.add_argument('--check',action='store_true',help='Validate the existing files without starting Dolphin')
    parser.add_argument('--catalog',action='store_true',help='Read every checkpoint and write a private state index')
    parser.add_argument('--complete-states',action='store_true',help='Backfill checkpoints for rooms with only a boot dump')
    args=parser.parse_args()
    rooms=locations()
    indices=args.indices or range(len(rooms))
    if len(set(indices))!=len(indices) or any(i<0 or i>=len(rooms) for i in indices):
        parser.error('Invalid zone selection')
    if args.catalog and args.indices:
        parser.error('The state index must cover the complete route')
    with DISC.open('rb') as disc:
        if hashlib.file_digest(disc,'sha1').hexdigest()!=EXPECTED:
            parser.error('Expected the original PAL disc')
    base=EntryState(BASE)
    todo=[]
    states=[]
    for i in indices:
        path=SHOTS/f'dolphin-zone-{i:03d}.png'
        ticket=path.with_suffix('.json')
        if not ticket.is_file():
            todo.append((i,False))
            continue
        row=json.loads(ticket.read_text())
        if (row['disc']!='GZLP01' or tuple(row[k] for k in ('stage','room','point'))!=rooms[i]
                or digest(path)!=row['png_sha256']):
            parser.error(f'Invalid existing reference {i}')
        if row.get('method')!='savestate':
            other=state_path(ROOT,i).with_suffix('.png')
            ticket=other.with_suffix('.json')
            if not ticket.is_file():
                if args.complete_states:
                    todo.append((i,True))
                continue
            path=other
            row=json.loads(ticket.read_text())
            if (row.get('method')!='savestate' or row.get('disc')!='GZLP01' or
                    tuple(row[k] for k in ('stage','room','point'))!=rooms[i] or digest(path)!=row['png_sha256']):
                parser.error(f'Invalid supplemental reference {i}')
        if row.get('method')=='savestate':
            checkpoint=state_path(ROOT,i)
            if row['base_sha256']!=base.digest or digest(checkpoint)!=row['save_sha256']:
                parser.error(f'State mismatch {i}')
            if args.catalog:
                scene=active_stage(checkpoint,rooms[i])
                if list(scene)!=row['active_stage']:
                    parser.error(f'Unexpected scene in checkpoint {i}')
                states.append([i,*rooms[i],*scene,int(rooms[i]==scene[:3]),row['after_visible'],
                               row['wall_seconds'],checkpoint.name,checkpoint.stat().st_size,
                               row['save_sha256'],path.relative_to(ROOT).as_posix(),row['png_sha256']])
    print(len(indices)-len(todo),'verified,',len(todo),'pending',flush=True)
    if args.catalog:
        index=ROOT/'Documentation/measurements/dolphin-states-pal.csv'
        tmp=ROOT/'Build/tmp'/index.name
        with tmp.open('w',newline='') as f:
            writer=csv.writer(f,lineterminator='\n')
            writer.writerow(['index','stage','room','point','active_stage','active_room','active_point','layer',
                             'same_entry','after_visible','seconds','checkpoint','bytes','sha256','picture','png_sha256'])
            writer.writerows(states)
        tmp.replace(index)
        print(len(states),'state records verified')
        return
    if not todo or args.check:
        return
    with (ROOT/'Build/tmp/dolphin.lock').open('a') as lock:
        fcntl.flock(lock,fcntl.LOCK_EX|fcntl.LOCK_NB)
        with tempfile.TemporaryDirectory(prefix='ww-dolphin-') as folder:
            session=Session(Path(folder))
            try:
                session.start(BASE)
                for i,supplement in todo:
                    if shutil.disk_usage(SHOTS).free < 1024**3:
                        raise RuntimeError('Insufficient temporary space')
                    for attempt in range(3):
                        try:
                            result=session.capture(base,i,rooms[i],supplement=supplement)
                            break
                        except (RuntimeError,ValueError) as error:
                            at=session.latest()
                            time.sleep(.55)
                            if attempt==2 or session.latest()!=at or session.proc.poll() is not None:
                                raise
                            print(i,'retrying from paused state',error,flush=True)
                    print(i,result['active_stage'],result['wall_seconds'],flush=True)
            finally:
                session.close()


if __name__=='__main__':
    main()
