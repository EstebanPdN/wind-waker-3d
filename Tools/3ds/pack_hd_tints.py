#!/usr/bin/env python3
"""The light that the Wii U version has painted on the vertices of its scenes, for the same vertices of the port's models.

python3 -I Tools/3ds/pack_hd_tints.py WWCONVERT DISC.iso CONTENT/Common OUTPUT [STAGE...]     (Build/convert/hd_tints.dat)

Its rooms are the GameCube's, vertex by vertex, but caves, holes and corners were given new, darker colours. They are
found by place, normal and material; where the Wii U's has other vertices, the three nearest of the same material count.
Output, little-endian: 'HDV2', models. Per model, sorted by key, store the shape key (u64), offset and vertex count
with bit 31 for RGB. At that offset a u32 checks the original RGB bytes, followed by one or three XOR bytes per
vertex. Applying the same bytes twice restores the original colours without a heap allocation on the console.
Private: made from the owner's own disc, never part of a public build.
"""
import math
import re
import struct
import subprocess
import sys
import tempfile
from collections import defaultdict
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'mac'))
from wwhd_archive import sarc, yaz0  # noqa: E402

MODEL = '<IHHIIII8H21I'


def key(d, shapes, count):
    """FNV-1a over the records of the shapes, 32 bits at a time, without the places in the file, which follow the
    converter: as in hd.cpp"""
    h = 0xCBF29CE484222325
    for n, w in enumerate(struct.unpack_from(f'<{24 * count}I', d, shapes)):
        if n % 24 not in (8, 10, 15):
            h = (h ^ w) * 0x100000001B3 & 0xFFFFFFFFFFFFFFFF
    return h


def turned(q, v):
    """v by the quaternion q (x, y, z, w)"""
    x, y, z, w = q
    t = (2 * (y * v[2] - z * v[1]), 2 * (z * v[0] - x * v[2]), 2 * (x * v[1] - y * v[0]))
    return (v[0] + w * t[0] + y * t[2] - z * t[1], v[1] + w * t[1] + z * t[0] - x * t[2], v[2] + w * t[2] + x * t[1] - y * t[0])


def wiiu(d):
    """model -> [(material, [(place, place in the world, normal, light)])] of a FRES"""
    u16 = lambda a: struct.unpack_from('>H', d, a)[0]
    u32 = lambda a: struct.unpack_from('>I', d, a)[0]
    to = lambda a: a + struct.unpack_from('>i', d, a)[0]
    text = lambda a: d[to(a):d.index(b'\0', to(a))].decode('latin1')

    def group(a):
        if not u32(a):
            return []
        g = to(a)
        return [(text(g + 16 + 16 * k), to(g + 20 + 16 * k)) for k in range(1, u32(g + 4) + 1)]

    out = {}
    for name, m in group(0x20) if d[:4] == b'FRES' else []:
        materials = [n for n, _ in group(m + 0x18)]
        bones = to(to(m + 0xC) + 0x14)
        parts = []
        for _, s in group(m + 0x14):
            f = to(m + 0x10) + 0x20 * u16(s + 0xC)
            at, buffers, count = to(f + 0x10), to(f + 0x18), u32(f + 8)
            has = {text(at + 12 * a): (d[at + 12 * a + 4], u16(at + 12 * a + 6), u32(at + 12 * a + 8)) for a in range(d[f + 4])}
            if '_c0' not in has or has['_c0'][2] not in (0x813, 0x80F, 0x1A) or has['_p0'][2] not in (0x811, 0x813):
                continue
            chain, j = [], u16(s + 0x10)
            while j != 0xFFFF and len(chain) < 64:
                chain.append(struct.unpack_from('>3f4f3f', d, bones + 0x40 * j + 0x14))
                j = u16(bones + 0x40 * j + 6)

            def column(n, form):
                b, offset, _ = has[n]
                data, stride = to(buffers + 0x18 * b + 0x14), u16(buffers + 0x18 * b + 0xC)
                return [struct.unpack_from(form, d, data + stride * k + offset) for k in range(count)]
            places = column('_p0', '>3f')
            normals = column('_n0', '>3f') if '_n0' in has and has['_n0'][2] in (0x811, 0x813) else [None] * count
            form = {0x813: '>3f', 0x80F: '>3e', 0x1A: '>3B'}[has['_c0'][2]]
            colours = column('_c0', form)
            if form == '>3B':
                colours = [[c / 255 for c in v] for v in colours]
            world = []
            for p in places:
                for b in chain:
                    p = turned(b[3:7], [p[i] * b[i] for i in range(3)])
                    p = [p[i] + b[7 + i] for i in range(3)]
                world.append(p)
            parts.append((materials[u16(s + 0xE)], list(zip(places, world, normals, colours))))
        out[name] = parts
    return out


