"""Print a hardware timing plan for rooms with actors that can enable dense mist.

Use the disc_manifest.json produced for the owner's disc. An actor's presence
does not imply that its weather is active in every layer or at every entrance.
"""
import json
import re

from room_survey import ROOT, key, rooms


def affects_mist(actor):
    # d_a_kytag05 and d_a_kytag07 set the count directly. For d_a_kytag00
    # the second byte selects weather. The aliases are in d_stage.cpp.
    if actor['name'] in ('kytag5', 'kytag7'):
        return True
    mode = (actor['params'] >> 8) & 255
    return actor['name'] in ('ky_tag0', 'kytag00', 'ky00you') and mode in (2, 3, 4, 5, 9, 10, 11)


def route(manifest):
    catalog = rooms()
    selected = set()
    for archive in manifest['files']:
        match = re.fullmatch(r'/res/Stage/(\w+)/(?:Room(\d+)|Stage)\.arc', archive['path'])
        if not match:
            continue
        actors = (actor for member in archive.get('files', [])
                  for group in member.get('actors', {}).values() for actor in group)
        if any(map(affects_mist, actors)):
            stage, number = match.groups()
            if number is None:
                selected.update((s, n) for s, n, _ in catalog if s == stage)
            else:
                selected.add((stage, int(number)))
    missing = selected.difference((s, n) for s, n, _ in catalog)
    if missing or not selected:
        raise ValueError(f'Check weather actor coverage against the disc: {sorted(missing)}')
    lines = ['# test-card', '# packed', 'event 2D01']
    for location in catalog:
        if location[:2] in selected:
            lines.extend(['time 12', 'stage %s %d %d' % location, 'until player',
                          'wait 30', f'measure {key(location)} 90'])
    lines.append('end')
    script = '\n'.join(lines) + '\n'
    if len(script.encode()) >= 16384:
        raise ValueError('Plan too large for the test harness')
    return script


if __name__ == '__main__':
    source = ROOT / 'Upstream/SwitchWaker/build/native-mac/disc_manifest.json'
    print(route(json.loads(source.read_text())), end='')
