#!/usr/bin/env python3
"""The colours and lights of the Wii U version's scenes (stage.dzs) beside those of the GameCube disc.

python3 -I Tools/mac/wwhd_stage.py CONTENT/Common            the chunks of every Stage and how they differ in size
python3 -I Tools/mac/wwhd_stage.py CONTENT/Common SCENE      the palettes of one scene in full
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from wwhd_archive import sarc, yaz0  # noqa: E402


def embedded(d):
    """name -> bytes of the files a FRES holds (its twelfth group)"""
    if d[:4] != b'FRES':
        return {}
    at = 0x20 + 4 * 11
    group = struct.unpack_from('>i', d, at)[0]
    if not group:
        return {}
    group += at
    out = {}
    for n in range(1, struct.unpack_from('>I', d, group + 4)[0] + 1):
        node = group + 8 + 16 * n
        name, data = struct.unpack_from('>ii', d, node + 8)
        name += node + 8
        data += node + 12
        start, size = struct.unpack_from('>iI', d, data)
        out[d[name:d.index(b'\0', name)].decode('latin1')] = d[data + start:data + start + size]
    return out


def chunks(d):
    out = {}
    for n in range(struct.unpack_from('>I', d)[0]):
        tag, count, at = struct.unpack_from('>4sII', d, 4 + 12 * n)
        out[tag.decode('latin1')] = (count, d[at:])
    return out


def scenes(common):
    for f in sorted((common / 'Stage').glob('*_Stage.szs')):
        yield f.name[:-10], f.read_bytes()
    for pack in ('first_szs_permanent', 'szs_permanent0', 'szs_permanent1', 'szs_permanent2'):
        for name, d in sarc((common / f'Pack/{pack}.pack').read_bytes()).items():
            if name.endswith('_Stage.szs'):
                yield name[:-10], d


def stage(d):
    for name, part in sarc(yaz0(d)).items():
        files = embedded(part)
        if 'stage.dzs' in files:
            return files['stage.dzs']


if __name__ == '__main__':
    for name, d in scenes(Path(sys.argv[1])):
        if len(sys.argv) > 2 and name != sys.argv[2]:
            continue
        s = stage(d)
        if s is None:
            print(name, 'no stage.dzs')
            continue
        c = chunks(s)
        print(name, len(s), ' '.join(f'{k}:{v[0]}' for k, v in c.items()))
        if len(sys.argv) > 2:
            for tag, size in (('EnvR', 8), ('Colo', 12), ('Pale', 44), ('Virt', 36)):
                for n in range(c.get(tag, (0,))[0]):
                    print(tag, n, c[tag][1][n * size:(n + 1) * size].hex(' '))
