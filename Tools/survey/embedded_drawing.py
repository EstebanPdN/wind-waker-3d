#!/usr/bin/env python3
"""Explains the drawing data that lies inside the original's programs.

The original keeps some of its drawings (grass, trees, flags, shadows, lines) as arrays in main.dol and in the
actors' files instead of in model files. This tool reads those arrays from the owner's disc image and says in words
what each of them holds: how a pixel gets its colour, how it goes into the picture, which triangles are drawn. The
native versions in Source/game are written from that text. It is a help for reading, nothing of it runs in the game.

    embedded_drawing.py <disc image> <folder with the asset headers> [part of a name]
"""
import glob
import re
import struct
import sys

if len(sys.argv) < 3:
    sys.exit(__doc__)

image = open(sys.argv[1], "rb")
wanted = sys.argv[3] if len(sys.argv) > 3 else ""


def at(offset, size):
    image.seek(offset)
    return image.read(size)


def unpacked(data):
    if data[:4] != b"Yaz0":
        return data
    size = struct.unpack(">I", data[4:8])[0]
    out, i = bytearray(), 16
    while len(out) < size:
        code = data[i]
        i += 1
        for bit in range(8):
            if len(out) >= size:
                break
            if code & (0x80 >> bit):
                out.append(data[i])
                i += 1
                continue
            a, b = data[i], data[i + 1]
            i += 2
            back = ((a & 15) << 8 | b) + 1
            count = a >> 4
            if count:
                count += 2
            else:
                count = data[i] + 0x12
                i += 1
            for _ in range(count):
                out.append(out[-back])
    return bytes(out)


table_offset, table_size = struct.unpack(">II", at(0x424, 8))
table = at(table_offset, table_size)
entries = struct.unpack(">I", table[8:12])[0]
files, folders = {}, [("", entries)]
for number in range(1, entries):
    word, a, b = struct.unpack(">III", table[number * 12:number * 12 + 12])
    while number >= folders[-1][1]:
        folders.pop()
    start = entries * 12 + (word & 0xFFFFFF)
    path = folders[-1][0] + "/" + table[start:table.index(b"\0", start)].decode("shift-jis", "replace")
    if word >> 24:
        folders.append((path, b))
    else:
        files[path.lower()] = (a, b)

program_offset = struct.unpack(">I", at(0x420, 4))[0]
head = at(program_offset, 0x100)
sections = [struct.unpack(">I", head[base + i * 4:base + i * 4 + 4])[0] for base in (0, 0x48, 0x90) for i in range(18)]


def from_program(address, size):
    for i in range(18):
        offset, place, length = sections[i], sections[18 + i], sections[36 + i]
        if length and place <= address < place + length:
            return at(program_offset + offset + address - place, size)
    return None


archives = {}


def from_archive(path):
    if not archives:
        data = unpacked(at(*files["/res/rels.arc" if "/res/rels.arc" in files else "/rels.arc"]))
        info = 0x20
        nodes, node_at, count, entry_at, _, text_at = struct.unpack(">6I", data[info:info + 24])
        body = struct.unpack(">I", data[0xC:0x10])[0] + 0x20

        def walk(node, where):
            _, name_at, _, number, first = struct.unpack(">IIHHI", data[info + node_at + node * 16:info + node_at + node * 16 + 16])
            for i in range(first, first + number):
                e = data[info + entry_at + i * 20:info + entry_at + i * 20 + 20]
                _, _, kind, name, start, length = struct.unpack(">HHBxHII", e[:16])
                begin = info + text_at + name
                text = data[begin:data.index(b"\0", begin)].decode("ascii")
                if text in (".", ".."):
                    continue
                if kind & 2:
                    walk(start, where + text + "/")
                else:
                    archives[(where + text).lower()] = data[body + start:body + start + length]
        walk(0, "")
    for name, data in archives.items():
        if name.endswith(path.lower().split("/")[-1]):
            return unpacked(data)
    return None


