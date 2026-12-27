"""Build a deterministic Wii U shot list from the paired PAL captures."""
import csv
import hashlib
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
TABLES = ROOT / 'Documentation/measurements'


def check(path, expected):
    if hashlib.sha256(path.read_bytes()).hexdigest() != expected:
        raise ValueError(f'Changed capture: {path}')
    return path.relative_to(ROOT).as_posix()


def targets():
    with (TABLES / 'dolphin-pal.csv').open(newline='') as f:
        for row in csv.DictReader(f):
            tag = row['id']
            stage = row['stage']
            room, point, step = (int(row[k]) for k in ('room', 'point', 'step'))
            key = f'{stage}_{room}@{step}' if tag.startswith('zone-') else tag
            gc = ROOT / 'Build/shots' / f'dolphin-{tag}.png'
            mac = ROOT / 'Build/compare' / f'pal-{key}.png'
            d, m = (json.loads(p.with_suffix('.json').read_text()) for p in (gc, mac))
            for data in (d, m):
                if (data['stage'], data['room'], data['point']) != (stage, room, point):
                    raise ValueError(f'Entry mismatch: {tag}')
            if m['captured'] - m['player_start'] != step or m['step'] != step:
                raise ValueError(f'Step mismatch: {tag}')
            yield dict(id=tag, stage=stage, room=room, point=point, step=step,
                       hour=m['boot_hour'], events=m['events'], items=m['items'],
                       preset=m['preset'], storm=d.get('storm',''), hero=d.get('hero',''),
                       mac_entry=m['verified_at_entry'], dolphin_flat=row['dolphin_flat'],
                       dolphin_redirected=row['dolphin_redirected'],
                       dolphin=check(gc, row['source_sha256']), mac=check(mac, m['png_sha256']),
                       target=f'wwhd-{tag}.png')


if __name__ == '__main__':
    rows = list(targets())
    if len(rows) != 466 or len({r['target'] for r in rows}) != len(rows):
        raise ValueError('Expected 466 distinct targets')
    with (TABLES / 'wwhd-targets.csv').open('w',newline='') as f:
        writer = csv.DictWriter(f, rows[0],lineterminator='\n')
        writer.writeheader()
        writer.writerows(rows)