def names(d, at):
    """a name table of the disc, big-endian"""
    n = struct.unpack_from('>H', d, at)[0]
    return [d[at + o:d.index(b'\0', at + o)].decode('latin1') for o in (struct.unpack_from('>H', d, at + 6 + 4 * k)[0] for k in range(n))]


def ours(d):
    """key, [(material, colour there, [(place, place in the world, normal)], old colours)] of a converted model"""
    h = struct.unpack_from(MODEL, d)
    joints, shapes = h[7], h[8]
    hierarchy, joint_at, shape_at, name_at = h[15], h[16], h[24], h[30]
    material_of, parent, stack, last, material, at = {}, {}, [], None, None, hierarchy
    while True:
        kind, number = struct.unpack_from('>HH', d, at)  # As on the disc
        at += 4
        if kind == 0:
            break
        if kind == 1:
            stack.append(last)
        elif kind == 2:
            last = stack.pop()
        elif kind == 0x10:
            parent[number] = stack[-1] if stack else None
            last = number
        elif kind == 0x11:
            material = number
        elif kind == 0x12:
            material_of[number] = material
    called = names(d, name_at)
    pose = {}

    def matrix(j):
        if j is None:
            return ((1, 0, 0, 0), (0, 1, 0, 0), (0, 0, 1, 0))
        if j not in pose:
            _, _, _, sx, sy, sz, rx, ry, rz, _, tx, ty, tz = struct.unpack_from('<HBB3f4h3f', d, joint_at + 64 * j)
            a, b, c = (math.pi * r / 32768 for r in (rx, ry, rz))
            sa, ca, sb, cb, sc, cc = math.sin(a), math.cos(a), math.sin(b), math.cos(b), math.sin(c), math.cos(c)
            m = ((cb * cc * sx, (sa * sb * cc - ca * sc) * sy, (ca * sb * cc + sa * sc) * sz, tx),
                 (cb * sc * sx, (sa * sb * sc + ca * cc) * sy, (ca * sb * sc - sa * cc) * sz, ty), (-sb * sx, sa * cb * sy, ca * cb * sz, tz))
            p = matrix(parent.get(j))
            pose[j] = tuple(tuple(sum(p[r][k] * m[k][c] for k in range(3)) + (p[r][3] if c == 3 else 0) for c in range(4)) for r in range(3))
        return pose[j]

    out = []
    for n in range(shapes):
        s = shape_at + 96 * n
        flags = struct.unpack_from('<H', d, s + 2)[0]
        vertices, count = struct.unpack_from('<II', d, s + 32)
        origin, joint = struct.unpack_from('<3f', d, s + 64), struct.unpack_from('<H', d, s + 92)[0]
        stride = d[s + 1]
        m = matrix(joint if joint < joints else None)
        rows = []
        for v in range(vertices, vertices + count * stride, stride):
            p = [a + b for a, b in zip(struct.unpack_from('<3f', d, v), origin)]
            normal = [x / 16384 for x in struct.unpack_from('<3h', d, v + 12)] if flags & 1 else None
            rows.append((p, [sum(m[r][k] * p[k] for k in range(3)) + m[r][3] for r in range(3)], normal))
        old = [d[v + stride - 4] for v in range(vertices, vertices + count * stride, stride)] if flags & 64 else None
        out.append((called[material_of[n]] if material_of.get(n, 1 << 30) < len(called) else '', rows, old))
    return key(d, shape_at, shapes), out


