#!/usr/bin/env python3
"""Images out of the Wii U version's FRES files, as PNG.

python3 -I Tools/mac/wwhd_image.py FILE.bfres                  the names, sizes and formats
python3 -I Tools/mac/wwhd_image.py FILE.bfres NAME OUTPUT.png  one of them, its largest level

Nothing that this reads belongs in a public build.
"""
import struct
import sys
from pathlib import Path

import numpy as np

BYTES = {0x1A: 4, 0x31: 8, 0x32: 16, 0x33: 16, 0x34: 8, 0x35: 16, 0x07: 2, 0x08: 2, 0x01: 1}


def images(d):
    """name -> where its header lies"""
    u = lambda at: struct.unpack_from('>I', d, at)[0]
    to = lambda at: at + struct.unpack_from('>i', d, at)[0] if u(at) else 0
    group = to(0x24)
    for n in range(1, u(group + 4) + 1 if group else 1):
        e = group + 8 + 16 * n
        name = to(e + 8)
        yield d[name:d.index(b'\0', name)].decode('latin1'), to(e + 12)


def places(width, height, pitch, size, swizzle):
    """Where each element lies in an image of macro tiles (tile mode 4)."""
    y, x = np.mgrid[0:height, 0:width]
    bit = lambda v, n: v >> n & 1
    order = {1: ((x, 0), (x, 1), (x, 2), (y, 1), (y, 0), (y, 2)), 2: ((x, 0), (x, 1), (x, 2), (y, 0), (y, 1), (y, 2)),
             4: ((x, 0), (x, 1), (y, 0), (x, 2), (y, 1), (y, 2)), 8: ((x, 0), (y, 0), (x, 1), (x, 2), (y, 1), (y, 2)),
             16: ((y, 0), (x, 0), (x, 1), (x, 2), (y, 1), (y, 2))}[size]
    inside = sum(bit(v, n) << k for k, (v, n) in enumerate(order)) * size
    pipe = bit(y, 3) ^ bit(x, 3)
    bank = (bit(y, 5) ^ bit(x, 3)) | (bit(y, 4) ^ bit(x, 4)) << 1
    both = (pipe + 2 * bank) ^ (swizzle >> 8 & 7)
    tile = 512 * size * (x // 32 + pitch // 32 * (y // 16))
    total = inside + (tile >> 3)
    return (total & 255) | (both & 1) << 8 | (both >> 1) << 9 | (total & ~255) << 3


def colours(block):
    """BC1: eight bytes for 4 x 4 pixels"""
    a, b = (block[..., 0].astype(int) | block[..., 1].astype(int) << 8), (block[..., 2].astype(int) | block[..., 3].astype(int) << 8)
    full = lambda c: np.stack([(c >> 11) * 255 // 31, (c >> 5 & 63) * 255 // 63, (c & 31) * 255 // 31, np.full_like(c, 255)], -1)
    p, q, four = full(a), full(b), (a > b)[..., None]
    third = np.where(four, (2 * p + q) // 3, (p + q) // 2)
    last = np.where(four, (p + 2 * q) // 3, 0)
    table = np.stack([p, q, third, last], -2)
    bits = sum(block[..., 4 + n].astype(np.int64) << 8 * n for n in range(4))
    index = np.stack([bits >> 2 * n & 3 for n in range(16)], -1)
    return np.take_along_axis(table, index[..., None], -2)


def read(d, at):
    dim, width, height, depth, levels, form, aa, use, size, _, _, _, mode, swizzle, _, pitch = struct.unpack_from('>16I', d, at + 4)
    data = at + 0xB0 + struct.unpack_from('>i', d, at + 0xB0)[0]
    step = 4 if form & 0x3F in (0x31, 0x32, 0x33, 0x34, 0x35) else 1
    each, w, h = BYTES[form & 0x3F], (width + step - 1) // step, (height + step - 1) // step
    if mode != 4:
        raise SystemExit(f'tile mode {mode}: not written')
    raw = np.frombuffer(d, np.uint8, size, data)
    e = raw[places(w, h, pitch, each, swizzle)[..., None] + np.arange(each)]
    if form & 0x3F == 0x1A:
        return e
    if form & 0x3F == 0x31:
        c = colours(e)
    elif form & 0x3F == 0x33:
        c = colours(e[..., 8:])
    else:
        raise SystemExit(f'format {form:#x}: not written')
    return c.reshape(h, w, 4, 4, 4).transpose(0, 2, 1, 3, 4).reshape(h * 4, w * 4, 4)[:height, :width].astype(np.uint8)


if __name__ == '__main__':
    d = Path(sys.argv[1]).read_bytes()
    for name, at in images(d):
        head = struct.unpack_from('>16I', d, at + 4)
        if len(sys.argv) < 3:
            print(name, f'{head[1]} x {head[2]}, format {head[5]:#x}, tiles {head[12]}, levels {head[4]}')
        elif name == sys.argv[2]:
            from PIL import Image
            Image.fromarray(read(d, at)).save(sys.argv[3])
