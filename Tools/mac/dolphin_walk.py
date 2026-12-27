"""Look around in the original PAL game from one of the kept states: sticks and buttons by a plan, pictures to a folder.

    dolphin_walk.py INDEX OUT "C 1 .5 40" "shot a" "MAIN .5 1 30" "press A" "wait 20" ...

`C x y n` and `MAIN x y n` hold a stick for n pictures (0..1, .5 is the middle), `shot NAME` keeps the newest picture.
One silent Dolphin in a private folder; it ends with the plan. The memory card and the kept states are never written.
"""
import fcntl
from pathlib import Path
import shutil
import sys
import tempfile
import time
import os

from dolphin_state import state_path
from dolphin_sweep import ROOT, Session


def main():
    index, out, plan = int(sys.argv[1]), Path(sys.argv[2]), sys.argv[3:]
    out.mkdir(parents=True, exist_ok=True)
    with (ROOT/'Build/tmp/dolphin.lock').open('a') as lock:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        with tempfile.TemporaryDirectory(prefix='ww-dolphin-') as folder:
            session = Session(Path(folder))
            pad = Path(folder)/'Config/GCPadNew.ini'
            pad.write_text('[GCPad1]\nDevice = Pipe/0/WWCapture\nButtons/A = `Button A`\nButtons/B = `Button B`\n' + ''.join(
                f'{name}/{way} = `Axis {axis} {sign}`\n' for name, pipe in (('Main Stick', 'MAIN'), ('C-Stick', 'C'))
                for way, axis, sign in (('Up', pipe+' Y', '+'), ('Down', pipe+' Y', '-'), ('Left', pipe+' X', '-'), ('Right', pipe+' X', '+'))))
            state = Path(folder)/'start.sav'
            shutil.copyfile(state_path(ROOT, index), state)
            send = lambda line: os.write(session.fd, (line+'\n').encode())
            try:
                for stick in ('MAIN', 'C'):
                    send(f'SET {stick} 0.5 0.5')
                session.start(state)
                session.key('L')
                for step in plan:
                    word, *rest = step.split()
                    now = session.latest()
                    if word in ('C', 'MAIN'):
                        send(f'SET {word} {rest[0]} {rest[1]}')
                        session.wait_for(now+int(rest[2]))
                        send(f'SET {word} 0.5 0.5')
                    elif word == 'wait':
                        session.wait_for(now+int(rest[0]))
                    elif word == 'press':
                        session.key(rest[0])
                    elif word == 'shot':
                        # The newest one may still be on its way to the disk
                        time.sleep(.05)
                        shutil.copyfile(session.frame(session.latest()-1), out/(rest[0]+'.png'))
                    for old in range(max(1, now-40), now-3):
                        session.frame(old).unlink(missing_ok=True)
            finally:
                session.close()


if __name__ == '__main__':
    main()
