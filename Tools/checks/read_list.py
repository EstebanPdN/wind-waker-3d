#!/usr/bin/env python3
"""Reads the GPU lists that the port saves (plan word "lists", or a stopped GPU) and says what each drawing asks for.

read_list.py <list.bin> [first drawing [last]]    every register each drawing changes
read_list.py --check <list.bin>...                only what the GPU does not take well
"""
import struct
import sys

NAMES = {0x40: 'cull', 0x41: 'view w/2', 0x42: '2/w', 0x43: 'view h/2', 0x44: '2/h', 0x4D: 'depth scale', 0x4E: 'depth offset', 0x4F: 'outputs', 0x61: 'scissor', 0x65: 'scissor mode',
         0x66: 'scissor a', 0x67: 'scissor b', 0x68: 'view at', 0x6D: 'depth map', 0x6E: 'size', 0x80: 'units', 0x82: 'size0', 0x83: 'filter0', 0x84: 'lod0', 0x85: 'image0', 0x8E: 'format0', 0x92: 'size1',
         0x93: 'filter1', 0x94: 'lod1', 0x95: 'image1', 0x96: 'format1', 0x9A: 'size2', 0x9B: 'filter2', 0x9C: 'lod2', 0x9D: 'image2', 0x9E: 'format2', 0xE0: 'fog mode', 0xE1: 'fog colour',
         0x100: 'operation', 0x101: 'blend', 0x102: 'logic', 0x103: 'blend colour', 0x104: 'alpha test', 0x105: 'stencil', 0x106: 'stencil op', 0x107: 'depth test', 0x110: 'invalidate', 0x111: 'flush',
         0x112: 'colour read', 0x113: 'colour write', 0x114: 'depth read', 0x115: 'depth write', 0x116: 'depth format', 0x117: 'colour format', 0x118: 'early depth', 0x11C: 'depth at', 0x11D: 'colour at',
         0x11E: 'picture size', 0x200: 'arrays at', 0x201: 'formats', 0x202: 'formats', 0x227: 'indices', 0x228: 'count', 0x229: 'geometry', 0x22A: 'first', 0x22D: 'post vertex', 0x22E: 'DRAW arrays',
         0x22F: 'DRAW elements', 0x25E: 'primitive', 0x25F: 'restart', 0x2B0: 'booleans', 0x2BA: 'entry', 0x2BB: 'order', 0x2BC: 'order', 0x2BD: 'output mask', 0x2BF: 'shader end'}
for s in range(6):
    base = [0xC0, 0xC8, 0xD0, 0xD8, 0xF0, 0xF8][s]
    for k, n in enumerate(('sources', 'operands', 'combine', 'constant', 'scale')):
        NAMES[base + k] = f'stage{s} {n}'
BITS = {0: 32, 1: 24, 2: 16, 3: 16, 4: 16, 5: 16, 6: 16, 7: 8, 8: 8, 9: 8, 10: 4, 11: 4, 12: 4, 13: 8}


def commands(words, faults=None):
    at = 0
    finalized = False
    while at + 1 < len(words):
        value, head = words[at], words[at + 1]
        reg, mask, extra, each = head & 0xFFFF, head >> 16 & 15, head >> 20 & 0xFF, head >> 31
        end = at + 2 + extra + (extra & 1)
        if end > len(words):
            message = (f'  incomplete command at word {at}, register {reg:#05x}: '
                       f'expected {extra} more values and {extra & 1} padding, found {len(words) - at - 2} words')
            if faults is None:
                raise ValueError(message)
            faults.append(message)
            return
        finalized = reg == 0x10 and mask == 15 and value == 0x12345678 and not extra
        yield at, reg, mask, value
        for i in range(extra):
            yield at, reg + (i + 1) * each, mask, words[at + 2 + i]
        at = end
    if faults is not None and (not finalized or at != len(words)):
        faults.append(f'  no final command at the end of the list ({len(words)} words)')


def real(v):  # The PICA's 24-bit number
    sign, exponent, rest = v >> 23 & 1, v >> 16 & 127, v & 0xFFFF
    x = 0.0 if not v & 0x7FFFFF else (1 + rest / 65536) * 2.0 ** (exponent - 63)
    return -x if sign else x


def inside(address, size):
    return 0x18000000 <= address and address + size <= 0x18600000 or 0x20000000 <= address and address + size <= 0x30000000


