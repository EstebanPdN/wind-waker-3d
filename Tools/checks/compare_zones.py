"""Compare two packed New 3DS runs using the same timed route and upper-screen captures.

Both arguments are forge.test result directories. Write the CSV on standard output.
"""
from pathlib import Path
import argparse
import csv
import re
import struct
import sys

from pace import check, check_reserve
from room_survey import unpack


def checked_run(folder, plan):
    log = (folder / 'log.txt').read_text()
    rows, errors = check(log, plan)
    costs, limits = check_reserve(log, 30, require_presented=True)
    errors.extend(reason for reason in limits if ' exceeds ' not in reason)
    if errors:
        raise ValueError(f'{folder.name}: {errors}')
    data = re.search(r'^Data: (GZL[EP]01, .*?)$', log, re.M)
    if not data or 'Using isolated survey' not in log or 'preflight' in log:
        raise ValueError('Expected full data and an isolated test card')
    shots = list(unpack(folder / 'survey.bin'))
    names = re.findall(r'^lastshot (\S+)$', plan, re.M)
    wanted = [r[0] for r in rows]
    if [name for name, _ in shots] != names or wanted != names or len(set(names)) != len(names):
        raise ValueError('Expected one matching lastshot per sample, in route order')
    pixels = {}
    for name, image in shots:
        if image[:2] != b'BM' or struct.unpack_from('<ii', image, 18) != (400, 240) or len(image) != 288054:
            raise ValueError(f'Unexpected screen format: {name}')
        pixels[name] = image[54:]
    return data[1], rows, costs, pixels


def compare(before, after, plan):
    base = checked_run(before, plan)
    candidate = checked_run(after, plan)
    if base[0] != candidate[0] or [r[:3] for r in base[1]] != [r[:3] for r in candidate[1]]:
        raise ValueError('The measured discs, scenes or step counts differ')
    yield ('sample', 'version', 'pictures', 'seconds', 'fps', 'repeats', 'lost',
           'logic_mean_ms', 'logic_p95_ms', 'logic_peak_ms', 'builder_peak_ms',
           'gpu_mean_ms', 'gpu_p95_ms', 'gpu_peak_ms', 'min_reserve_pct',
           'different_pixels', 'max_rgb_delta', 'mean_abs_rgb_delta')
    for index, baseline in enumerate(base[1]):
        name = baseline[0]
        for label, (_, rows, costs, pixels) in (('before', base), ('optimized', candidate)):
            _, _, _, frames, duration, fps, repeats, lost = rows[index]
            metrics = {kind: (mean, p95, peak, free)
                       for sample, kind, mean, p95, peak, free in costs if sample == name}
            if set(metrics) != {'game x2', 'build', 'gpu'}:
                raise ValueError(f'Expected two-refresh gameplay throughout {name}')
            delta = bytes(abs(a - b) for a, b in zip(base[3][name], pixels[name]))
            changed = sum(any(delta[i:i+3]) for i in range(0, len(delta), 3))
            yield (name, label, frames, duration, round(fps, 3), repeats, lost,
                   *metrics['game x2'][:3], metrics['build'][2], *metrics['gpu'][:3],
                   round(min(v[-1] for v in metrics.values()), 2), changed, max(delta),
                   round(sum(delta) / len(delta), 5))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ['before', 'after', 'plan']:
        parser.add_argument(name, type=Path)
    args = parser.parse_args()
    csv.writer(sys.stdout, lineterminator='\n').writerows(compare(args.before, args.after, args.plan.read_text()))
