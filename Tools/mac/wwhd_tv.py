#!/usr/bin/env python3
"""The Wii U captures as a television shows them, in the shape of the 3DS screen.

Cemu's screenshot turns the sRGB picture into linear numbers; the scan-out to the television does not. A capture as
saved is therefore far too dark and too saturated. This puts the sRGB curve back and cuts 5:3 out of the middle.

python3 Tools/mac/wwhd_tv.py [OUTPUT]     (default Build/compare/hd: <id>.png, 400 x 240)
"""
import csv
import sys
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
CURVE = [round(255 * (12.92 * v if v <= 0.0031308 else 1.055 * v ** (1 / 2.4) - 0.055)) for v in (i / 255 for i in range(256))] * 3


def convert(job):
    source, target = job
    image = Image.open(source).convert('RGB').point(CURVE)
    width = image.height * 5 // 3
    left = (image.width - width) // 2
    image.crop((left, 0, left + width, image.height)).resize((400, 240), Image.Resampling.LANCZOS).save(target)


if __name__ == '__main__':
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / 'Build/compare/hd'
    out.mkdir(parents=True, exist_ok=True)
    with (ROOT / 'Documentation/measurements/Wind-Waker-HD.csv').open(encoding='utf-8-sig', newline='') as f:
        jobs = [(ROOT / r['original'], out / f"{r['id']}.png") for r in csv.DictReader(f) if r['original'] and (ROOT / r['original']).is_file()]
    with ProcessPoolExecutor(6) as pool:
        list(pool.map(convert, jobs, chunksize=8))
    print(len(jobs), 'pictures in', out)