def from_file(path, section, offset, size):
    if path.startswith("RELS.arc:"):
        data = from_archive(path[9:])
    else:
        entry = files.get("/" + path.lower())
        data = unpacked(at(*entry)) if entry else None
    if data is None:
        return None
    where = struct.unpack(">I", data[0x10:0x14])[0]
    start = struct.unpack(">I", data[where + section * 8:where + section * 8 + 4])[0] & ~1
    return data[start + offset:start + offset + size]


# ---- Words ----

COLOR = ["before", "before.a", "C0", "C0.a", "C1", "C1.a", "C2", "C2.a", "image", "image.a", "raster", "raster.a", "1", "1/2", "konst", "0"]
ALPHA = ["before", "C0", "C1", "C2", "image", "raster", "konst", "0"]
COMPARE = ["never", "less", "equal", "less or equal", "greater", "not equal", "greater or equal", "always"]
FACTOR_S = ["0", "1", "dst", "1-dst", "src.a", "1-src.a", "dst.a", "1-dst.a"]
FACTOR_D = ["0", "1", "src", "1-src", "src.a", "1-src.a", "dst.a", "1-dst.a"]
FORMAT = {0: "I4", 1: "I8", 2: "IA4", 3: "IA8", 4: "RGB565", 5: "RGB5A3", 6: "RGBA8", 8: "C4", 9: "C8", 10: "C14", 14: "CMPR"}
RASTER = ["colour 0", "colour 1", "?", "?", "?", "bump", "bump n", "zero"]
REGISTER = ["C before", "C0", "C1", "C2"]


def konst(n, alpha):
    if n < 8:
        return ["1", "7/8", "3/4", "5/8", "1/2", "3/8", "1/4", "1/8"][n]
    if not alpha and 12 <= n < 16:
        return "K%d" % (n - 12)
    if n >= 16:
        return "K%d.%s" % ((n - 16) & 3, "rgba"[(n - 16) >> 2])
    return "?%d" % n


def expression(a, b, c, d, bias, sub, clamp, scale, to, one, zero):
    if bias == 3:
        kind = ["red", "green-red", "blue-green-red", "each part"][scale]
        text = "%s + (%s %s %s by %s ? %s : 0)" % (d, a, "==" if sub else ">", b, kind, c)
    else:
        if c == zero or a == b:
            text = a
        elif c == one:
            text = b
        elif a == zero:
            text = "%s * %s" % (b, c)
        elif b == zero:
            text = "%s * (1 - %s)" % (a, c)
        else:
            text = "mix(%s, %s, by %s)" % (a, b, c)
        if text == zero:
            text = d
        elif sub:
            text = "%s - %s" % (d, text)
        elif d != zero:
            text = "%s + %s" % (text, d)
        text = {0: text, 1: "(%s) + 1/2" % text, 2: "(%s) - 1/2" % text}[bias]
        text = {0: text, 1: "2 (%s)" % text, 2: "4 (%s)" % text, 3: "(%s) / 2" % text}[scale]
    return ("" if to == 0 else REGISTER[to] + " = ") + text + ("" if clamp else "   [not clamped]")


