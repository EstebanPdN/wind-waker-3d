"""Select the common paths through the scene vertex shader at build time.

The group of meshes which share a draw all take the same IFU branches.
Copy only the instructions on that path. Use the original register numbers,
operand descriptors and arithmetic, in the same order. A different combination
of switches still enters scene.v.pica at its usual entry.
"""
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
import pica_shader_paths as pica

# Bits 0..14 follow scene.v.pica and Painter::switches. Bits 16..18 select
# enabled texture units. Unlisted combinations use the full shader.
PATHS = {
    0x30840: 'UV0 then fog',
    0x74211: 'light, UV0 and fog',
    0x76219: 'light, UV0 and local normal, fog via alpha',
    0x00000: 'unlit, no texture',
    0x74fc0: 'three generated coordinates',
    0x30240: 'two UV0 coordinates',
}
CAPACITY = 512


def selected(code, start, end, mask):
    pc = start
    while pc < end:
        word = code[pc]
        op = word >> 26
        if op == pica.IFU:
            alternate, size = (word >> 10) & 0xfff, word & 255
            if not pc < alternate <= alternate + size <= end:
                raise ValueError('unexpected IFU limits')
            if mask >> (word >> 22 & 15) & 1:
                yield from selected(code, pc + 1, alternate, mask)
            else:
                yield from selected(code, alternate, alternate + size, mask)
            pc = alternate + size
        elif op == pica.NOP:
            pc += 1
        elif op == pica.END:
            yield word
            return
        elif 0x20 <= op < 0x30:
            raise ValueError(f'unsupported control instruction at {pc}')
        else:
            yield word
            pc += 1


def compact(path, descs, units):
    """Remove unused coordinate calculations. Treat partial register writes conservatively."""
    if path[-1] >> 26 != pica.END:
        raise ValueError('missing final END')
    # Initialize unused outputs with the same full-width MOV used to initialize r0.
    initial = path[0]
    if (initial >> 26 != 0x13 or initial >> 21 & 31 != 16 or
            initial >> 12 & 127 < 32 or descs[initial & 127] & 15 != 15):
        raise ValueError('expected the scene shader to start with a constant MOV')
    live = [0] * 32
    kept = [path[-1]]
    for word in reversed(path[:-1]):
        op = word >> 26
        if op == pica.MOVA:
            kept.append(word)
            continue
        if op >= 0x38:  # MAD
            dest = word >> 24 & 31
            desc = descs[word & 31]
            src = [word >> 17 & 31, word >> 10 & 127, word >> 5 & 31]
        elif op in (0, 1, 2, 8, 12, 13, 14, 15, 19):  # ADD, DP3, DP4, MUL, MAX, MIN, RCP, RSQ, MOV
            dest = word >> 21 & 31
            desc = descs[word & 127]
            src = [word >> 12 & 127]
            if op < 14:
                src.append(word >> 7 & 31)
        else:
            raise ValueError(f'Unsupported instruction {op:#x}')
        if 2 <= dest <= 4 and not (units & (1 << (dest - 2))):
            if op != 19 or desc & 15 != 15:
                raise ValueError('expected one full MOV per output')
            kept.append(initial & ~(31 << 21) | dest << 21)
            continue
        needed = desc & 15
        if dest >= 16:
            needed &= live[dest]
            if not needed:
                continue
            live[dest] &= ~needed
        kept.append(word)
        # Dot products always consume every component. RCP and RSQ are scalar.
        lanes = {1: 14, 2: 15, 14: 8, 15: 8}.get(op, needed)
        for reg, shift in zip(src, (5, 14, 23)):
            if 16 <= reg < 32:
                for lane in range(4):
                    if lanes & (8 >> lane):
                        live[reg] |= 8 >> ((desc >> (shift + 6 - 2 * lane)) & 3)
    if any(live):
        raise ValueError('read of an uninitialized temporary')
    return kept[::-1]


def generate(shader, output):
    code, descs, programs = pica.load(shader)
    scene = programs[0]
    if scene['outputs'] != [0, 1, 2, 3, 4]:
        raise ValueError('Expected position, color and three texture outputs')
    combined = list(code)
    cases = []
    for mask, name in PATHS.items():
        start = len(combined)
        path = list(selected(code, scene['entry'], scene['end'], mask))
        if not path or path[-1] >> 26 != pica.END or any(w >> 26 == pica.END for w in path[:-1]):
            raise ValueError(f'{name}: expected one final END')
        path = compact(path, descs, mask >> 16)
        combined.extend(path)
        explorer = pica.Explorer(combined, descs, dict(scene, entry=start, end=len(combined)))
        if explorer.run() != len(path) or explorer.findings:
            raise ValueError(f'{name}: invalid program: {explorer.findings}')
        cases.append(f'    case 0x{mask:04x}: return 0x7fff0000u | {start}; // {name}, {len(path)} instructions')
    if len(combined) > CAPACITY:
        raise ValueError(f'vertex program: {len(combined)} instructions, room for {CAPACITY}')
    lines = ['// Generated by Tools/3ds/scene_paths.py', '#ifdef __cplusplus',
             'inline u32 sceneEntry(u32 flags, u32 units, u32 fallback) {', '    switch (flags | ((units & 7u) << 16)) {', *cases,
             '    default: return fallback;', '    }', '}', '#else',
             f'enum {{ originalWords = {len(code)} }};', 'static u32 vertexCode[] = {']
    for i in range(0, len(combined), 6):
        lines.append('    ' + ', '.join(f'0x{w:08x}' for w in combined[i:i+6]) + ',')
    lines.extend(['};', '#endif'])
    Path(output).write_text('\n'.join(lines) + '\n')


if __name__ == '__main__':
    generate(*sys.argv[1:])
