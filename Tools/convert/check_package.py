"""Verify the local Forge backend against an existing ISO and matching data.waker.

Pass --repack to run a second conversion in temporary storage and compare every byte.
"""
from pathlib import Path
import argparse
import filecmp
import hashlib
import json
import subprocess
import sys
import tempfile


def exercise(backend, iso, package, region):
    def convert(source, target, success):
        args = [backend / 'python/bin/python3', '-IB', backend / 'cartridge.py',
                'windwaker', source, target, '--progress-json']
        child = subprocess.run(args, capture_output=True, text=True, timeout=1800)
        if (child.returncode == 0) != success:
            raise ValueError((child.stderr or child.stdout)[-500:])
        events = [json.loads(line) for line in child.stdout.splitlines()]
        if not events or events[-1]['event'] != ('complete' if success else 'error'):
            raise ValueError('Missing converter completion or error event')
        if success:
            values = [e['completed'] for e in events if e['event'] == 'progress']
            if not values or sorted(values) != values or values[-1] != 99:
                raise ValueError('Invalid progress sequence')
            event = events[-1]
            if (event.get('region'), event['output'], event['bytes']) != (region, str(target), package.stat().st_size):
                raise ValueError('Wrong edition or output in completion event')

    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        damaged, output = root / 'bad.iso', root / 'data.waker'
        with iso.open('rb') as f:
            header = f.read(0x440)
        for data in [b'bad', bytes(0x440), header[:7] + b'\1' + header[8:], header]:
            damaged.write_bytes(data)
            convert(damaged, output, False)
            if output.exists():
                raise ValueError('A failed conversion left an output')
        output.write_bytes(b'existing file')
        convert(iso, output, False)
        if output.read_bytes() != b'existing file':
            raise ValueError('An existing output was overwritten')
        output.unlink()
        convert(iso, output, True)
        if not filecmp.cmp(output, package, shallow=False):
            raise ValueError('Repacked file differs')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('iso', type=Path)
    parser.add_argument('package', type=Path)
    parser.add_argument('--app', type=Path, default=Path.home() / 'Applications/Forge 3DS Converter - Wind Waker.app')
    parser.add_argument('--repack', action='store_true')
    args = parser.parse_args()
    backend = args.app.resolve() / 'Contents/Resources/backend'
    subprocess.run(['codesign', '--verify', '--deep', '--strict', args.app], check=True)
    if not filecmp.cmp(Path(__file__).with_name('waker.py'), backend / 'waker.py', shallow=False):
        raise ValueError('The local Forge backend is out of date')
    sys.path.insert(0, str(backend))
    import waker
    with args.iso.open('rb') as source, args.package.open('rb') as image:
        disc, files = waker.inspect_disc(source)
        waker.verify(source, image, disc, files)
        image.seek(0)
        digest = hashlib.file_digest(image, 'sha256').hexdigest()
    if args.repack:
        exercise(backend, args.iso.resolve(), args.package, 'PAL' if disc.startswith(b'GZLP') else 'USA')
    print(disc[:6].decode(), len(files), 'files', args.package.stat().st_size, 'bytes', digest)


if __name__ == '__main__':
    main()
