#!/usr/bin/env python3
"""Check a GameCube disc image of The Wind Waker (GZLE01 or GZLP01 revision 0) without the full-image hash.

An image whose padding was removed ("trimmed") has another SHA-1 than the untouched dump although every
file in it is intact. This tool therefore checks what the port really reads:

  * the disc header (game id, revision, magic word);
  * the file table: every file lies inside the image, no two files overlap;
  * main.dol and every relocatable module (REL) against the SHA-1 values of the public decompilation
    project when a regional config.yml or build.sha1 is supplied;
  * every RARC archive, and every Yaz0 stream inside the image, decodes to its declared size.

It only reads the image and prints counts and hashes. It never writes disc data anywhere.

Usage: python3 -I Tools/mac/check_disc.py <image.iso> [--config <tww>/config/GZLP01/build.sha1]
"""
import argparse
import hashlib
import re
import struct
import sys

FULL_DISC_SIZE = 1459978240


def u32(b, o):
    return struct.unpack_from(">I", b, o)[0]


def yaz0_decode(src, start=0):
    """Return the decoded bytes of the Yaz0 stream at src[start:], or raise ValueError."""
    if src[start:start + 4] != b"Yaz0":
        raise ValueError("not Yaz0")
    size = u32(src, start + 4)
    out = bytearray()
    pos = start + 16
    end = len(src)
    while len(out) < size:
        if pos >= end:
            raise ValueError("stream ends early")
        code = src[pos]
        pos += 1
        for bit in range(7, -1, -1):
            if len(out) >= size:
                break
            if code >> bit & 1:
                out.append(src[pos])
                pos += 1
            else:
                a, b = src[pos], src[pos + 1]
                pos += 2
                dist = ((a & 15) << 8 | b) + 1
                n = a >> 4
                if n == 0:
                    n = src[pos] + 0x12
                    pos += 1
                else:
                    n += 2
                if dist > len(out):
                    raise ValueError("reference before the start")
                if dist >= n:
                    out += out[-dist:len(out) - dist + n]
                else:
                    for _ in range(n):
                        out.append(out[-dist])
    return bytes(out[:size])