class List:
    def __init__(self, path):
        with open(path, 'rb') as source:
            data = source.read()
        self.faults = []
        self.reg, self.uniforms, self.pending, self.wide, self.slot = {}, {}, [], False, 0
        if len(data) < 8:
            self.address, self.words = 0, ()
            self.faults.append('  missing list header')
            return
        self.address, count = struct.unpack_from('<II', data)
        if len(data) != 8 + count * 4:
            self.faults.append(f'  file size mismatch: expected {count * 4} bytes after header, found {len(data) - 8}')
            count = min(count, (len(data) - 8) // 4)
        self.words = struct.unpack_from(f'<{count}I', data, 8)

    def fault(self, draw, text):
        self.faults.append(f'  drawing {draw}: {text}')

    def check(self, draw, reg):
        r = self.reg
        if not r.get(0x228):
            self.fault(draw, 'no vertices')
        base = r.get(0x200, 0) * 8
        if reg == 0x22F:
            wide = r.get(0x227, 0) >> 31
            at = base + (r.get(0x227, 0) & 0xFFFFFFF)
            if not inside(at, r.get(0x228, 0) * (2 if wide else 1)):
                self.fault(draw, f'indices at {at:08x}')
            if wide and at & 1:
                self.fault(draw, 'odd indices')
        for i in range(12):
            if r.get(0x205 + 3 * i, 0) >> 28 and not inside(base + r.get(0x203 + 3 * i, 0), 1):
                self.fault(draw, f'vertices at {base + r.get(0x203 + 3 * i, 0):08x}')
        if r.get(0x228, 0) % 3 and (r.get(0x25E, 0) >> 8 & 3) in (0, 3):
            self.fault(draw, f"{r.get(0x228)} vertices are not triangles")
        for u, (size, address, form) in enumerate(((0x82, 0x85, 0x8E), (0x92, 0x95, 0x96), (0x9A, 0x9D, 0x9E))):
            if not r.get(0x80, 0) >> u & 1:
                continue
            w, h, a, f = r.get(size, 0) >> 16, r.get(size, 0) & 0xFFFF, r.get(address, 0) * 8, r.get(form, 0) & 15
            if not all(8 <= x <= 1024 and x & (x - 1) == 0 for x in (w, h)) or f > 13 or not inside(a, w * h * BITS.get(f, 32) // 8) or a & 127:
                self.fault(draw, f'image {u}: {w}x{h} format {f} at {a:08x}')
            if BITS.get(f) == 4 and 0x18000000 <= a < 0x18600000:
                self.fault(draw, f'image {u}: four bits a texel in the GPU\'s own memory, {a:08x}')
        for n, v in self.uniforms.items():
            if any(x & 0x7F0000 == 0x7F0000 for x in v):
                self.fault(draw, f'constant c{n} is not a number: {[f"{x:06x}" for x in v]}')

    def run(self, show=None):
        draw, changed = 0, []
        for at, reg, mask, value in commands(self.words, self.faults):
            if mask != 15:
                keep = sum(0xFF << 8 * k for k in range(4) if not mask >> k & 1)
                value = value & ~keep | self.reg.get(reg, 0) & keep
            if reg == 0x2C0:
                self.slot, self.wide, self.pending = value & 0xFF, bool(value >> 31), []
            elif 0x2C1 <= reg <= 0x2C8:
                self.pending.append(value)
                if len(self.pending) == (4 if self.wide else 3):
                    p = self.pending
                    if self.wide:
                        v = [struct.unpack('<f', struct.pack('<I', x))[0] for x in p][::-1]
                        raw = [0x7F0000 if x >> 23 & 255 == 255 else 0 for x in p][::-1]
                    else:
                        raw = [p[2] & 0xFFFFFF, p[2] >> 24 | (p[1] & 0xFFFF) << 8, p[1] >> 16 | (p[0] & 0xFF) << 16, p[0] >> 8]
                        v = [real(x) for x in raw]
                    self.uniforms[self.slot] = raw
                    changed.append(f'c{self.slot} = ' + ' '.join(f'{x:.5g}' for x in v))
                    self.slot, self.pending = self.slot + 1, []
            else:
                if self.reg.get(reg) != value and reg not in (0x22E, 0x22F):
                    changed.append(f'{NAMES.get(reg, f"{reg:03x}")} {value:08x}')
                self.reg[reg] = value
            if reg in (0x22E, 0x22F):
                self.check(draw, reg)
                if show and show[0] <= draw <= show[1]:
                    print(f'--- drawing {draw} at word {at}, {self.reg.get(0x228)} vertices')
                    print('    ' + '; '.join(changed))
                changed = []
                draw += 1
        if len(self.words) % 4:
            self.faults.append('  the list is not a whole number of sixteen bytes')
        return draw


if __name__ == '__main__':
    if sys.argv[1] == '--check':
        failed = False
        # Parts 10..15 are pre-submit copies on an audit mismatch. They must
        # start with the state before the corresponding live part.
        previous = {}
        for path in sorted(sys.argv[2:]):
            one = List(path)
            prefix, _, suffix = path.rpartition('-')
            part = int(suffix[:-4]) if suffix[:-4].isdigit() else 0
            if part % 10:
                prior = part - 1
                one.reg.update(previous.get((prefix, prior), previous.get((prefix, prior % 10), {})))
            print(f'{path}: {one.run()} drawings, {len(one.words)} words, {len(one.faults)} faults')
            previous[prefix, part] = one.reg
            print('\n'.join(one.faults[:20]), end='\n' if one.faults else '')
            failed |= bool(one.faults)
        sys.exit(int(failed))
    else:
        first = int(sys.argv[2]) if len(sys.argv) > 2 else 0
        last = int(sys.argv[3]) if len(sys.argv) > 3 else 1 << 30
        prefix, _, suffix = sys.argv[1].rpartition('-')
        one, part = List(sys.argv[1]), int(suffix[:-4])
        for n in range(part % 10):
            try:
                before = List(f'{prefix}-{10 + n if part >= 10 else n}.bin')
            except FileNotFoundError:
                before = List(f'{prefix}-{n}.bin')
            before.reg.update(one.reg)
            before.run()
            one.reg.update(before.reg)
        one.run((first, last))
        print('\n'.join(one.faults))
