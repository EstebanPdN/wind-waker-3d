#!/usr/bin/env python3
"""Turns the counts of a WW_TRAIN build (training.gcfn, see system/training.cpp) into the files that the compiler reads
when it builds the real program (cmake/training.cmake).

usage: training.py unpack TRAINING OUTPUT_FOLDER
       training.py pack TRAINING.gcfn STORED.xz

unpack  writes one .gcda for each unit of the program, named after its source; TRAINING may be the stored .xz
pack    keeps the counts small enough for the repository"""
import lzma, pathlib, re, struct, sys

NAME, DATA = 0x6763666E, 0x67636461  # "gcfn", "gcda"
ARCS, SUMMARY = 0x01A10000, 0xA1000000


def units(raw):
    """(path of the object, its counts) for each unit. Every record is a tag and a length in bytes; a length below zero
    stands for counters that are all zero and are left out."""
    at = 0
    while at < len(raw):
        magic, version, length = struct.unpack_from('<III', raw, at)
        if magic != NAME: raise SystemExit(f'{at:#x}: no name')
        name = raw[at + 12:at + 12 + length].split(b'\0')[0].decode()
        at += 12 + length
        if struct.unpack_from('<I', raw, at)[0] != DATA: raise SystemExit(f'{at:#x}: no counts for {name}')
        start = at
        at += 16  # magic, version, stamp, checksum
        while at + 8 <= len(raw):
            tag, size = struct.unpack_from('<Ii', raw, at)
            if tag == NAME: break
            at += 8 + max(size, 0) if tag else 4  # A zero ends the counts
        if at + 8 > len(raw): at = len(raw)
        yield name, raw[start:at]


def most(data):
    """The highest count of a unit."""
    at, high = 16, 0
    while at + 8 <= len(data):
        tag, size = struct.unpack_from('<Ii', data, at)
        if tag == ARCS and size > 0: high = max(high, *struct.unpack_from(f'<{size // 8}Q', data, at + 8))
        at += 8 + max(size, 0) if tag else 4
    return high


def main():
    if len(sys.argv) != 4 or sys.argv[1] not in ('pack', 'unpack'): raise SystemExit(__doc__)
    raw = pathlib.Path(sys.argv[2]).read_bytes()
    if raw[:6] == b'\xfd7zXZ\0': raw = lzma.decompress(raw)
    # The program knows its units by the whole path of their objects; from "Source" on is enough, and no folder of this
    # computer goes into the repository.
    found = [(re.sub(r'.*/Source/|\.gcda$', '', name), data) for name, data in units(raw)]
    if sys.argv[1] == 'pack':
        out = bytearray()
        for name, data in found:
            path = b'Source/' + name.encode() + b'\0'
            path = b'/' + path + b'\0' * (-(len(path) + 1) % 4)
            out += struct.pack('<III', NAME, struct.unpack_from('<I', data, 4)[0], len(path)) + path + data
        pathlib.Path(sys.argv[3]).write_bytes(lzma.compress(bytes(out), preset=9 | lzma.PRESET_EXTREME))
        print(f'{len(found)} units, {len(raw)} bytes, stored in {pathlib.Path(sys.argv[3]).stat().st_size}')
        return
    folder = pathlib.Path(sys.argv[3])
    folder.mkdir(parents=True, exist_ok=True)
    # Often or not is measured against the highest count of the whole program, which the console does not write.
    summary = struct.pack('<IIII', SUMMARY, 8, 1, min(max(most(data) for _, data in found), 0xFFFFFFFF))
    wanted = {name.replace('/', '#') + '.gcda': data[:16] + summary + data[16:] for name, data in found}
    for old in folder.glob('*.gcda'):
        if old.name not in wanted: old.unlink()
    for name, data in wanted.items():
        file = folder / name
        if not file.exists() or file.read_bytes() != data: file.write_bytes(data)
    print(f'{len(wanted)} units')


main()
