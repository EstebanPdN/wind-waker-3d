"""Full Wind Waker GameCube disc to one data.waker. Used by the local Forge backend."""
import hashlib
import re
import shutil
import struct
import subprocess
import tempfile
from pathlib import Path

from disc_tools import disc_layout, exact, identity, publish, require

# Identify the executable, not the size of the disc's unused padding.
DOL = {b'GZLE01\0\0': '8d28bab68bb5078c38e43f29206f0bd01f7e7a67',
       b'GZLP01\0\0': '9395f87830261193a3872db4b69f580303f7c4d6'}
MOVIES = {b'/thpdemo/title_loop.thp', b'/thpdemo/end_st_epilogue.thp'}
REGION = 'Use a Wind Waker GameCube ISO, USA (GZLE01) or Europe (GZLP01), revision 0.'


def inspect_disc(f):
    _, files, dol = disc_layout(lambda a, n: exact(f, a, n), identity(f)[2], DOL, REGION)
    disc = exact(f, 0, 8)
    require(dol[1] <= 16 << 20 and hashlib.sha1(exact(f, *dol)).hexdigest() == DOL[disc],
            'The main program does not match the selected disc. ' + REGION)
    paths = {path for _, path, _, size in files if size}
    require(MOVIES <= paths, 'The ISO is missing one or both movies.')
    folders = [f'data{i}/' for i in range(5)] if disc.startswith(b'GZLP') else ['']
    for folder in folders:
        for name in ('bmgres.arc', 'acticon.arc'):
            require(f'/res/Msg/{folder}{name}'.encode() in paths, 'Incomplete language data on this disc.')
    return disc, files


def verify(f, image, disc, files):
    """Walk the rebuilt FST, including folder boundaries, then compare unmodified streams."""
    h = struct.unpack('<8sI8s11I', exact(image, 0, 64))
    count, start, nbytes, names_at, version, total, length = h[3:10]
    require(h[:3] == (b'WW3DSDAT', 1, disc) and version == 3 and h[10:13] == (0, 0, 0x31524B57)
            and length == identity(image)[2] and total == len(files), 'Incomplete data.waker header.')
    require(3 <= count <= 65535 and start == 64 and names_at == 64 + 12 * count and 0 < nbytes <= 1 << 20,
            'Invalid data.waker index.')
    rows = list(struct.iter_unpack('<III', exact(image, start, count * 12)))
    names = exact(image, names_at, nbytes)
    require(rows[0] == (1 << 31, 0, count) and names[:1] == names[-1:] == b'\0', 'Invalid root folder.')
    stack = [(0, count, b'')]
    expected = {i: (p, a, n) for i, p, a, n in files}
    checksum = 2166136261
    for i, (tag, at, size) in enumerate(rows):
        for word in (at, size):
            checksum = (checksum ^ word) * 16777619 & 0xffffffff
        if not i:
            continue
        while stack[-1][1] == i:
            stack.pop()
        k = tag & 0x7fffffff
        require(0 < k < nbytes and names[k-1] == 0 and names[k], 'Invalid name offset.')
        path = stack[-1][2] + b'/' + names[k:names.index(0, k)]
        if tag >> 31:
            require(at == stack[-1][0] and i < size <= stack[-1][1], 'Invalid directory in data.waker.')
            stack.append((i, size, path))
            continue
        require(at >= names_at + nbytes and not at % 512 and size and at + size <= length, 'Invalid resource extent.')
        if i == count - 1:
            require(path == b'/native/parts.bin', 'Missing native resources.')
            magic, fmt, parts, n, _ = struct.unpack('<4sHHII', exact(image, at, 16))
            require(magic == b'WPRT' and fmt == version and n == size and parts == (60 if disc[3:4] == b'P' else 56),
                    'Invalid native resource table.')
            entries = struct.iter_unpack('<28sI', exact(image, at + 16, 32 * parts))
            for label, offset in entries:
                require(label[0] and not label[-1] and offset % 128 == 0 and 16 + 32 * parts <= offset < n,
                        'Invalid native resource alignment.')
            continue
        require(i in expected and expected[i][0] == path, 'The output does not match the original file tree.')
        _, source, original = expected.pop(i)
        if path.endswith((b'.thp', b'.afc', b'.aw', b'.adp')):
            require(size == original, 'Stream length mismatch.')
            for pos in range(0, size, 1 << 20):
                chunk = min(size - pos, 1 << 20)
                require(exact(f, source + pos, chunk) == exact(image, at + pos, chunk), 'Stream readback failed.')
    require(not expected and checksum == h[13], 'Game file index checksum mismatch.')


def convert(source, output, report):
    engine = Path(__file__).with_name('wwconvert')
    report('Checking the disc and its file table', 1)
    with source.open('rb') as f:
        original = identity(f)
        disc, files = inspect_disc(f)
        require(shutil.disk_usage(output.parent).free >= 1500 * 1024 * 1024, 'The conversion needs 1.5 GB free.')
        region = 'USA' if disc[3:4] == b'E' else 'Europe'
        with tempfile.TemporaryDirectory(dir=output.parent, prefix='.forge-waker-') as directory:
            image = Path(directory) / 'data.waker'
            with subprocess.Popen([engine, 'pack', source, image, 'all'], stdout=subprocess.PIPE,
                                  stderr=subprocess.STDOUT, encoding='utf-8', errors='replace') as proc:
                problem = None
                for line in proc.stdout:
                    match = re.match(r'\s*(\d+) %', line)
                    if match:
                        report('Converting game data · ' + region, 2 + 92 * int(match[1]) // 100)
                    elif line.strip() and not problem:
                        problem = line.strip()[:170]
            require(proc.returncode == 0, problem or 'Could not convert the game data.')
            report('Checking models, audio and both movies', 96)
            with image.open('rb') as data:
                verify(f, data, disc, files)
            with source.open('rb') as check:
                require(identity(f) == original == identity(check), 'The ISO changed during conversion.')
            report('Saving data.waker', 99)
            publish(image, output)
            return 'PAL' if disc.startswith(b'GZLP') else 'USA'
