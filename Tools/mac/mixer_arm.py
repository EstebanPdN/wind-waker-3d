"""Runs the ARM11 machine code of the sound mixer on the Mac, on the traces mixer_check.cpp reads.

  Build/venv/bin/python Tools/mac/mixer_arm.py TRACE... [--parts N] [--reference FILE.cpp] [--blocks]

The mixer is compiled as for the console and executed by Unicorn. Every sample and every channel record is compared
with the same source built for the Mac, or with another version given by --reference. The cost is an estimate: basic
blocks are timed with the ARM11's issue rules and result latencies, without cache misses. Compare versions with it; only
the console tells what a frame costs.
"""
import argparse
import collections
import os
import pathlib
import shutil
import struct
import subprocess
import sys

import capstone
from capstone import arm
from unicorn import Uc, UC_ARCH_ARM, UC_MODE_ARM, UC_HOOK_BLOCK
from unicorn import arm_const as reg

ROOT = pathlib.Path(__file__).resolve().parents[2]
OUT = ROOT / f'Build/tmp/mixarm/{os.getpid()}'
TOOLS = pathlib.Path.home() / 'devkitpro/devkitARM/bin'
CODE, ARAM, STACK, STOP = 0x40000000, 0x50000000, 0x60000000, 0x70000000
VOICE = 0x180

STUB = '''
#include "port/host.hpp"
#include "JSystem/JAudio/JASDSPInterface.h"
namespace os { unsigned char* aram(std::uint32_t a) { return reinterpret_cast<unsigned char*>(0x50000000u + (a & 0x1FFFFFFu)); } }
extern "C" {
alignas(32) unsigned char voices[64 * 0x180], echoes[4 * 0x20];
alignas(32) short curve[640], packed[32], left[80], right[80];
}
'''


def build(source, name):
    OUT.mkdir(parents=True, exist_ok=True)
    stub = OUT / 'stub.cpp'
    stub.write_text(STUB)
    s = ROOT / 'Source'
    flags = ['-march=armv6k', '-mtune=mpcore', '-mfloat-abi=hard', '-mfpu=vfp', '-mtp=soft', '-D__3DS__', '-DDUSK_TARGET_3DS=1',
             '-DMTX_USE_PS=1', '-DNDEBUG=1', '-DTARGET_PC=1', '-DVERSION=3', '-DWW_3DS=1', '-std=gnu++20', '-O2', '-g1', '-w',
             '-fno-short-enums', '-mword-relocations', '-ffunction-sections', '-fsigned-char', '-fno-strict-aliasing',
             '-fno-aggressive-loop-optimizations', '-ftrivial-auto-var-init=zero', '-fno-math-errno', '-fno-exceptions', '-fno-rtti',
             '-fcheck-new', '-fno-lifetime-dse', '-fno-threadsafe-statics',
             '-include', s / 'port/include/pc/cos_pc_config.h', '-include', s / 'sdk/include/cos_sdk_extras.h',
             '-I', s / 'port/include', '-I', s / 'sdk/include', '-I', s / 'extern/aurora/include', '-I', s / 'game/include']
    elf = OUT / (name + '.elf')
    subprocess.run([TOOLS / 'arm-none-eabi-g++', *flags, source, stub, '-nostartfiles', f'-Wl,--no-warn-mismatch,--no-enum-size-warning,-Ttext={CODE:#x},-e,0,--unresolved-symbols=ignore-all',
                    '-lgcc', '-lc', '-o', elf], check=True)
    return elf


def symbols(elf):
    text = subprocess.run([TOOLS / 'arm-none-eabi-nm', '-C', elf], check=True, capture_output=True, text=True).stdout
    return {line.split(' ', 2)[2]: int(line.split()[0], 16) for line in text.splitlines() if line[0] != ' '}


LONG = {arm.ARM_INS_SMULL, arm.ARM_INS_SMLAL, arm.ARM_INS_UMULL, arm.ARM_INS_UMLAL}
MULTIPLY = {getattr(arm, 'ARM_INS_' + n) for n in
            'MUL MLA SMULBB SMULBT SMULTB SMULTT SMLABB SMLABT SMLATB SMLATT SMULWB SMULWT SMLAWB SMLAWT SMUAD SMUADX SMLAD SMLADX SMUSD SMMUL'.split()}