class Recipe:
    def __init__(self):
        self.bp, self.xf, self.cp, self.shapes, self.colors = {}, {}, {}, [], {}

    def write(self, register, value):
        mask = self.bp.pop(0xFE, 0xFFFFFF)
        self.bp[register] = (self.bp.get(register, 0) & ~mask) | (value & mask)
        if register == 0xFE:
            self.bp[0xFE] = value
        elif 0xE0 <= register < 0xE8:
            self.colors[(register, value >> 23)] = value

    def words(self):
        out, bp = [], self.bp
        mode = bp.get(0x00)
        stages = 16
        if mode is not None:
            stages = (mode >> 10 & 15) + 1
            out.append("%d coordinates, %d colour channels, %d stages, %d bends, cull %s" % (mode & 15, mode >> 4 & 7, stages, mode >> 16 & 7, ["none", "back", "front", "all"][mode >> 14 & 3]))
        for n, name in ((0x100E, "colour 0"), (0x1010, "alpha 0"), (0x100F, "colour 1"), (0x1011, "alpha 1")):
            if n in self.xf:
                v = self.xf[n]
                lights = (v >> 2 & 15) | (v >> 11 & 15) << 4
                out.append("%s: %s from %s, ambient from %s, lights %s, %s, %s" % (name, "lit" if v & 2 else "plain material", "vertex" if v & 1 else "register", "vertex" if v & 64 else "register", [i for i in range(8) if lights >> i & 1], ["no diffuse", "signed", "clamped"][v >> 7 & 3], "attenuation" if v & 512 else "no attenuation"))
        for n, name in ((0x100A, "ambient 0"), (0x100B, "ambient 1"), (0x100C, "material 0"), (0x100D, "material 1")):
            if n in self.xf:
                out.append("%s %08X" % (name, self.xf[n]))
        for i in range(8):
            if 0x1040 + i in self.xf:
                v = self.xf[0x1040 + i]
                row = v >> 7 & 31
                source = {0: "position", 1: "normal", 2: "colour", 3: "bent t", 4: "bent b"}.get(row, "texture %d" % (row - 5))
                out.append("coordinate %d: %s from %s%s" % (i, ["matrix", "bump", "lit colour 0", "lit colour 1"][v >> 4 & 7], source, ", divided" if v & 2 else ""))
                if 0x1050 + i in self.xf:
                    p = self.xf[0x1050 + i]
                    out.append("    then matrix %d%s" % (p & 63, ", normalized" if p & 256 else ""))
        for i, (a, b) in enumerate(((0x1018, "matrices 0"), (0x1019, "matrices 1"))):
            if a in self.xf:
                v = self.xf[a]
                out.append("%s: %s" % (b, [v >> 6 * k & 63 for k in range(5)]))
        for i in range(8):
            base = (0x80 if i < 4 else 0xA0) + (i & 3)
            if base + 8 in bp:
                v = bp[base + 8]
                out.append("image %d: %d x %d %s" % (i, (v & 1023) + 1, (v >> 10 & 1023) + 1, FORMAT.get(v >> 20 & 15, "?")))
            if base in bp:
                v = bp[base]
                wrap = ["clamp", "repeat", "mirror", "?"]
                out.append("image %d: s %s, t %s, enlarged %s, reduced %s" % (i, wrap[v & 3], wrap[v >> 2 & 3], "linear" if v & 16 else "near", ["near", "near mip near", "near mip linear", "?", "linear", "linear mip near", "linear mip linear", "?"][v >> 5 & 7]))
        swap = {}
        for t in range(4):
            if 0xF6 + 2 * t in bp and 0xF7 + 2 * t in bp:
                a, b = bp[0xF6 + 2 * t], bp[0xF7 + 2 * t]
                swap[t] = "".join("rgba"[k] for k in (a & 3, a >> 2 & 3, b & 3, b >> 2 & 3))
        for i in range(stages):
            order = bp.get(0x28 + i // 2)
            color, alpha = bp.get(0xC0 + 2 * i), bp.get(0xC1 + 2 * i)
            if color is None and alpha is None:
                continue
            select = bp.get(0xF6 + i // 2)
            line = "stage %d" % i
            if order is not None:
                o = order >> (12 if i & 1 else 0)
                line += ": %s, %s" % ("image %d at coordinate %d" % (o & 7, o >> 3 & 7) if o & 64 else "no image", RASTER[o >> 7 & 7])
            ks = ka = "K?"
            if select is not None:
                ks, ka = konst(select >> (14 if i & 1 else 4) & 31, False), konst(select >> (19 if i & 1 else 9) & 31, True)
            if alpha is not None:
                rs, ts = alpha & 3, alpha >> 2 & 3
                if swap.get(ts, "rgba") != "rgba" or ts and ts not in swap:
                    line += ", image as %s" % swap.get(ts, "table %d" % ts)
                if swap.get(rs, "rgba") != "rgba" or rs and rs not in swap:
                    line += ", raster as %s" % swap.get(rs, "table %d" % rs)
            out.append(line)
            if color is not None:
                p = [COLOR[color >> s & 15] for s in (12, 8, 4, 0)]
                p = [ks if x == "konst" else x for x in p]
                out.append("    colour: " + expression(*p, color >> 16 & 3, color >> 18 & 1, color >> 19 & 1, color >> 20 & 3, color >> 22 & 3, "1", "0"))
            if alpha is not None:
                p = [ALPHA[alpha >> s & 7] for s in (13, 10, 7, 4)]
                p = [ka if x == "konst" else x for x in p]
                out.append("    alpha:  " + expression(*p, alpha >> 16 & 3, alpha >> 18 & 1, alpha >> 19 & 1, alpha >> 20 & 3, alpha >> 22 & 3, "1", "0"))
            if bp.get(0x10 + i):
                out.append("    bent: %06X" % bp[0x10 + i])
        for n in range(4):
            for konstant in (0, 1):
                a, b = self.colors.get((0xE0 + 2 * n, konstant)), self.colors.get((0xE1 + 2 * n, konstant))
                if a is not None and b is not None:
                    def signed(v):
                        return v - 2048 if v >= 1024 else v
                    out.append("%s = %s" % ("K%d" % n if konstant else REGISTER[n], [signed(a & 2047), signed(b >> 12 & 2047), signed(b & 2047), signed(a >> 12 & 2047)]))
        if 0xF3 in bp:
            v = bp[0xF3]
            out.append("alpha test: %s %d %s %s %d" % (COMPARE[v >> 16 & 7], v & 255, ["and", "or", "xor", "xnor"][v >> 22 & 3], COMPARE[v >> 19 & 7], v >> 8 & 255))
        if 0x41 in bp:
            v = bp[0x41]
            kind = "blend %s, %s" % (FACTOR_S[v >> 8 & 7], FACTOR_D[v >> 5 & 7]) if v & 1 else "logic %d" % (v >> 12 & 15) if v & 2 else "no blend"
            if v & 1 and v & 2048:
                kind = "dst - src"
            out.append("%s, writes%s%s%s" % (kind, " colour" if v & 8 else "", " alpha" if v & 16 else "", " nothing" if not v & 24 else ""))
        if 0x42 in bp and bp[0x42] & 256:
            out.append("alpha written: %d" % (bp[0x42] & 255))
        if 0x40 in bp:
            v = bp[0x40]
            out.append("depth: %s%s" % (COMPARE[v >> 1 & 7] if v & 1 else "not tested", ", written" if v & 16 and v & 1 else ""))
        if 0x43 in bp:
            v = bp[0x43]
            out.append("depth compared %s the image" % ("before" if v & 64 else "after"))
        fog = {0xEE: "a", 0xEF: "b magnitude", 0xF0: "b shift", 0xF1: "c and kind", 0xF2: "colour", 0xE8: "range"}
        for n in sorted(fog):
            if n in bp:
                out.append("fog %s %06X" % (fog[n], bp[n]))
        for n in sorted(self.cp):
            out.append("vertex register %02X = %08X" % (n, self.cp[n]))
        known = set([0, 0x40, 0x41, 0x42, 0x43, 0xF3, 0xFE] + list(range(0x10, 0x20)) + list(range(0x28, 0x30)) + list(range(0x80, 0x84)) + list(range(0x88, 0x8C)) + list(range(0xA0, 0xA4)) + list(range(0xA8, 0xAC)) + list(range(0xC0, 0xE8)) + list(range(0xF6, 0xFE)) + list(fog))
        rest = ["%02X=%06X" % (n, bp[n]) for n in sorted(bp) if n not in known]
        if rest:
            out.append("other registers: " + " ".join(rest))
        rest = ["%04X=%08X" % (n, self.xf[n]) for n in sorted(self.xf) if n not in (0x100A, 0x100B, 0x100C, 0x100D, 0x100E, 0x100F, 0x1010, 0x1011, 0x1018, 0x1019) and not 0x1040 <= n < 0x1058]
        if rest:
            out.append("other places: " + " ".join(rest))
        return out


SHAPE = {0x80: "quads", 0x90: "triangles", 0x98: "strip", 0xA0: "fan", 0xA8: "lines", 0xB0: "line strip", 0xB8: "points"}


def read(data, stride):
    """The recipe, or None where the bytes make no sense with vertices of this many bytes."""
    r, i = Recipe(), 0
    while i < len(data):
        op = data[i]
        i += 1
        if op == 0:
            continue
        if op == 0x61 and i + 4 <= len(data):
            r.write(data[i], int.from_bytes(data[i + 1:i + 4], "big"))
            i += 4
        elif op == 0x08 and i + 5 <= len(data):
            r.cp[data[i]] = int.from_bytes(data[i + 1:i + 5], "big")
            i += 5
        elif op == 0x10 and i + 4 <= len(data):
            count, first = struct.unpack(">HH", data[i:i + 4])
            i += 4
            if count > 63 or i + 4 * (count + 1) > len(data):
                return None
            for k in range(count + 1):
                r.xf[first + k] = struct.unpack(">I", data[i:i + 4])[0]
                i += 4
        elif op & 0xF8 in SHAPE and stride and i + 2 <= len(data):
            count = struct.unpack(">H", data[i:i + 2])[0]
            i += 2
            if not count or i + count * stride > len(data):
                return None
            r.shapes.append((SHAPE[op & 0xF8], op & 7, [data[i + k * stride:i + (k + 1) * stride] for k in range(count)]))
            i += count * stride
        else:
            return None
    return r


for header in sorted(glob.glob(sys.argv[2] + "/*.h")):
    text = open(header, encoding="utf-8", errors="replace").read()
    m = re.search(r"^// (\w+): (.*?), 0x([0-9a-f]+) bytes, filled from the disc", text, re.M)
    if not m or wanted.lower() not in (header.split("/")[-1] + " " + m[2]).lower():
        continue
    name, place, size = m[1], m[2], int(m[3], 16)
    p = re.search(r"main\.dol \.\w+ 0x([0-9a-f]+)", place)
    if p:
        data = from_program(int(p[1], 16), size)
    else:
        p = re.search(r"(\S+) \.data \(section (\d+)\) \+0x([0-9a-f]+)", place)
        data = from_file(p[1], int(p[2]), int(p[3], 16), size)
    print("==== %s   (%s, %d bytes)   %s" % (name, place, size, header.split("/")[-1]))
    if data is None or len(data) != size:
        print("not found")
        continue
    if "DL" in name or "Mat" in name:
        plain = read(data, 0)
        if plain:
            print("\n".join("  " + l for l in plain.words()))
            continue
        fits = [(s, r) for s, r in ((s, read(data, s)) for s in range(1, 17)) if r]
        if not fits:
            print("  not understood: " + data[:64].hex(" "))
            continue
        for stride, r in fits:
            print("  with %d bytes a vertex:" % stride)
            print("\n".join("    " + l for l in r.words()))
            for kind, form, points in r.shapes[:400]:
                print("    %s of %d (format %d): %s" % (kind, len(points), form, " ".join(".".join("%d" % b for b in p) for p in points[:40])))
    elif "TEX" in name or name in ("black_tex", "font_data"):
        print("  an image")
    elif "PAL" in name:
        print("  colours of an image: " + data.hex(" ", 2))
    elif "olor" in name:
        print("  " + " ".join(data[i:i + 4].hex() for i in range(0, size, 4)))
    elif "pos" in name.lower():
        v = struct.unpack(">%df" % (size // 4), data[:size // 4 * 4])
        if all(x == 0 or 1e-20 < abs(x) < 1e6 for x in v):
            print("\n".join("  %3d: %s" % (i // 3, " ".join("%g" % x for x in v[i:i + 3])) for i in range(0, len(v), 3)))
        else:
            v = struct.unpack(">%dh" % (size // 2), data[:size // 2 * 2])
            print("  whole numbers: " + " ".join(str(x) for x in v))
    else:
        v = struct.unpack(">%df" % (size // 4), data[:size // 4 * 4])
        if all(x == 0 or 1e-20 < abs(x) < 1e6 for x in v):
            print("  " + " ".join("(%g %g)" % v[i:i + 2] for i in range(0, len(v) - 1, 2)))
        else:
            print("  " + data[:256].hex(" ", 4))
