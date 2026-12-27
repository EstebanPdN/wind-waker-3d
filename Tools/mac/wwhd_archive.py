#!/usr/bin/env python3
"""Opens the Wii U version's archives: Yaz0 packing, SARC folders (nested), AAMP tables of parameters.

python3 -I Tools/mac/wwhd_archive.py list FILE...           every file inside, with nested archives opened
python3 -I Tools/mac/wwhd_archive.py get FILE TEXT OUTPUT   those whose path holds TEXT
"""
import struct
import sys
from pathlib import Path


def yaz0(d):
    if d[:4] != b'Yaz0':
        return d
    size = struct.unpack_from('>I', d, 4)[0]
    out, at = bytearray(), 16
    while len(out) < size:
        code = d[at]
        at += 1
        for bit in range(8):
            if len(out) >= size:
                break
            if code & 0x80 >> bit:
                out.append(d[at])
                at += 1
            else:
                a, b = d[at], d[at + 1]
                at += 2
                back = ((a & 15) << 8 | b) + 1
                n = a >> 4
                if n:
                    n += 2
                else:
                    n = d[at] + 18
                    at += 1
                start = len(out) - back
                if back >= n:
                    out += out[start:start + n]
                else:
                    for k in range(n):
                        out.append(out[start + k])
    return bytes(out[:size])


def sarc(d):
    """name -> bytes"""
    e = '>' if d[6:8] == b'\xFE\xFF' else '<'
    data = struct.unpack_from(e + 'I', d, 12)[0]
    count = struct.unpack_from(e + 'H', d, 0x1A)[0]
    names = 0x20 + 16 * count + 8
    files = {}
    for n in range(count):
        code, attr, start, end = struct.unpack_from(e + 'IIII', d, 0x20 + 16 * n)
        at = names + (attr & 0xFFFFFF) * 4
        name = d[at:d.index(b'\0', at)].decode('latin1') if attr >> 24 else f'{code:08x}'
        files[name] = d[data + start:data + end]
    return files


def walk(d, path=''):
    d = yaz0(d)
    if d[:4] == b'SARC':
        for name, part in sarc(d).items():
            yield from walk(part, f'{path}/{name}')
    else:
        yield path, d


if __name__ == '__main__':
    if sys.argv[1] == 'list':
        for f in sys.argv[2:]:
            for name, d in walk(Path(f).read_bytes(), Path(f).name):
                print(len(d), d[:4], name)
    else:
        for name, d in walk(Path(sys.argv[2]).read_bytes(), Path(sys.argv[2]).name):
            if sys.argv[3] in name:
                out = Path(sys.argv[4]) / name
                out.parent.mkdir(parents=True, exist_ok=True)
                out.write_bytes(d)
                print(len(d), out)