PACK = {arm.ARM_INS_SSAT, arm.ARM_INS_SSAT16, arm.ARM_INS_USAT, arm.ARM_INS_QADD16}


def cycles(engine, code, at):
    """One pass through a block; what is still on its way at the end is not waited for."""
    ready, now = collections.Counter(), 0
    for i in engine.disasm(code, at):
        read, written = i.regs_access()
        now = max([now, *(ready[r] for r in read)])
        early = 0
        if any(o.type == arm.ARM_OP_REG and o.shift.type not in (0,) for o in i.operands):
            early = max((ready[o.reg] + 1 for o in i.operands if o.type == arm.ARM_OP_REG and o.shift.type and ready[o.reg] >= now), default=0)
        now = max(now, early)
        issue, late = 1, 1
        if i.id in (arm.ARM_INS_LDM, arm.ARM_INS_STM, arm.ARM_INS_POP, arm.ARM_INS_PUSH) or 'ldm' in i.mnemonic or 'stm' in i.mnemonic:
            issue = max(1, (len(i.operands) + 1) // 2)
            late = issue + 2
        elif i.mnemonic.startswith('ldr'): late = 3
        elif i.id in LONG: issue, late = 2, 4
        elif i.id in MULTIPLY: late = 3
        elif i.id in PACK: late = 2
        now += issue
        for r in written: ready[r] = now + late - 1
    return now


class Machine:
    def __init__(self, elf):
        self.at = symbols(elf)
        self.uc = uc = Uc(UC_ARCH_ARM, UC_MODE_ARM)
        uc.mem_map(0, 64 << 20)
        uc.mem_map(CODE, 1 << 20)
        uc.mem_map(ARAM, 32 << 20)
        uc.mem_map(STACK, 1 << 20)
        uc.mem_map(STOP, 0x1000)
        flat = OUT / (elf.stem + '.bin')
        subprocess.run([TOOLS / 'arm-none-eabi-objcopy', '-O', 'binary', elf, flat], check=True)
        uc.mem_write(CODE, flat.read_bytes())
        uc.reg_write(reg.UC_ARM_REG_C1_C0_2, uc.reg_read(reg.UC_ARM_REG_C1_C0_2) | 0xF << 20)
        uc.reg_write(reg.UC_ARM_REG_FPEXC, 0x40000000)
        self.seen = collections.Counter()
        uc.hook_add(UC_HOOK_BLOCK, lambda _, at, size, __: self.seen.update([(at, size)]))
        self.call('mixer::tables', 64, self.at['voices'], self.at['curve'], self.at['packed'], self.at['echoes'])

    def call(self, name, *values):
        at = next(v for k, v in self.at.items() if k.startswith(name + '('))
        sp = STACK + 0xFF000
        for r, v in zip((reg.UC_ARM_REG_R0, reg.UC_ARM_REG_R1, reg.UC_ARM_REG_R2, reg.UC_ARM_REG_R3), values): self.uc.reg_write(r, v)
        for i, v in enumerate(values[4:]): self.uc.mem_write(sp + 4 * i, struct.pack('<I', v))
        self.uc.reg_write(reg.UC_ARM_REG_SP, sp)
        self.uc.reg_write(reg.UC_ARM_REG_LR, STOP)
        self.uc.emu_start(at, STOP)

    def level(self, v):
        self.uc.reg_write(reg.UC_ARM_REG_S0, struct.unpack('<I', struct.pack('<f', v))[0])
        self.call('mixer::level')

    def cost(self, names=False):
        engine = capstone.Cs(capstone.CS_ARCH_ARM, capstone.CS_MODE_ARM)
        engine.detail = True
        order = sorted((v, k) for k, v in self.at.items() if CODE <= v < CODE + (1 << 20) and not k.startswith('$'))
        total, where = 0, collections.Counter()
        for (at, size), n in self.seen.items():
            c = n * cycles(engine, bytes(self.uc.mem_read(at, size)), at)
            total += c
            where[next((k for v, k in reversed(order) if v <= at), '?')] += c
        return total, where


def run(path, machines, most):
    data = path.read_bytes()
    at = part = heard = 0
    asked, theirs, begun = [], [bytes(VOICE)] * 64, False
    echoes = bytes(4 * 0x20)

    def release():
        nonlocal asked
        if asked:
            for m in machines: m.call('mixer::mix', asked[0] & ~15, 16)
        asked = []

    while at + 8 <= len(data) and part < most:
        tag, size = data[at:at + 4], struct.unpack_from('<I', data, at + 4)[0]
        body = data[at + 8:at + 8 + size]
        if len(body) != size: break
        at += 8 + size
        for m in machines:
            uc, sym = m.uc, m.at
            if tag == b'CURV': uc.mem_write(sym['curve'], body[:1280])
            elif tag == b'PACK': uc.mem_write(sym['packed'], body[:64])
            elif tag == b'LEVL': m.level(struct.unpack('<f', body)[0])
            elif tag in (b'MAIN', b'ARAM'):
                uc.mem_write((ARAM if tag == b'ARAM' else 0) + struct.unpack_from('<I', body)[0], body[4:])
            elif tag == b'ECHO':
                for i in range(4):
                    e = body[i * 32:i * 32 + 32]
                    if e != echoes[i * 32:i * 32 + 32]:
                        place = struct.unpack_from('>I', e, 4)[0]
                        if place: uc.mem_write(place, bytes(struct.unpack_from('>h', e, 2)[0] * 160))
                        uc.mem_write(sym['echoes'] + i * 32, e)
                m.call('mixer::beginPart')
            elif tag == b'VOIC':
                i, now = struct.unpack_from('<I', body)[0], body[4:]
                where = sym['voices'] + i * VOICE
                mine = bytearray(uc.mem_read(where, VOICE))
                starts = now[8:10] != b'\0\0'
                for b in range(VOICE):
                    if starts or now[b] != theirs[i][b]: mine[b] = now[b]
                uc.mem_write(where, bytes(mine))
        if tag == b'ECHO': echoes, begun = body, True
        elif tag == b'VOIC': asked.append(struct.unpack_from('<I', body)[0])
        elif tag == b'DONE':
            release()
            theirs[struct.unpack_from('<I', body)[0]] = body[4:]
            heard += 1
        elif tag == b'HEAR' and begun:
            answers = []
            for m in machines:
                m.call('mixer::endPart', m.at['left'], m.at['right'])
                answers.append((bytes(m.uc.mem_read(m.at['left'], 160)) + bytes(m.uc.mem_read(m.at['right'], 160)),
                                bytes(m.uc.mem_read(m.at['voices'], 64 * VOICE))))
            for a in answers[1:]:
                if a != answers[0]:
                    for i in range(64):
                        if a[1][i * VOICE:(i + 1) * VOICE] != answers[0][1][i * VOICE:(i + 1) * VOICE]: print('  record', i, 'differs')
                    raise SystemExit(f'{path.name}: part {part} differs')
            part, begun = part + 1, False
    return part, heard


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('trace', nargs='+', type=pathlib.Path)
    p.add_argument('--parts', type=int, default=400)
    p.add_argument('--reference', type=pathlib.Path)
    p.add_argument('--blocks', action='store_true')
    a = p.parse_args()
    elves = [build(ROOT / 'Source/port/src/mixer.cpp', 'now')]
    if a.reference: elves.append(build(a.reference.resolve(), 'before'))
    for trace in a.trace:
        machines = [Machine(e) for e in elves]
        parts, heard = run(trace, machines, a.parts)
        costs = [m.cost() for m in machines]
        print(f'{trace.stem}: {parts} parts, {heard / max(parts, 1):.1f} channels; ' +
              ', '.join(f'{e.stem} {c[0] / max(parts, 1):.0f} cycles a part ({c[0] / max(heard, 1) / 80:.1f} a channel and sample)' for e, c in zip(elves, costs)) +
              ('; every sample and record alike' if a.reference else ''))
        if a.blocks:
            for name, c in costs[0][1].most_common(8): print(f'   {c / costs[0][0]:6.1%} {name[:100]}')


if __name__ == '__main__':
    try: sys.exit(main())
    finally: shutil.rmtree(OUT, ignore_errors=True)
