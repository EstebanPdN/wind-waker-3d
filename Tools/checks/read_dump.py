#!/usr/bin/env python3
"""Reads crash dumps that Luma3DS writes to /luma/dumps/arm11: which program stopped, where and why.

python3 -I Tools/checks/read_dump.py <crash_dump.dmp>...
"""
import struct
import sys

KINDS = {0: "FIQ", 1: "undefined instruction", 2: "prefetch abort", 3: "data abort"}
REGISTERS = [f"r{n}" for n in range(13)] + ["sp", "lr", "pc", "cpsr", "dfsr", "ifsr", "far", "fpexc", "fpinst", "fpinst2"]
FAULTS = {1: "alignment", 5: "no page (section)", 7: "no page", 8: "external abort", 9: "domain", 11: "domain", 13: "no permission (section)", 15: "no permission", 2: "debug event"}


def show(path):
    d = open(path, "rb").read()
    m0, m1, minor, major, processor, core, kind, total, regs, code, stack, extra = struct.unpack_from("<IIHHHHIIIIII", d)
    if (m0, m1) != (0xDEADC0DE, 0xDEADCAFE):
        print(f"{path}: not a dump of Luma3DS")
        return
    at = 40
    r = dict(zip(REGISTERS, struct.unpack_from(f"<{regs // 4}I", d, at)))
    at += regs
    words = d[at:at + code]
    at += code
    pile = d[at:at + stack]
    more = d[at + stack:at + stack + extra]
    who = more[:8].split(b"\0")[0].decode("latin1") if len(more) >= 8 else "?"
    title = f"{struct.unpack_from('<Q', more, 8)[0]:016x}" if len(more) >= 16 else "?"
    print(f"== {path}: {who} (title {title}), ARM{processor & 0xFFFF} core {core}, {KINDS.get(kind, kind)}, format {major}.{minor}")
    print("  " + "\n  ".join("  ".join(f"{n:>7} {v:08x}" for n, v in list(r.items())[k:k + 6]) for k in range(0, len(r), 6)))
    for name in ("dfsr", "ifsr"):
        v = r.get(name, 0)
        print(f"  {name}: {FAULTS.get(v & 15 | v >> 6 & 16, hex(v))}{', writing' if name == 'dfsr' and v >> 11 & 1 else ''}")
    thumb = r["cpsr"] >> 5 & 1
    print(f"  code before pc ({'thumb' if thumb else 'arm'}):", " ".join(f"{x:08x}" for x in struct.unpack(f"<{len(words) // 4}I", words[:len(words) & ~3])))
    print("  stack:", " ".join(f"{x:08x}" for x in struct.unpack(f"<{len(pile) // 4}I", pile[:len(pile) & ~3])))


for p in sys.argv[1:]:
    show(p)
