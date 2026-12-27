"""Check the converter's DOL and REL reads against both local symbol maps."""
from pathlib import Path
import os
import re
import subprocess
import tempfile

source = Path(__file__).resolve().parent / 'src'
maps = source.parents[2] / 'Upstream/tww/config'
parts = (source / 'parts.cpp').read_text()


def symbols(region):
    result = {}
    text = (maps / region / 'symbols.txt').read_text()
    for name, address, attributes in re.findall(r'^([^ ]+) = \.[^:]+:0x([\da-fA-F]+); (.*)$', text, re.M):
        size = re.search('size:0x([0-9a-fA-F]+)', attributes)
        result.setdefault(int(address, 16), set()).add((name, int(size[1], 16) if size else None))
    return result


usa, eur = symbols('GZLE01'), symbols('GZLP01')
localized = re.findall(r'programs\.dol\((0x[0-9a-f]+), (0x[0-9a-f]+)\)', parts)
common = sorted(set(re.findall('0x80[0-9a-f]{6}', parts)) - {at for at, _ in localized})
checks = ['#include "regions.hpp"']
for address in common:
    expected = usa[int(address, 16)]
    options = [at for at, names in eur.items() if expected & names]
    if not options:
        raise ValueError(f'No matching PAL symbol for {address} {expected}')
    checks.append('static_assert(' + ' || '.join(
        f'ww::convert::europeanAddress({address}) == {a:#x}' for a in options) + ');')
with tempfile.TemporaryDirectory() as tmp:
    subprocess.run([os.getenv('CXX', 'c++'), '-std=c++20', '-fsyntax-only', '-I', str(source), '-x', 'c++', '-'],
                   input='\n'.join(checks), text=True, cwd=tmp, check=True)
for address, length in localized:
    if not any(name.startswith('msg_data_') and size == int(length, 16) for name, size in eur[int(address, 16)]):
        raise ValueError(f'Unrecognized localized message table at {address}')


def rel(region, actor):
    lines = (maps / region / 'rels' / actor / 'symbols.txt').read_text().splitlines()
    return {line.split(';')[0] for line in lines if ' = .data:' in line}


actors = set(re.findall(r'"(d_a_[a-zA-Z0-9_]+)"', parts))
for actor in actors:
    symbols_usa = rel('GZLE01', actor)
    if not symbols_usa or symbols_usa != rel('GZLP01', actor):
        raise ValueError(f'Check the European data section of {actor}')
if not common or not actors or len(localized) != 4:
    raise ValueError('Incomplete scan of parts.cpp')
print(f'Checked {len(common)} embedded addresses, {len(localized)} PAL message tables and {len(actors)} actor data sections.')
