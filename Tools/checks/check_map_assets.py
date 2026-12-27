"""Compare PAL minimap and dungeon chart assets with the player's GameCube disc.

Checks files and pixels, not stage loading, player coordinates or LCD output.
The independent decoder follows Tools/convert/src/{image,native_files}.cpp.
No game images are written. Run from the project with Python 3.11 or newer.
"""
import argparse
import csv
import hashlib
import json
import re
import struct
import sys
from collections import Counter
from pathlib import Path

from room_survey import ROOT, rooms

sys.path.insert(0, str(ROOT / 'Upstream/SwitchWaker/native/tools'))
import disc_manifest as disc

STAGE = re.compile(r'/res/Stage/([^/]+)/(?:Room(\d+)|Stage)\.arc')
MAP = re.compile(r'(?:s\d+\.bti|m\d+\.(?:amp|bti)|dmap\d+\.bti)')
ALWAYS = '/res/Object/Always.arc'
MARKERS = {'black_white_2.bti', 'f_shipicon.bti', 'treasurebox.bti'}
# Native room IDs from mapNumbers in Tools/convert/src/native_files.cpp.
ROOM_COLORS = [0x0000, 0x8218, 0x821F, 0x83E8, 0x83F0, 0x83FF, 0xC3E0, 0xC3F0,
               0xC3FF, 0xFC00, 0xFE10, 0xFE18, 0xFE1F, 0xFFE0, 0xFFF0, 0xFFFF]


def require(ok, message):
    if not ok:
        raise ValueError(message)


def table(f, paths):
    magic, version, region, count, first, size, strings, fmt, _, length, *_ = struct.unpack('<8sI8s11I', f.read(64))
    require((magic, version, region, fmt) == (b'WW3DSDAT', 1, b'GZLP01\0\0', 3), 'Expected a PAL v3 package')
    require(length == f.seek(0, 2) and first == 64 and strings == first + 12 * count and
            len(paths) <= count < 65536 and 0 < size <= 1 << 20, 'Invalid package index')
    f.seek(first)
    records = list(struct.iter_unpack('<III', f.read(12 * count)))
    names = f.read(size)
    for i, path in enumerate(paths[1:], 1):
        tag, offset, n = records[i]
        k = tag & 0x7fffffff
        require(names[k:names.index(0, k)].decode('latin1') == path.rsplit('/', 1)[1], f'Name differs at {path}')
        if not tag >> 31:
            require(strings + size <= offset < offset + n <= length, f'Bad file range at {path}')
    return records


def members(f, offset, size, *, wanted=None):
    f.seek(offset)
    arc = f.read(size)
    if arc.startswith(b'Yaz0'):
        arc = disc.yaz0_decompress(arc)
    require(arc.startswith(b'RARC'), 'Expected a room or stage archive')
    info, data = struct.unpack_from('>II', arc, 8)
    count, entries, _, names = struct.unpack_from('>4I', arc, info + 8)
    out = {}
    for i in range(count):
        tag, pos, length = struct.unpack_from('>III', arc, info + entries + i * 20 + 4)
        if not tag & 0x1000000:
            continue
        name = disc.cstr(arc, info + names + (tag & 0xffffff)).lower()
        if wanted is not None and name not in wanted:
            continue
        if wanted is None and not (MAP.fullmatch(name) or name in MARKERS or name == 'room.dzr'):
            continue
        start = info + data + pos
        require(name not in out and start + length <= len(arc), f'Duplicate or invalid archive entry {name}')
        blob = arc[start:start + length]
        out[name] = disc.yaz0_decompress(blob) if blob.startswith(b'Yaz0') else blob
    return out


def rgb565(v):
    r, g, b = v >> 11, v >> 5 & 63, v & 31
    return r * 8 + (r >> 2), g * 4 + (g >> 4), b * 8 + (b >> 2), 255


def rgb5a3(v):
    if v & 0x8000:
        def channel(n):
            x = (v >> n) & 31
            return x * 8 + (x >> 2)
        return channel(10), channel(5), channel(0), 255
    a = v >> 12
    return (v >> 8 & 15) * 17, (v >> 4 & 15) * 17, (v & 15) * 17, a * 36 + (a >> 1)


def morton(x, y):
    return (x & 1) | (y & 1) << 1 | (x & 2) << 1 | (y & 2) << 2 | (x & 4) << 2 | (y & 4) << 3


# The GameCube stores 8x8 C4 and I4 blocks from the top down. Index the
# corresponding 3DS byte positions independently of the converter's loops.
INDEX = tuple(morton(x, 7 - y) for y in range(8) for x in range(8))
TILE = tuple(morton(x, 3 - y) for y in range(4) for x in range(4))
BOX = tuple((i, i + 1, i + 8, i + 9) for i in range(0, 64, 2) if i % 16 < 8)
NIBBLES = tuple(bytes([n >> 4, n & 15]) for n in range(256))


