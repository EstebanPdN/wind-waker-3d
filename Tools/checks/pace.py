"""Check measured intervals on physical Old and New 3DS systems, independently of the test plan's exit status.

    python3 Tools/checks/pace.py log.txt [log2.txt ...]

The refresh rate is about 59.83 Hz. Every refresh in each measured interval must
have a fresh buffer. Passing says nothing about scenes outside those intervals. With --reserve 30,
also check the worst sampled logic step and picture costs against 70% of
their respective periods. A logic step may span one or two refreshes.
Use --require-presented for a peak measurement covering every displayed picture.
Older logs only sampled the renderer when the logic thread completed a step.
"""
import argparse
from pathlib import Path
import re


OLD_RESERVE = 40


SCREEN = re.compile(r'^screen (\S+): (\d+) new pictures in ([\d.]+) s, ([\d.]+) fps, (\d+) repeats$', re.M)
FRAME = re.compile(r'^measure (\S+): (\d+) steps in (.*?); pictures late (\d+), things lost (\d+),', re.M)


COST = re.compile(r'^  (game|build|gpu) +mean +([\d.]+) +95% +([\d.]+) +most +([\d.]+) ms$', re.M)


LOGIC = re.compile(r'^logic (\S+): (\d+) single peak ([\d.]+) ms, (\d+) double peak ([\d.]+) ms$', re.M)
PRESENTED = re.compile(r'^presented (\S+): (\d+) timed, build peak ([\d.]+) ms, gpu peak ([\d.]+) ms$', re.M)


def check_reserve(log, percent, require_presented=False):
    rows, errors = [], []
    periods = {'game': 2000 / 59.83, 'build': 1000 / 59.83, 'gpu': 1000 / 59.83}
    measurements = list(FRAME.finditer(log))
    screens = SCREEN.findall(log)
    strict = require_presented
    require_presented |= bool(re.search('^presented ', log, re.M))
    if require_presented and (len(screens) != len(measurements) or len(PRESENTED.findall(log)) != len(measurements)):
        errors.append('incomplete presentation timing coverage')
    if not measurements:
        errors.append('no timing samples')
    for i, sample in enumerate(measurements):
        name = sample[1]
        stop = measurements[i + 1].start() if i + 1 < len(measurements) else len(log)
        completed = PRESENTED.findall(log, sample.end(), stop)
        peaks = {}
        if require_presented:
            if len(completed) != 1 or i >= len(screens) or completed[0][:2] != screens[i][:2] or completed[0][0] != name:
                errors.append(f'{name}: timing count differs from new pictures')
                continue
            peaks = dict(build=float(completed[0][2]), gpu=float(completed[0][3]))
            if min(peaks.values()) <= 0:
                errors.append(f'{name}: invalid presented timings')
                continue
        logic = LOGIC.findall(log, sample.end(), stop)
        step_peaks = []
        if logic or strict:
            if len(logic) != 1 or logic[0][0] != name or int(logic[0][1]) + int(logic[0][3]) != int(sample[2]):
                errors.append(f'{name}: missing or incomplete logic timing coverage')
                continue
            for span, (count, cost) in enumerate(((logic[0][1], logic[0][2]), (logic[0][3], logic[0][4])), start=1):
                if bool(int(count)) != (float(cost) > 0):
                    errors.append(f'{name}: invalid logic peak for {span} refreshes')
                if int(count):
                    step_peaks.append((span, float(cost)))
        fields = COST.findall(log, sample.end(), stop)
        if [field[0] for field in fields] != list(periods):
            errors.append(f'{name}: missing or duplicated timing summary')
            continue
        for key, mean, p95, peak in fields:
            peak, p95, mean = float(peak), float(p95), float(mean)
            if not (0 < mean <= peak and 0 < p95 <= peak):
                errors.append(f'{name}: invalid {key} times')
                continue
            # The logic-step summaries are asynchronous. A step can miss an
            # interpolated frame or see one queued for the next interval.
            peak = peaks.get(key, peak)
            if key == 'game' and step_peaks:
                if abs(max(cost for _, cost in step_peaks) - peak) > 0.006:
                    errors.append(f'{name}: step peaks disagree with the game summary')
                for span, cost in step_peaks:
                    limit = span * periods['gpu']
                    reserve = 100 * (1 - cost / limit)
                    # Percentiles cover all steps. Suppress them for mixed-rate subgroups.
                    values = (mean, p95) if len(step_peaks) == 1 else (None, None)
                    rows.append((name, f'game x{span}', *values, cost, reserve))
                    if reserve < percent:
                        errors.append(f'{name}: game peak for {span} refresh(es) exceeds {limit*(1-percent/100):.2f} ms')
                continue
            reserve = 100 * (1 - peak / periods[key])
            rows.append((name, key, mean, p95, peak, reserve))
            if reserve < percent:
                errors.append(f'{name}: {key} peak exceeds {periods[key]*(1-percent/100):.2f} ms')
    return rows, errors


