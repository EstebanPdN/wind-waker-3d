#!/usr/bin/env python3
"""The Wii U version's light, sky and fog palettes for the HD mode, in the layout the game reads.

python3 -I Tools/3ds/pack_hd_light.py CONTENT/Common OUTPUT       (Build/convert/hd_light.dat)

The Wii U file keeps every colour as linear light and has a strength for each. The console mixes colours the way
the GameCube did, so they go through the sRGB curve here. Strengths of the sun above 1 cannot be colours; they
become gains that the last pass over the picture applies (render::HdPicture).
Output, little-endian: 'HDL1', scenes; per scene name[8], palettes, skies (u16), places of palettes, skies, extras.
Palettes and skies have the disc's own layout (44 and 36 bytes, big-endian). An extra: gain of the light on actors
and on the ground in 1/255, three bytes of the horizon's colour, three of nothing.
Private: made from the owner's own disc, never part of a public build.
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'mac'))
from wwhd_stage import chunks, scenes, stage  # noqa: E402


def curve(v):
    v = min(max(v, 0.0), 1.0)
    return 12.92 * v if v <= 0.0031308 else 1.055 * v ** (1 / 2.4) - 0.055


def colour(raw, strength=1.0):
    return bytes(round(255 * curve(c / 255 * strength)) for c in raw)


def shade(raw, strength, air):
    """What the sun does not reach. The Wii U version goes from the shadow colour C0, for what looks down, to the light of
    the air, for what looks up. A material has one colour here: that of upright things, the middle. The ground's own
    shadows take the air's (hd::shaded)."""
    return colour([(c * strength + a) / 2 for c, a in zip(raw, air)])


def palette(p):
    strengths = [1 + 0.7 * (s - 1) if s > 1 else s for s in struct.unpack_from('>15f', p, 48)]  # As its pictures show it
    own = [max(strengths[n], 1.0) ** (1 / 2.2) for n in (1, 3)]
    out, gains = bytearray(), []
    for n in range(11):
        s = strengths[n]
        if n in (0, 2):                         # C0 of the actors, C0 of the ground
            out += shade(p[3 * n:3 * n + 3], s, [c * strengths[11] for c in p[44:47]])
            continue
        lit = n in (1, 3)                       # K0 of the actors, K0 of the ground
        # One gain serves both: the weaker light becomes a darker colour.
        less = own[n == 3] / max(own) if lit else 1.0
        out += bytes(round(c * less) for c in colour(p[3 * n:3 * n + 3], min(s, 1.0) if lit else s))
        if lit:
            gains.append(min(255, round(255 * (max(own) - 1))))
    return bytes(out) + p[33:44], bytes(gains) + colour(p[44:47], strengths[11]) + bytes(3)


def aired(raw, strength, air, day):
    """Clouds and haze with the light of the air on them. Beside the Wii U's own picture at noon: the haze (178, 246, 243),
    the clouds (245, 250, 240); from the palette alone they would be (137, 226, 213) and (221, 255, 213)."""
    c = [min(r / 255 * strength + 0.4 * a / 255, 1.0) for r, a in zip(raw, air)]
    return colour([255 * (x + 0.25 * day * (max(c) - x)) for x in c])


def sky(v, air, day):
    if not any(v[n] for n in range(16, 33) if n not in (19, 23)):
        return bytes(v[:36])                    # Without a sky the game leaves it out by its black
    s = struct.unpack_from('>5f', v, 36)
    return (v[:16] + aired(v[16:19], s[0], air, day) + v[19:20] + colour(v[20:23], s[1]) + v[23:24] + colour(v[24:27], s[2]) +
            colour(v[27:30], s[3]) + aired(v[30:33], s[4], air, day) + v[33:36])


if __name__ == '__main__':
    head, body, seen = [], bytearray(), set()
    scenes_ = [(n, chunks(stage(d))) for n, d in scenes(Path(sys.argv[1])) if stage(d)]
    scenes_ = sorted((n, c) for n, c in scenes_ if 'Pale' in c and 'Virt' in c)
    base = 8 + 24 * len(scenes_)
    for name, c in scenes_:
        assert len(name) <= 8 and name not in seen
        seen.add(name)
        pale, virt = c['Pale'], c['Virt']
        done = [palette(pale[1][108 * n:108 * n + 108]) for n in range(pale[0])]
        # A sky takes the air and the sun of the first palette that names it.
        above = {}
        for n in range(pale[0]):
            p = pale[1][108 * n:108 * n + 108]
            above.setdefault(p[33], (p[44:47], min(max(struct.unpack_from('>4f', p, 48)[3] - 1, 0) / 2, 1)))
        skies = [sky(virt[1][56 * n:56 * n + 56], *above.get(n, (bytes(3), 0))) for n in range(virt[0])]
        places = []
        for part in (b''.join(p for p, _ in done), b''.join(skies), b''.join(x for _, x in done)):
            places.append(base + len(body))
            body += part + bytes(-len(part) % 4)
        head.append(struct.pack('<8sHHIII', name.encode(), pale[0], virt[0], *places))
    data = b'HDL1' + struct.pack('<I', len(head)) + b''.join(head) + body
    Path(sys.argv[2]).write_bytes(data)
    print(len(head), 'scenes,', len(data), 'bytes')