def match(shapes, parts):
    """a light for each vertex of each shape, None where nothing lies; how many were found"""
    best = None
    for world in (1, 0):
        cells = defaultdict(list)
        for material, rows in parts:
            for row in rows:
                cells[tuple(math.floor(x / 4) for x in row[world])].append((row[world], row[2], row[3], material))
        lights, found = [], 0
        for material, rows, _ in shapes:
            got = []
            for row in rows:
                p, normal = row[world], row[2]
                near, light = 1e9, None
                for cell in {tuple(math.floor((p[i] + o[i]) / 4) for i in range(3)) for o in ((a, b, c) for a in (-.5, .5) for b in (-.5, .5) for c in (-.5, .5))}:
                    for q, other, colour, called in cells.get(cell, ()):
                        away = abs(p[0] - q[0]) + abs(p[1] - q[1]) + abs(p[2] - q[2])
                        if away > .5:
                            continue
                        away += 0 if called == material else 2
                        if normal and other:
                            away += 1 - sum(a * b for a, b in zip(normal, other))
                        if away < near:
                            near, light = away, colour
                found += light is not None
                got.append(light)
            lights.append(got)
        if best is None or found > best[1]:
            best = lights, found
        if found > .9 * sum(len(r) for _, r, _ in shapes):
            break
    return best


def nearest(shapes, parts, lights):
    """what found no partner: between the nearest three of its material that look the same way"""
    for (material, rows, _), light in zip(shapes, lights):
        if None not in light:
            continue
        others = [row for called, part in parts if called == material for row in part]
        for n, row in enumerate(rows):
            if light[n] is not None or not others:
                continue
            p, normal = row[1], row[2]
            near = sorted(((sum((a - b) ** 2 for a, b in zip(p, o[1])), o[3]) for o in others
                           if not normal or not o[2] or sum(a * b for a, b in zip(normal, o[2])) > .5), key=lambda x: x[0])[:3]
            if near and near[0][0] < 400 ** 2:
                share = [1 / (away + 1) for away, _ in near]
                light[n] = tuple(sum(w * c[i] for w, (_, c) in zip(share, near)) / sum(share) for i in range(3))


def curve(v):
    return max(0, min(255, round(255 * max(v, 0) ** (1 / 2.2))))