MOVIE = re.compile(r'^movie (\S+): (\d+) draws, frames (\d+) through (\d+) of (\d+), skipped (\d+)$', re.M)


def check_movie(log, plan):
    """A THP source picture typically lasts two LCD refreshes."""
    errors = []
    inside, expected = False, []
    for line in plan.splitlines():
        words = line.split()
        if words[:2] == ['until', 'movie']:
            inside = True
        elif words[:2] == ['until', 'title-return']:
            inside = False
        elif inside and len(words) == 3 and words[0] == 'measure':
            expected.append((words[1], words[2]))
    records = MOVIE.findall(log)
    if not expected or [row[:2] for row in records] != expected:
        errors.append('missing or incomplete movie draws')
    if 'until title-return' in plan and 'title returned at step ' not in log:
        errors.append('no recorded return from the movie')
    for label, draws, first, last, total, skipped in records:
        draws, first, last, total = map(int, (draws, first, last, total))
        if int(skipped) or not (0 <= first <= last < total):
            errors.append(f'{label}: invalid or skipped film frames')
        elif abs(last - first - (draws - 1) / 2) > max(3, draws * 0.01):
            errors.append(f'{label}: film did not advance at half the display rate')
    return errors


def check(log, plan=None, model="new"):
    errors = []
    old = model == 'old'
    prefix = "The Wind Waker for the Old 3DS. New 3DS: no." if old else "The Wind Waker for the New 3DS. New 3DS: yes."
    if not log.startswith(prefix):
        errors.append("no physical " + ("Old" if old else "New") + " 3DS identification")
    if "test passed:" not in log or "STOPPED:" in log or "test failed:" in log:
        errors.append("test did not finish successfully")
    if "Ground cache audit on" in log:
        errors.append("extra ground traversals enabled for diagnostics")
    if "GPU command audit on" in log:
        errors.append("command copies enabled for diagnostics")
    screens, frames = SCREEN.findall(log), FRAME.findall(log)
    if plan is not None:
        if 'until movie' in plan:
            errors.extend(check_movie(log, plan))
        expected = re.findall(r'^measure\s+(\S+)\s+(\d+)\s*$', plan, re.M)
        if [(s[0], s[1]) for s in frames] != expected:
            errors.append("sample names, order or step counts differ from the plan")
    if not screens or len(screens) != len(frames):
        errors.append("missing or incomplete screen measurements")
    rows = []
    for (name, shown, duration, fps, repeats), (sample, steps, stage, late, lost) in zip(screens, frames):
        seconds = float(duration)
        rate = int(shown) / seconds if seconds else 0
        if name != sample or repeats != late:
            errors.append(f"{name}: inconsistent sample labels or counters")
        if abs(rate - float(fps)) > 0.02 or abs(rate - 59.83) > 0.05 or int(repeats) or int(lost):
            errors.append(f"{name}: missed target")
        rows.append((name, stage, int(steps), int(shown), seconds, rate, int(repeats), int(lost)))
    return rows, errors


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("logs", nargs="+", type=Path)
    parser.add_argument("--model", choices=("old", "new"), default="new")
    parser.add_argument("--plan", type=Path, help="expected explicit measure lines for each log")
    parser.add_argument('--reserve', type=float, help='minimum percentage of time left at every sampled peak')
    parser.add_argument('--require-presented', action='store_true', help='require one timing per new picture with --reserve')
    args = parser.parse_args()
    if args.require_presented and args.reserve is None:
        parser.error('--require-presented needs --reserve')
    if args.reserve is not None and not 0 <= args.reserve < 100:
        parser.error('--reserve must be between 0 (inclusive) and 100 (exclusive)')
    plan = args.plan.read_text() if args.plan else None
    failures = 0
    for path in args.logs:
        log = path.read_text()
        rows, errors = check(log, plan, args.model)
        print(f"{path.name}: {len(rows)} intervals")
        print("sample                 stage         steps  shown   seconds     fps  repeats  lost")
        for name, stage, steps, shown, seconds, rate, repeats, lost in rows:
            print(f"{name:22} {stage:13} {steps:5} {shown:6} {seconds:9.4f} {rate:7.2f} {repeats:8} {lost:5}")
        if args.reserve is not None:
            costs, failures_here = check_reserve(log, args.reserve, args.require_presented)
            print('Renderer peaks cover displayed pictures.' if PRESENTED.search(log) else
                  'Legacy timings sampled once per logic step.')
            errors.extend(failures_here)
            print('sample                 timer     sample mean   p95 ms  peak ms  free at peak')
            for name, key, mean, p95, peak, free in costs:
                samples = f'{mean:11.2f} {p95:8.2f}' if mean is not None else f'{"--":>11} {"--":>8}'
                print(f'{name:22} {key:7} {samples} {peak:8.2f} {free:12.1f}%')
        for error in errors:
            print(f"  FAIL: {error}")
        failures += bool(errors)
    raise SystemExit(int(bool(failures)))
