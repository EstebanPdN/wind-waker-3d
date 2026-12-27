"""Review native Wii U TV frames against the two PAL sources without modifying them.

The centre 4:3 crop assumes matching vertical field of view. Edge agreement
helps prioritize camera review, never certifies a match or complete shaders.
"""
import argparse
import csv
import hashlib
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
TABLE = ROOT / 'Documentation/measurements/wwhd-targets.csv'


def centre(path, source):
    with Image.open(path) as src:
        size = dict(mac=(800, 480), dolphin=(724, 532), wwhd=(1920, 1080))[source]
        if src.size != size:
            raise ValueError(f'{path}: expected {size}, got {src.size}')
        image = src.convert('RGB')
        if source != 'dolphin':
            half = image.height * 2 // 3
            x = image.width // 2
            image = image.crop((x-half, 0, x+half, image.height))
        return np.asarray(image.resize((320, 240), Image.Resampling.LANCZOS).convert('L'),
                          dtype=np.float32)[52:188, 52:268]


def edges(frame):
    dy, dx = np.gradient(frame)
    return np.minimum(40, np.hypot(dx, dy))


def score(a, b):
    a, b = edges(a), edges(b)
    a -= a.mean()
    b -= b.mean()
    denom = np.sqrt((a*a).sum() * (b*b).sum())
    return round(float((a*b).sum()/denom), 4) if denom else None


def review(folder):
    seen = {}
    with TABLE.open(newline='') as stream:
        for row in csv.DictReader(stream):
            target = folder / row['target']
            if not target.is_file():
                yield row['id'], 'missing', '', ''
                continue
            frame = centre(target, 'wwhd')
            digest = hashlib.sha256(target.read_bytes()).hexdigest()
            reason = 'review'
            if np.ptp(frame) < 6:
                reason = 'flat'
            elif digest in seen:
                reason = 'duplicate ' + seen[digest]
            seen.setdefault(digest, row['id'])
            mac = score(frame, centre(ROOT / row['mac'], 'mac'))
            gc = '' if row['dolphin_flat'] == '1' else score(frame, centre(ROOT / row['dolphin'], 'dolphin'))
            yield row['id'], reason, mac, gc


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder', type=Path)
    args = parser.parse_args()
    import sys
    writer = csv.writer(sys.stdout)
    writer.writerow(('id', 'status', 'mac_edge_correlation', 'gc_edge_correlation'))
    writer.writerows(review(args.folder))