def compare_image(name, src, dst):
    width, height = struct.unpack_from('>HH', src, 2)
    fmt, _, w, h, _, _, lw, lh, flags, _, size = struct.unpack_from('<BBHH6BI', dst)
    tile = name.startswith('m')
    padded = (h + 7) & ~7
    require((w, h) == (width, height) and w % 8 == 0 and (tile or padded == h), 'Image dimensions differ')
    data = disc.u32(src, 28) or 32
    ptr = struct.unpack_from('<I', dst, 28)[0]
    require(data + w * padded // 2 <= len(src) and 32 <= ptr <= len(dst) - size, 'Image data outside file')
    pixels = memoryview(dst)[ptr:ptr + size]
    chart = name.startswith('dmap')
    marker = name in MARKERS
    if marker:
        require(src[0] == 0 and fmt == 9 and w == 8 and h in (8, 16), 'Unexpected I4 marker format')
        palette = [bytes([n * 17]) for n in range(16)]
    else:
        require(src[0] == 8 and src[9] in (1, 2) and disc.u16(src, 10) == 16, 'Expected C4 with 16 colors')
        values = struct.unpack_from('>16H', src, disc.u32(src, 12))
        colors = list(map(rgb565 if src[9] == 1 else rgb5a3, values))
        if chart:
            require(fmt == 7 and flags & 16 and size == w * h, 'Bad dungeon chart layout')
            palette = [bytes([ROOM_COLORS.index(v) if v in ROOM_COLORS else 0]) for v in values]
        elif tile:
            require(fmt == 0 and flags & 8 and w == 128 and size == w * padded, 'Bad detail tile layout')
            palette = [(a, b * a, g * a, r * a) for r, g, b, a in colors]
        elif fmt == 0:
            palette = [bytes(reversed(c)) for c in colors]
        else:
            require(fmt == 3, 'Expected native RGBA8 or RGB565 overview')
            palette = [struct.pack('<H', ((r * 31 + 127) // 255) << 11 |
                                   ((g * 63 + 127) // 255) << 5 | (b * 31 + 127) // 255)
                       for r, g, b, a in colors]
    if not chart and not tile:
        require((1 << lw, 1 << lh) == (1 << (w - 1).bit_length(), 1 << (h - 1).bit_length()),
                'Unexpected native storage size')
    for block in range(w * padded // 64):
        start = data + block * 32
        indices = b''.join(map(NIBBLES.__getitem__, src[start:start + 32]))
        row, col = divmod(block, w // 8)
        if tile:
            # The converter downsamples 2x2 groups with premultiplied alpha.
            # Two PAL sheets end inside an 8-row tile. mapTiles repeats
            # the last real row instead of reading GameCube padding.
            if (row + 1) * 8 > h:
                n = h - row * 8
                indices = indices[:8*n] + indices[8*n-8:8*n] * (8 - n)
            expected = bytearray(64)
            for j, box in enumerate(BOX):
                sums = [sum(v) for v in zip(*(palette[indices[k]] for k in box))]
                pos = TILE[j] * 4
                expected[pos] = (sums[0] + 2) // 4
                expected[pos + 1:pos + 4] = bytes((v + 510) // 1020 for v in sums[1:])
            actual = pixels[block * 64:(block + 1) * 64]
        elif chart:
            expected = b''.join(map(palette.__getitem__, indices))
            at = row * 8 * w + col * 8
            actual = b''.join(pixels[p:p + 8] for p in range(at, at + w * 8, w))
        else:
            stride = len(palette[0])
            expected = [None] * 64
            for i, k in enumerate(indices):
                expected[INDEX[i]] = palette[k]
            expected = b''.join(expected)
            base = (((1 << lh) // 8 - row - 1) * ((1 << lw) // 8) + col) * 64 * stride
            actual = pixels[base:base + 64 * stride]
        require(actual == expected, f'Texels differ in 8x8 source block ({col},{row})')
    return w * padded // 64 if tile else w * h


def compare_grid(src, dst, count):
    require(src == dst, 'AMP differs from the original disc')
    x, y, offset = struct.unpack_from('<BB2xI', src, 48)
    require(x and y and offset >= 60 and offset + x * y * 2 <= len(src), 'Invalid AMP bounds')
    flips = Counter()
    for entry, in struct.iter_unpack('<H', src[offset:offset + x * y * 2]):
        require((entry & 1023) < count, 'AMP refers to missing tile')
        flips[entry >> 10 & 3] += 1
    return flips


def room_floors(data):
    """Raw 2DMA records. The game's getRoomImage searches down from each floor."""
    result = set()
    if not data:
        return result
    for i in range(disc.u32(data, 0)):
        tag, count, start = struct.unpack_from('>4sII', data, 4 + 12 * i)
        if tag not in (b'2DMA', b'2Dma'):
            continue
        require(start + count * 56 <= len(data), 'Room map info outside DZR')
        for j in range(count):
            result.add(data[start + 56 * j + 53])
    return result


def inspect(iso, package):
    require(iso.read(8) == b'GZLP01\0\0', 'Expected GZLP01 revision 0')
    sha = disc.image_sha1(iso)
    require((sha, disc.dol_sha1(iso)) == disc.SUPPORTED['GZLP01'], 'Image differs from the verified PAL disc')
    entries, paths = disc.read_fst(iso)
    records = table(package, paths)
    terminal = {(s, n) for s, n, _ in rooms()}
    found, mapped, metadata = set(), set(), set()
    rows, counters, flips = [], Counter(), Counter()
    for i, path in enumerate(paths):
        match = STAGE.fullmatch(path)
        if not match and path != ALWAYS:
            continue
        entry = entries[i]
        source = members(iso, entry['offset'], entry['size'])
        native = members(package, *records[i][1:])
        require(source.keys() == native.keys(), f'{path} changes the member list')
        stage, num = match.groups() if match else ('Always', None)
        key = (stage, int(num)) if num else None
        if key:
            found.add(key)
        counts = Counter()
        layers = sorted(int(name[1:-4]) for name in source if name.startswith('s'))
        if layers:
            mapped.add(key)
            floors = room_floors(source.get('room.dzr'))
            for n in layers:
                if n in floors:
                    counts['same_floor_2dma'] += 1
                elif any(123 <= other < n for other in floors):
                    counts['lower_floor_2dma'] += 1
                else:
                    counts['no_matching_2dma'] += 1
                    continue
                metadata.add(key)
        require({v for v in source if v.startswith('m')} ==
                {f'm{n}.{ext}' for n in layers for ext in ('amp', 'bti')}, f'Incomplete map set at {path}')
        if path == ALWAYS:
            require(MARKERS <= source.keys(), 'Missing marker masks')
        for name, src in sorted(source.items()):
            try:
                dst = native[name]
                if name == 'room.dzr':
                    require(src == dst, 'Room metadata differs')
                    counts['room_metadata'] += 1
                elif name.endswith('.amp'):
                    n = int(name[1:-4])
                    header = source[f'm{n}.bti']
                    tile_count = disc.u16(header, 2) // 8 * ((disc.u16(header, 4) + 7) // 8)
                    grid = compare_grid(src, dst, tile_count)
                    flips.update(grid)
                    counts['amp_entries'] += sum(grid.values())
                else:
                    amount = compare_image(name, src, dst)
                    role = ('marker' if name in MARKERS else 'chart' if name.startswith('dmap')
                            else 'detail' if name.startswith('m') else 'overview')
                    counts[role] += 1
                    counts['tiles' if role == 'detail' else role + '_pixels'] += amount
            except ValueError as exc:
                raise ValueError(f'{path}/{name}: {exc}') from exc
        counters.update(counts)
        if key or counts:
            rows.append(dict(stage=stage, room=num or '', terminal=int(key in terminal),
                             floors=' '.join(map(str, layers)), **counts))
    require(terminal <= found and mapped and counters['tiles'], 'Incomplete scan')
    package.seek(0)
    totals = dict(scope='Static asset comparison only. 2DMA matches do not verify runtime availability or placement.',
                  iso_sha1=sha, package_sha256=hashlib.file_digest(package, 'sha256').hexdigest(),
                  room_archives=len(found), room_archives_with_maps=len(mapped), map_stages=len({s for s, _ in mapped}),
                  terminal_rooms=len(terminal), terminal_rooms_with_maps=len(terminal & mapped),
                  terminal_rooms_without_maps=len(terminal - mapped),
                  rooms_with_maps_and_matching_2dma=len(metadata),
                  terminal_rooms_with_maps_and_matching_2dma=len(terminal & metadata),
                  sea_with_maps_and_matching_2dma=sorted(n for s, n in metadata if s == 'sea'),
                  amp_flips=dict(zip(('none', 'x', 'y', 'xy'), (flips[i] for i in range(4)))), **counters)
    return rows, totals


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--iso', type=Path, default=ROOT / 'The Wind Waker EU.iso')
    parser.add_argument('--package', type=Path, default=ROOT / 'Build/convert/data.waker')
    args = parser.parse_args()
    with args.iso.open('rb') as iso, args.package.open('rb') as package:
        rows, totals = inspect(iso, package)
    base = ROOT / 'Build/tmp/map-assets-pal'
    base.parent.mkdir(parents=True, exist_ok=True)
    with base.with_suffix('.csv').open('w', newline='') as f:
        table = csv.DictWriter(f, fieldnames=['stage', 'room', 'terminal', 'floors'] +
                               sorted(set().union(*(r.keys() for r in rows)) - {'stage', 'room', 'terminal', 'floors'}),
                               restval=0)
        table.writeheader()
        table.writerows(rows)
    report = json.dumps(totals, indent=2)
    base.with_suffix('.json').write_text(report + '\n')
    print(report)


if __name__ == '__main__':
    main()
