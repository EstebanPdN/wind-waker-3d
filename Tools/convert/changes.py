"""Writes what differs between two data files of the console into a small file.

    python3 -I Tools/convert/changes.py <base.dat> <new.dat> <windwaker.changes>

The console reads /3ds/WindWaker/windwaker.changes first if it was made for the windwaker.dat that lies beside it
(Source/platforms/3ds/system/dvd.cpp). Both files must come from the same disc: the numbers of the files are the same.
"""
import struct
import sys

HEADER = struct.Struct("<8sI8s7I4I")  # port/data_file.hpp
ENTRY = struct.Struct("<3I")
ALIGN = 0x200
FOLDER = 0x80000000


def table(f):
    f.seek(0)
    h = list(HEADER.unpack(f.read(HEADER.size)))
    if h[0] != b"WW3DSDAT" or not h[1]:
        sys.exit(f"{f.name} is not a finished data file")
    f.seek(h[4])
    raw = f.read(h[3] * ENTRY.size)
    return h, [list(e) for e in ENTRY.iter_unpack(raw)]


def total(entries):
    s = 2166136261
    for _, offset, size in entries:
        s = ((s ^ offset) * 16777619) & 0xFFFFFFFF
        s = ((s ^ size) * 16777619) & 0xFFFFFFFF
    return s


def main():
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    with open(sys.argv[1], "rb") as old, open(sys.argv[2], "rb") as new, open(sys.argv[3], "wb") as out:
        h0, e0 = table(old)
        h1, e1 = table(new)
        if len(e0) != len(e1) or h0[7] != h1[7]:
            sys.exit("the two files have different tables or formats")
        h1[10], h1[11] = h0[9], total(e0)
        out.write(HEADER.pack(*h1))
        h1[4] = HEADER.size
        out.write(b"".join(ENTRY.pack(*e) for e in e1))
        written, files, bytes_ = {}, 0, 0
        for a, b in zip(e0, e1):
            if a[0] & FOLDER:
                continue
            old.seek(a[1]), new.seek(b[1])
            place, size = b[1], b[2]
            data = new.read(size)
            if size == 0 or (size == a[2] and old.read(size) == data):
                b[1] = b[2] = 0
                continue
            if place not in written:
                out.write(bytes(-out.tell() % ALIGN))
                written[place] = out.tell()
                out.write(data)
                bytes_ += size
            b[1] = written[place]
            files += 1
        out.write(bytes(-out.tell() % ALIGN))
        h1[9] = out.tell()
        out.seek(0)
        out.write(HEADER.pack(*h1))
        out.write(b"".join(ENTRY.pack(*e) for e in e1))
    print(f"{files} files, {bytes_ / 1048576:.1f} MB")


main()
