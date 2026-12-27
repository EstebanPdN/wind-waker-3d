"""Assemble the real scene program. Compare the executed instructions for each draw path."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'Tools/3ds'))
import scene_paths as paths
import pica_shader_paths as pica


def interpret(words, descs, flags):
    """Symbolically execute a path, keeping a separate expression for each SIMD lane.

    Expression equality covers the exact operation order and the source selectors,
    including uniform addressing. The conditional walk uses an explicit end stack.
    """
    r = {(i, j): ('input', i, j) for i in range(16) for j in range(4)}
    out = {}
    pc, stack, address = 0, [], None
    while True:
        while stack and pc == stack[-1][0]:
            pc = stack.pop()[1]
        word = words[pc]
        op = word >> 26
        pc += 1
        if op == pica.END:
            return out
        if op == pica.IFU:
            alternate = word >> 10 & 4095
            if flags & (1 << (word >> 22 & 15)):
                stack.append((alternate, alternate + (word & 255)))
            else:
                pc = alternate
            continue
        if op == pica.NOP:
            continue
        if op >= 0x38:
            dest, desc = word >> 24 & 31, descs[word & 31]
            args = [word >> 17 & 31, word >> 10 & 127, word >> 5 & 31]
            index = word >> 22 & 3
            op = 0x38
        else:
            dest, desc = word >> 21 & 31, descs[word & 127]
            args = [word >> 12 & 127]
            if op < 14:
                args.append(word >> 7 & 31)
            index = word >> 19 & 3

        def source(i, lane):
            slot = args[i]
            part = desc >> (5 + 9 * i + 2 * (3 - lane)) & 3
            base = ('uniform', slot, part, address if index else None) if slot >= 32 else r[slot, part]
            return ('minus', base) if desc & (16 << (9 * i)) else base

        if op == pica.MOVA:
            address = source(0, 0)
            continue
        stage = {}
        for lane in range(4):
            if not desc & (8 >> lane):
                continue
            lanes = range(3) if op == 1 else range(4) if op == 2 else [0] if op in (14, 15) else [lane]
            stage[dest, lane] = (op, tuple(source(i, j) for i in range(len(args)) for j in lanes))
        (out if dest < 16 else r).update(stage)


class ScenePathsTest(unittest.TestCase):
    def test_compiled_paths(self):
        assembler = Path(os.getenv('DEVKITPRO', Path.home() / 'devkitpro')) / 'tools/bin/picasso'
        if not assembler.exists():
            self.skipTest('picasso unavailable')
        source = ROOT / 'Source/render/src/shaders'
        with tempfile.TemporaryDirectory() as tmp:
            binary = Path(tmp) / 'scene.shbin'
            subprocess.run([assembler, '-o', binary, source/'scene.v.pica', source/'hand.v.pica'], check=True)
            paths.generate(binary, Path(tmp) / 'paths.inc')
            code, descs, programs = pica.load(binary)
            scene = programs[0]
            self.assertEqual(scene['entry'], 0)
            for key in paths.PATHS:
                with self.subTest(state=hex(key)):
                    used = key >> 16
                    route = list(paths.selected(code, 0, scene['end'], key))
                    compact = paths.compact(route, descs, used)
                    original = interpret(code, descs, key)
                    compiled = interpret(compact, descs, 0)
                    self.assertEqual(set(compiled), set(original))
                    for (reg, lane), value in original.items():
                        if reg < 2 or used & (1 << (reg - 2)):
                            self.assertEqual(compiled[reg, lane], value)