def reversible(d, tints, parts):
    """The same vertex order as ours(). Leave alpha and all other attributes alone."""
    h = struct.unpack_from(MODEL, d)
    patch = bytearray()
    check = 2166136261
    at = 0
    for i in range(h[8]):
        s = h[24] + i * 96
        flags = struct.unpack_from('<H', d, s + 2)[0]
        start, count = struct.unpack_from('<II', d, s + 32)
        stride = d[s + 1]
        if not flags & 64:
            patch.extend(bytes(3 * count))
            at += parts * count
            continue
        for v in range(start + stride - 4, start + count * stride, stride):
            rgb = d[v:v+3]
            for c in range(3):
                check = (check ^ rgb[c]) * 16777619 & 0xffffffff
                patch.append(rgb[c] ^ tints[at + (c if parts == 3 else 0)])
            at += parts
    if at != len(tints):
        raise ValueError('Vertex count differs from the light table')
    gray = patch[::3] == patch[1::3] == patch[2::3]
    return (at // parts) | (int(not gray) << 31), struct.pack('<I', check) + (patch[::3] if gray else patch)


def stage(work):
    converter, disc, common, name = work
    out, note = [], []
    archives = {}
    for f in (Path(common) / 'Stage').glob(f'{name}_*.szs'):
        if re.fullmatch(re.escape(name) + r'_(Room\d+|Stage)\.szs', f.name):
            archives[f.name[len(name) + 1:-4]] = f.read_bytes()
    for pack in ('first_szs_permanent', 'szs_permanent0', 'szs_permanent1', 'szs_permanent2'):
        for n, d in sarc((Path(common) / f'Pack/{pack}.pack').read_bytes()).items():
            if re.fullmatch(re.escape(name) + r'_(Room\d+|Stage)\.szs', n):
                archives.setdefault(n[len(name) + 1:-4], d)
    if not archives:
        return name, out, ['nothing on the Wii U disc']
    with tempfile.TemporaryDirectory() as tmp:
        subprocess.run([converter, 'export', disc, f'Stage/{name}/', tmp], check=False, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        models = defaultdict(list)
        for f in Path(tmp).glob('*.wmdl'):
            room, _, rest = f.name.partition('.arc_')
            models[room].append((rest.split('_', 1)[1].split('.')[0], f.read_bytes()))
    for room, there in sorted(models.items()):
        if room not in archives:
            if not room.startswith('LOD'):   # Far islands: haze, they have no light to change
                note.append(f'{room} missing')
            continue
        parts = {}
        for part in sarc(yaz0(archives[room])).values():
            parts.update(wiiu(part))
        for model, d in there:
            if model not in parts:
                continue
            k, shapes = ours(d)
            lights, found = match(shapes, parts[model])
            count = sum(len(r) for _, r, _ in shapes)
            if not count or not found or not any(old for _, _, old in shapes):
                note.append(f'{room}/{model} left out, {found}/{count}')
                continue
            nearest(shapes, parts[model], lights)
            # What has no partner takes the share by which its shape, or the whole model, became darker or brighter.
            share = lambda pairs: sum(b for _, b in pairs) / max(sum(a for a, _ in pairs), 1e-6)
            pairs = [[((o / 255) ** 2.2, sum(x) / 3) for o, x in zip(old or (), light) if x is not None] for (_, _, old), light in zip(shapes, lights)]
            whole = share([p for part in pairs for p in part])
            tints, over = [], 0
            coloured = sum(x is not None and max(x) - min(x) > .03 for light in lights for x in light)
            for (_, _, old), light, pair in zip(shapes, lights, pairs):
                mean = share(pair) if len(pair) > 8 else whole
                for n, x in enumerate(light):
                    if x is None:
                        x = [((old[n] / 255) ** 2.2 if old else 1) * mean] * 3
                    over += max(x) > 1.02
                    tints += [curve(v) for v in x] if coloured > 8 else [curve(sum(x) / 3)]
            out.append((k, *reversible(d, tints, 3 if coloured > 8 else 1)))
            note.append(f'{room}/{model} {found}/{count} x{whole:.2f} coloured {coloured} over {over}')
    return name, out, note


if __name__ == '__main__':
    converter, disc, common, output = sys.argv[1:5]
    listing = subprocess.run([converter, 'list', disc, 'Stage/'], capture_output=True, text=True).stdout
    stages = sys.argv[5:] or sorted(set(re.findall(r'Stage/(\w+)/', listing)))
    done = {}
    with ProcessPoolExecutor(6) as pool:
        for name, models, note in pool.map(stage, [(converter, disc, common, s) for s in stages]):
            print(name, '; '.join(note))
            # Reused geometry can have different painted colours (e.g. Cave08
            # doors). Keep each original so returning to normal is lossless.
            for k, count, tints in models:
                done[k, tints[:4]] = count, tints
    data, head = bytearray(), []
    base = 8 + 16 * len(done)
    for (k, _), (count, tints) in sorted(done.items()):
        head.append(struct.pack('<QII', k, base + len(data), count))
        data += tints
    Path(output).write_bytes(b'HDV2' + struct.pack('<I', len(done)) + b''.join(head) + data)
    print(len(done), 'models,', len(data), 'bytes')
