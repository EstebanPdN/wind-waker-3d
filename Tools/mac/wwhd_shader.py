#!/usr/bin/env python3
"""Shows what a pixel shader of the Wii U version works out, with the names of its settings.

python3 -I Tools/mac/wwhd_shader.py FILE.sharcfb            the programs inside, and which settings each one reads
python3 -I Tools/mac/wwhd_shader.py FILE.sharcfb N          program N, step by step
"""
import struct
import sys
from pathlib import Path

OP2 = {0: 'ADD', 1: 'MUL', 2: 'MUL_IEEE', 3: 'MAX', 4: 'MIN', 5: 'MAX_DX', 6: 'MIN_DX', 8: 'SETE', 9: 'SETGT', 10: 'SETGE', 11: 'SETNE',
       12: 'SETE_DX', 13: 'SETGT_DX', 14: 'SETGE_DX', 15: 'SETNE_DX', 16: 'FRACT', 17: 'TRUNC', 18: 'CEIL', 19: 'RNDNE', 20: 'FLOOR',
       25: 'MOV', 26: 'NOP', 32: 'PRED_SETE', 33: 'PRED_SETGT', 34: 'PRED_SETGE', 35: 'PRED_SETNE', 44: 'KILLE', 45: 'KILLGT', 46: 'KILLGE',
       0x50: 'DOT4', 0x51: 'DOT4_IEEE', 0x52: 'CUBE', 0x53: 'MAX4', 0x61: 'EXP', 0x62: 'LOG_CLAMPED', 0x63: 'LOG', 0x64: 'RCP_CLAMPED',
       0x65: 'RCP_FF', 0x66: 'RCP', 0x67: 'RSQ_CLAMPED', 0x68: 'RSQ_FF', 0x69: 'RSQ', 0x6A: 'SQRT', 0x6E: 'SIN', 0x6F: 'COS'}
OP3 = {0xC: 'MUL_LIT', 0x10: 'MULADD', 0x11: 'MULADD_x2', 0x12: 'MULADD_x4', 0x13: 'MULADD_/2', 0x14: 'MULADD_IEEE', 0x18: 'CNDE', 0x19: 'CNDGT', 0x1A: 'CNDGE'}


