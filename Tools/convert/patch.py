"""Writes the sectors that differ between two data files of the same layout, to change the one on a console in place.

    python3 -I Tools/convert/patch.py OLD.waker NEW.waker data.patch

A test build that finds /3ds/WindWaker/data.patch when it starts writes the sectors into data.waker and removes it
(Source/platforms/3ds/main.cpp). Both files must have the same size and the same table: a file whose parts have moved is
sent whole instead.
"""
import struct
import sys

SECTOR = 512
HEADER = struct.Struct("<8s4I")  # Magic, size of the data file, sum of its table, runs, sectors


def main():
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    with open(sys.argv[1], "rb") as old, open(sys.argv[2], "rb") as new:
        head = old.read(SECTOR)
        if head != new.read(SECTOR):
            sys.exit("the tables differ: send the whole file")
        size, table = struct.unpack_from("<I", head, 44)[0], struct.unpack_from("<I", head, 60)[0]
        runs, at = [], SECTOR
        while True:
            a, b = old.read(1 << 22), new.read(1 << 22)
            if len(a) != len(b):
                sys.exit("the sizes differ: send the whole file")
            if not a:
                break
            if a != b:
                for o in range(0, len(a), SECTOR):
                    if a[o:o + SECTOR] == b[o:o + SECTOR]:
                        continue
                    if runs and runs[-1][0] + len(runs[-1][1]) == at + o:
                        runs[-1][1].extend(b[o:o + SECTOR])
                    else:
                        runs.append((at + o, bytearray(b[o:o + SECTOR])))
            at += len(a)
    sectors = sum(len(d) for _, d in runs) // SECTOR
    with open(sys.argv[3], "wb") as out:
        out.write(HEADER.pack(b"WWPATCH1", size, table, len(runs), sectors))
        for offset, data in runs:
            out.write(struct.pack("<2I", offset, len(data)))
            out.write(data)
    print(f"{len(runs)} runs, {sectors} sectors, {sectors * SECTOR / 1048576:.1f} MB")


main()
