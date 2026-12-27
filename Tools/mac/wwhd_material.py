#!/usr/bin/env python3
"""The settings of the Wii U version's materials, out of a FRES file.

python3 -I Tools/mac/wwhd_material.py FILE.bfres [MODEL [TEXT]]     every material, with the settings whose name holds TEXT
"""
import struct
import sys
from pathlib import Path


class Fres:
    def __init__(self, d):
        self.d = d
        assert d[:4] == b'FRES'

    def u32(self, at):
        return struct.unpack_from('>I', self.d, at)[0]

    def to(self, at):
        v = struct.unpack_from('>i', self.d, at)[0]
        return at + v if v else 0

    def text(self, at):
        return self.d[at:self.d.index(b'\0', at)].decode('latin1') if at else ''

    def group(self, at):
        if not at:
            return
        for n in range(1, self.u32(at + 4) + 1):
            e = at + 8 + 16 * n
            yield self.text(self.to(e + 8)), self.to(e + 12)

    def models(self):
        return self.group(self.to(0x20))

    def materials(self, model):
        return self.group(self.to(model + 0x18))

    def settings(self, material):
        """name -> numbers"""
        data = self.to(material + 0x3C)
        out = {}
        for name, p in self.group(self.to(material + 0x38)):
            kind, size, at = struct.unpack_from('>BBH', self.d, p)
            raw = self.d[data + at:data + at + size]
            out[name] = struct.unpack(f'>{size // 4}f', raw) if kind >= 12 else struct.unpack(f'>{size // 4}i', raw)
        return out

    def textures(self, material):
        """The images' names, in the order of the units"""
        at, n = self.to(material + 0x28), self.d[material + 0x10]
        return [self.text(self.to(at + 8 * k)) for k in range(n)]


if __name__ == '__main__':
    f = Fres(Path(sys.argv[1]).read_bytes())
    for name, m in f.models():
        if len(sys.argv) > 2 and sys.argv[2] not in ('', name):
            continue
        print(name)
        for material, at in f.materials(m):
            print(' ', material, ' '.join(f.textures(at)))
            for k, v in f.settings(at).items():
                if len(sys.argv) < 4 or any(t in k for t in sys.argv[3].split(',')):
                    print('     ', k, *(f'{x:.4g}' for x in v))