def read_fst(image, fst_offset, fst_size):
    image.seek(fst_offset)
    fst = image.read(fst_size)
    count = u32(fst, 8)
    names = count * 12
    files = []
    stack = [("", count)]
    for i in range(1, count):
        while i >= stack[-1][1]:
            stack.pop()
        word, offset, length = struct.unpack_from(">III", fst, i * 12)
        begin = names + (word & 0xFFFFFF)
        name = fst[begin:fst.index(b"\0", begin)].decode("shift_jis", "replace")
        path = stack[-1][0] + "/" + name
        if word >> 24:
            stack.append((path, length))
        else:
            files.append((path, offset, length))
    return files


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("image")
    parser.add_argument("--config", help="config.yml or build.sha1 of zeldaret/tww with the module hashes")
    args = parser.parse_args()
    problems = []

    with open(args.image, "rb") as image:
        image.seek(0, 2)
        size = image.tell()
        image.seek(0)
        head = image.read(0x440)
        print(f"image: {size} bytes ({'full size' if size == FULL_DISC_SIZE else 'trimmed, full size is %d' % FULL_DISC_SIZE})")
        if len(head) != 0x440:
            print("PROBLEM: truncated disc header")
            return 1
        print(f"id: {head[:6].decode('ascii', 'replace')} revision {head[7]} magic {u32(head, 0x1C):08X}")
        if head[:6] not in (b"GZLE01", b"GZLP01") or head[6:8] != bytes(2) or u32(head, 0x1C) != 0xC2339F3D:
            print("PROBLEM: expected GZLE01 or GZLP01 revision 0")
            return 1
        dol_offset, fst_offset, fst_size = u32(head, 0x420), u32(head, 0x424), u32(head, 0x428)

        image.seek(dol_offset)
        dol_head = image.read(0x100)
        dol_size = max(u32(dol_head, i * 4) + u32(dol_head, 0x90 + i * 4) for i in range(18))
        image.seek(dol_offset)
        hashes = {"main.dol": hashlib.sha1(image.read(dol_size)).hexdigest()}

        files = read_fst(image, fst_offset, fst_size)
        total = sum(length for _, _, length in files)
        print(f"files: {len(files)}, {total} bytes")
        previous_end, previous = 0, ""
        for path, offset, length in sorted(files, key=lambda f: f[1]):
            if offset + length > size:
                problems.append(f"{path} ends outside the image")
            if length and offset < previous_end:
                problems.append(f"{path} overlaps {previous}")
            if length:
                previous_end, previous = offset + length, path

        rarc = yaz0 = 0
        rels = {}
        for path, offset, length in files:
            if not length or offset + length > size:
                continue
            lower = path.lower()
            if not lower.endswith((".arc", ".rel", ".szs", ".yaz0", ".str")):
                continue
            image.seek(offset)
            data = image.read(length)
            try:
                if data[:4] == b"Yaz0":
                    data = yaz0_decode(data)
                    yaz0 += 1
                if lower.endswith(".rel"):
                    rels[path.rsplit("/", 1)[1]] = hashlib.sha1(data).hexdigest()
                    continue
                if data[:4] == b"RARC":
                    if u32(data, 4) > len(data):
                        raise ValueError("RARC is shorter than its header says")
                    rarc += 1
                    if lower.endswith("rels.arc"):
                        # The modules that live in the RELS archive.
                        info, first = 0x20, u32(data, 0xC) + 0x20
                        n_entries, entries = u32(data, info + 8), info + u32(data, info + 12)
                        strings = info + u32(data, info + 20)
                        for i in range(n_entries):
                            e = entries + i * 20
                            kind = data[e + 4]
                            name_at = strings + (u32(data, e + 4) & 0xFFFFFF)
                            name = data[name_at:data.index(b"\0", name_at)].decode("ascii", "replace")
                            if kind & 2 or not name.endswith(".rel"):
                                continue
                            body = data[first + u32(data, e + 8):][:u32(data, e + 12)]
                            if body[:4] == b"Yaz0":
                                body = yaz0_decode(body)
                                yaz0 += 1
                            rels[name] = hashlib.sha1(body).hexdigest()
            except (ValueError, IndexError) as error:
                problems.append(f"{path}: {error}")
        print(f"archives: {rarc} RARC, {yaz0} Yaz0 streams decoded, {len(rels)} modules")

    if args.config:
        text = open(args.config, encoding="utf-8").read()
        match = re.search(r"^object:.*?main\.dol\s*\nhash:\s*([0-9a-f]{40})", text, re.M | re.S)
        expected = {"main.dol": match.group(1)} if match else {}
        for name, digest in re.findall(r"object:\s*\S*?([\w-]+\.rel)\s*\n\s*hash:\s*([0-9a-f]{40})", text):
            expected[name] = digest
        # European config.yml omits module hashes. Its accompanying build.sha1
        # identifies the same DOL and each covered REL by its build output path.
        for digest, region, name in re.findall(
                r"^([0-9a-f]{40})\s+build/(GZL[EP]01)/(?:[^/\s]+/)*([^/\s]+)$", text, re.M):
            if region.encode() != head[:6]:
                raise ValueError(f"{region} module list does not match this disc")
            if name == 'framework.dol':
                expected['main.dol'] = digest
            elif name.endswith('.rel'):
                expected[name] = digest
        if 'main.dol' not in expected or len(expected) < 2:
            problems.append("No complete module hash list. Supply the region's build.sha1.")
        # The disc spells two modules with another letter case than the decompilation's file names.
        have = {name.lower(): digest for name, digest in dict(rels, **hashes).items()}
        good = sum(have.get(name.lower()) == digest for name, digest in expected.items())
        for name, digest in sorted(expected.items()):
            if have.get(name.lower()) != digest:
                problems.append(f"{name}: SHA-1 {have.get(name.lower(), 'missing')}, expected {digest}")
        print(f"code: {good} of {len(expected)} executables match the decompilation's hashes")

    for line in problems[:40]:
        print("PROBLEM:", line)
    print("result:", "PASS" if not problems else f"{len(problems)} problems")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
