"""Compare the actual lower LCD frame to the private GamePad artwork.

Takes Old 3DS PAL Forge run IDs. Ignores dimmed frames: tinting intentionally
changes border pixels during cinematics. Include at least one non-dimmed map.
"""
import io
import re
import struct
import sys
from pathlib import Path
from PIL import Image

from old_survey import PANEL, ROOT, screen, verified


def reference(folder):
    header = (folder / 'gamepad_atlas.hpp').read_text()
    if 'lcdOrder = true' not in header:
        raise ValueError('Generate the LCD-order atlas before comparing')
    match = re.search(r'\{(\d+),320,240\}, // Dungeon\b', header)
    if not match:
        raise ValueError('No original frame')
    with (folder / 'gamepad.dat').open('rb') as stream:
        stream.seek(int(match[1]))
        return struct.unpack('<76800H', stream.read(153600))


def check(image, paper):
    if image.size != (320, 240):
        raise ValueError('Expected 320 x 240 native frame')
    rgb = image.convert('RGB').load()
    outside = 0
    for x in range(126, 300):
        for y in range(40, 224):
            # Independent of the current terrain size: protect all four
            # edges and the ornamentation outside the inner rule.
            if 143 <= x <= 281 and 52 <= y <= 210:
                continue
            c = paper[x*240+239-y]
            actual = rgb[x,y]
            if (actual[0]>>3, actual[1]>>2, actual[2]>>3) != (c>>11, (c>>5)&63, c&31):
                outside += 1
    return outside


def main(runs):
    paper = reference(ROOT/'Build/convert')
    checked = errors = 0
    for run in runs:
        folder, log = verified(run)
        panels = [p.groups() for line in log.splitlines() if (p := PANEL.match(line))]
        for (name, bmp), p in zip(screen(folder, True), panels, strict=True):
            if p[3] not in ('local','room','floor') or int(p[7]):
                continue
            with Image.open(io.BytesIO(bmp)) as im:
                n = check(im, paper)
            print(name, p[3], 'zoom', p[4], 'pixels outside inner frame', n)
            checked += 1
            errors += n
    print('Checked', checked, 'Total overwritten pixels', errors)
    return int(not checked or errors > 0)


if __name__ == '__main__':
    raise SystemExit(main(sys.argv[1:]))