class Program:
    def __init__(self, d, at):
        self.kind = struct.unpack_from('<I', d, at + 4)[0]
        self.d, self.base = d, at + 0x10
        self.names = {}
        if self.kind > 1:
            return
        w = lambda o: struct.unpack_from('<I', d, self.base + o)[0]
        text = lambda o: d[self.base + o:d.index(b'\0', self.base + o)].decode('latin1')
        o = 0xA4 if self.kind else 0xD0         # 41 registers of a pixel program, 52 of one for vertices
        self.size, self.code = w(o), w(o + 4)
        self.blocks = [(text(w(p)), w(p + 4), w(p + 8)) for p in range(w(o + 0x10), w(o + 0x10) + 12 * w(o + 0xC), 12)]
        for k in range(w(o + 0x14)):
            name, kind, count, offset, block = (w(w(o + 0x18) + 20 * k + 4 * i) for i in range(5))
            rows = {0x4: 1, 0x9: 1, 0xA: 1, 0xB: 1}.get(kind, 4)
            self.names.setdefault((block, offset), (text(name), kind, count))
        self.samplers = [(text(w(p)), w(p + 8)) for p in range(w(o + 0x30), w(o + 0x30) + 12 * w(o + 0x2C), 12)]
        if not self.kind:
            self.inputs = [(text(w(p)), w(p + 12)) for p in range(w(o + 0x38), w(o + 0x38) + 16 * w(o + 0x34), 16)]

    def name(self, block, row, chan):
        at = 4 * row + chan
        best = max((o for b, o in self.names if b == block and o <= at), default=None)
        if best is None:
            return f'b{block}[{row}].{"xyzw"[chan]}'
        n = self.names[block, best][0]
        return f'{n}+{at - best}' if at - best else n

    def show(self):
        code = struct.unpack_from(f'<{self.size // 4}I', self.d, self.base + self.code)
        at = 0
        while True:
            a, b = code[at], code[at + 1]
            at += 2
            if b >> 29 & 1:
                n = (b >> 18 & 127) + 1
                banks = [(a >> 22 & 15, (b >> 2 & 255) * 16), (a >> 26 & 15, (b >> 10 & 255) * 16)]
                print('ALU', {8: '', 9: 'PUSH', 10: 'POP', 11: 'POP2', 15: 'ELSE'}.get(b >> 26 & 15, b >> 26 & 15))
                self.alu(code, (a & 0x3FFFFF) * 2, n, banks)
                continue
            inst = b >> 23 & 127
            if inst == 1:
                self.fetch(code, (a * 2), (b >> 10 & 7) + 1 + (b >> 19 & 1) * 8)
            elif inst in (0x27, 0x28):
                print('EXPORT', {0: 'pixel', 1: 'pos', 2: 'param'}[a >> 13 & 3], a & 8191, f'R{a >> 15 & 127}.' + ''.join('xyzw01?_'[b >> s & 7] for s in (0, 3, 6, 9)))
            else:
                print('CF', hex(inst), hex(a), hex(b))
            if b >> 21 & 1:
                break

    def alu(self, code, at, n, banks):
        end = at + 2 * n
        while at < end:
            group, literals = [], 0
            while True:
                a, b = code[at], code[at + 1]
                at += 2
                group.append((a, b))
                for sel, chan in ((a & 511, a >> 10 & 3), (a >> 13 & 511, a >> 23 & 3)) + (((b & 511, b >> 10 & 3),) if b >> 15 & 7 else ()):
                    if sel == 253:
                        literals = max(literals, chan // 2 + 1)
                if a >> 31:
                    break
            lit = code[at:at + 2 * literals]
            at += 2 * literals

            def src(sel, chan, neg, ab=0):
                if sel < 128:
                    s = f'R{sel}.{"xyzw"[chan]}'
                elif sel < 192:
                    bank, start = banks[sel >= 160]
                    s = self.name(bank if len(self.blocks) < 2 else self.block(bank), start + sel % 32, chan)
                elif sel == 253:
                    s = '%.6g' % struct.unpack('<f', struct.pack('<I', lit[chan]))[0]
                elif sel >= 256:
                    s = self.name(0xFFFFFFFF, sel - 256, chan)
                else:
                    s = {248: '0', 249: '1', 250: '1i', 251: '-1i', 252: '0.5', 254: 'PV.' + 'xyzw'[chan], 255: 'PS'}.get(sel, f's{sel}')
                if ab:
                    s = f'|{s}|'
                return '-' + s if neg else s

            used = set()
            for a, b in group:
                chan = b >> 29 & 3
                slot = 't' if chan in used or (not b >> 15 & 7 and 0x60 <= (b >> 7 & 0x7FF) < 0x80) else 'xyzw'[chan]
                used.add(chan)
                dst = f'R{b >> 21 & 127}.{"xyzw"[chan]}'
                s0 = src(a & 511, a >> 10 & 3, a >> 12 & 1, 0 if b >> 15 & 7 else b & 1)
                s1 = src(a >> 13 & 511, a >> 23 & 3, a >> 25 & 1, 0 if b >> 15 & 7 else b >> 1 & 1)
                clamp = ' SAT' if b >> 31 else ''
                if b >> 15 & 7:
                    op = OP3.get(b >> 13 & 31, hex(b >> 13 & 31))
                    print(f'   {slot}: {dst:7} = {op} {s0}, {s1}, {src(b & 511, b >> 10 & 3, b >> 12 & 1)}{clamp}')
                else:
                    code_ = b >> 7 & 0x7FF
                    op = OP2.get(code_, hex(code_))
                    omod = ['', ' *2', ' *4', ' /2'][b >> 5 & 3]
                    one = op in ('MOV', 'FRACT', 'FLOOR', 'EXP', 'LOG', 'LOG_CLAMPED', 'RCP', 'RSQ', 'SQRT', 'SIN', 'COS', 'RCP_CLAMPED', 'RSQ_CLAMPED', 'RCP_FF', 'RSQ_FF')
                    print(f'   {slot}: {dst if b >> 4 & 1 else "____":7} = {op} {s0}{"" if one else ", " + s1}{omod}{clamp}')
            print('   ;')

    def block(self, bank):
        for k, (_, place, _) in enumerate(self.blocks):
            if place == bank:
                return k
        return bank

    def fetch(self, code, at, n):
        for _ in range(n):
            a, b, c, _pad = code[at:at + 4]
            at += 4
            which = next((s for s, place in self.samplers if place == (c >> 15 & 31)), f's{c >> 15 & 31}')
            print(f'TEX {a & 31:#x} R{b & 127}.' + ''.join('xyzw01?_'[b >> s & 7] for s in (9, 12, 15, 18)),
                  f'= {which}(R{a >> 16 & 127}.' + ''.join('xyzw01?_'[c >> s & 7] for s in (20, 23, 26, 29)) + ')')


def programs(d):
    at = d.index(b'\0', 0x18) + 1
    count = struct.unpack_from('<I', d, at + 4)[0]
    at += 8
    for _ in range(count):
        yield Program(d, at)
        at += struct.unpack_from('<I', d, at)[0]


if __name__ == '__main__':
    all_ = list(programs(Path(sys.argv[1]).read_bytes()))
    if len(sys.argv) > 2:
        p = all_[int(sys.argv[2])]
        print(p.blocks, p.samplers, getattr(p, 'inputs', ''))
        p.show()
    else:
        for n, p in enumerate(all_):
            if p.kind < 2:
                print(n, 'vertices' if not p.kind else 'pixels  ', p.size, p.blocks, [s for s, _ in p.samplers])
