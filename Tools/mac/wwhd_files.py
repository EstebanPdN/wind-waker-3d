#!/usr/bin/env python3
"""Reads files out of the owner's own Wii U disc image, for the HD mode's colours, lights and images.

python3 -I Tools/mac/wwhd_files.py DISC.wux KEYS list [TEXT]
python3 -I Tools/mac/wwhd_files.py DISC.wux KEYS get OUTPUT_FOLDER TEXT...

KEYS is any text file of the owner's with the needed keys as 32 hexadecimal digits; the right ones are found by trying.
No key is part of this project, and nothing that this reads belongs in a public build.
"""
import re
import struct
import sys
from pathlib import Path

from cryptography.hazmat.primitives.ciphers import Cipher, algorithms, modes

SECTOR = 0x8000


def cbc(key, iv, data):
    d = Cipher(algorithms.AES(key), modes.CBC(iv)).decryptor()
    return d.update(data) + d.finalize()


class Disc:
    def __init__(self, path):
        self.f = open(path, 'rb')
        magic, _, self.sector, _, self.size = struct.unpack('<4sIIIQ', self.f.read(24))
        if magic != b'WUX0':
            raise SystemExit('not a WUX image')
        count = (self.size + self.sector - 1) // self.sector
        self.f.seek(0x20)
        self.table = struct.unpack(f'<{count}I', self.f.read(4 * count))
        self.start = (0x20 + 4 * count + self.sector - 1) // self.sector * self.sector

    def read(self, at, size):
        out = bytearray()
        while size:
            n, inside = divmod(at, self.sector)
            part = min(size, self.sector - inside)
            self.f.seek(self.start + self.table[n] * self.sector + inside)
            out += self.f.read(part)
            at += part
            size -= part
        return bytes(out)


class Volume:
    def __init__(self, disc, base, key):
        self.disc, self.key = disc, key
        head = disc.read(base, 0x60)
        size, sector = struct.unpack_from('>II', head, 0x14)
        self.base = base
        fst = cbc(key, bytes(16), disc.read(base + sector * SECTOR, (size + 15) & ~15))
        magic, self.factor, clusters = struct.unpack_from('>4sII', fst)
        if magic != b'FST\0':
            raise ValueError('wrong key')
        self.clusters = [struct.unpack_from('>II8xIB', fst, 0x20 + 0x20 * n) for n in range(clusters)]
        table = 0x20 + 0x20 * clusters
        count = struct.unpack_from('>I', fst, table + 8)[0]
        names = table + 16 * count
        self.files, folders = {}, []
        for n in range(1, count):
            while folders and n >= folders[-1][0]:
                folders.pop()
            kind, offset, length, _, cluster = struct.unpack_from('>IIIHH', fst, table + 16 * n)
            at = names + (kind & 0xFFFFFF)
            name = fst[at:fst.index(b'\0', at)].decode('latin1')
            if kind >> 24 & 1:
                folders.append((length, name))
            else:
                self.files['/'.join([f[1] for f in folders] + [name])] = (offset * self.factor, length, cluster)

    def read(self, name):
        offset, size, cluster = self.files[name]
        start, _, _, mode = self.clusters[cluster]
        base = self.base + start * SECTOR
        out = bytearray()
        if mode == 2:
            block, inside = divmod(offset, 0xFC00)
            while len(out) < size:
                raw = self.disc.read(base + block * 0x10000, 0x10000)
                hashes = cbc(self.key, bytes(16), raw[:0x400])
                iv = hashes[block % 16 * 20:][:16]
                out += cbc(self.key, iv, raw[0x400:])[inside:]
                block, inside = block + 1, 0
        else:
            first = offset // 16 * 16
            iv = self.disc.read(base + first - 16, 16) if first else struct.pack('>H14x', cluster)
            out += cbc(self.key, iv, self.disc.read(base + first, (offset - first + size + 15) & ~15))[offset - first:]
        return bytes(out[:size])


def open_game(path, keys):
    disc = Disc(path)
    found = {bytes.fromhex(k) for k in re.findall(r'(?<![0-9A-Fa-f])[0-9A-Fa-f]{32}(?![0-9A-Fa-f])', keys)}
    found |= {bytes(int(x, 16) for x in re.findall(r'0x([0-9A-Fa-f]{2})', m)) for m in re.findall(r'(?:0x[0-9A-Fa-f]{2}\s*,\s*){15}0x[0-9A-Fa-f]{2}', keys)}
    sector = disc.read(3 * SECTOR, SECTOR)
    for key in found:
        head = cbc(key, bytes(16), sector)
        if head[:4] == b'\xCC\xA6\xE6\x7B':
            break
    else:
        raise SystemExit('no key of this disc')
    parts = [(head[0x800 + 0x80 * n:][:2], struct.unpack_from('>I', head, 0x820 + 0x80 * n)[0] * SECTOR) for n in range(struct.unpack_from('>I', head, 0x1C)[0])]
    info = Volume(disc, next(at for name, at in parts if name == b'SI'), key)
    game, at = next((n, at) for n, (name, at) in enumerate(parts) if name == b'GM')
    ticket = info.read(f'{game:02x}/title.tik')
    for common in found:
        try:
            return Volume(disc, at, cbc(common, ticket[0x1DC:0x1E4] + bytes(8), ticket[0x1BF:0x1CF]))
        except ValueError:
            pass
    raise SystemExit('no key of this title')


if __name__ == '__main__':
    volume = open_game(sys.argv[1], Path(sys.argv[2]).read_text('latin1'))
    if sys.argv[3] == 'list':
        for name, (_, size, _) in volume.files.items():
            if len(sys.argv) < 5 or sys.argv[4] in name:
                print(size, name)
    else:
        for name in volume.files:
            if any(t in name for t in sys.argv[5:]):
                out = Path(sys.argv[4]) / name
                out.parent.mkdir(parents=True, exist_ok=True)
                out.write_bytes(volume.read(name))
