"""Offline checks for the Old 3DS route and the two native capture streams."""
import hashlib
import json
import struct
import sys
import tempfile
import unittest
import zlib
from pathlib import Path

from old_survey import groups, locations
from room_survey import rooms, unpack
sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'mac'))
from pal_reference import reusable, situations


class LcdTest(unittest.TestCase):
    def test_queued_cases(self):
        panel = Path(__file__).resolve().parents[1]/'3ds/forge_panel.json'
        sets = json.loads(panel.read_text())['sets']
        rows = locations()
        expected = []
        for start,n in groups(rows):
            stages = rows[start:start+n]
            self.assertLessEqual(n,24)
            if any((s,r) in (('sea',23),('KATA_RM',3)) for s,r,_ in stages):
                self.assertEqual(n,1)
            if any(s=='sea_E' for s,_,_ in stages):
                self.assertTrue(all(s=='sea_E' for s,_,_ in stages))
            expected.append(100000+100*start+n)
        self.assertEqual(sets['rooms'],expected)
        self.assertCountEqual(sets['situations'],range(8300,8304))
        self.assertCountEqual(sets['checks'],[*range(8200,8209),8304,8305])
        self.assertCountEqual(sets['old-pal'],expected+sets['situations']+sets['checks'])

    def test_visual_fixtures(self):
        cases = list(situations())
        self.assertEqual(len(cases),31)
        self.assertEqual(len({(c[0], c[1]) for _,c in cases}),31)
        land = [[(r, c[1:]) for r,c in cases if c[0]==outfit] for outfit in (8300,8301,8302)]
        self.assertEqual(land[0], land[1])
        self.assertEqual(land[1], land[2])
        for code in range(8300,8304):
            storms = [case[-1] for _, case in cases if case[0]==code]
            self.assertEqual(storms, [0]*(len(storms)-1)+[1])

    def test_native_cache_respects_scene_state(self):
        with tempfile.TemporaryDirectory() as directory:
            image = Path(directory)/'shot.png'
            info = Path(directory)/'shot.json'
            image.write_bytes(b'frame')
            request = dict(stage='sea',room=44,point=0,step=120,boot_hour=12,events='2D01',
                           items='38,3B',preset='',exe_sha256='binary')
            saved = dict(request,player_start=291,captured=411,
                         png_sha256=hashlib.sha256(image.read_bytes()).hexdigest())
            info.write_text(json.dumps(saved))
            self.assertTrue(reusable(image, info, request))
            for k,v in dict(stage='sea_E',room=11,point=128,step=45,boot_hour=22,
                            events='2D01,0A02',items='3E,3C',preset='sailing',exe_sha256='other').items():
                with self.subTest(field=k):
                    self.assertFalse(reusable(image, info, {**request,k:v}))
            info.write_text(json.dumps(dict(saved,captured=410)))
            self.assertFalse(reusable(image,info,request))
            info.write_text('{')
            self.assertFalse(reusable(image,info,request))
            info.write_text(json.dumps(saved))
            image.write_bytes(b'wrong frame')
            self.assertFalse(reusable(image,info,request))

    def test_complete_route(self):
        rows = locations()
        self.assertEqual(sorted(rows), rooms())
        self.assertEqual(len(rows), 435)
        for limit in (1, 48, 64, 99):
            indices = []
            for start, count in groups(rows, limit):
                batch = rows[start:start + count]
                self.assertGreaterEqual(count, 1)
                self.assertLessEqual(count, limit)
                if any(stage in ('Mjtower', 'M2tower') for stage, _, _ in batch):
                    self.assertEqual(count, 1)
                indices.extend(range(start, start + count))
            self.assertEqual(indices, list(range(len(rows))))

    def test_lcd_streams(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / 'capture.bin'
            for width in (320, 400):
                pitch = width * 3
                header = bytearray(54)
                struct.pack_into('<2sI4xIIiiHH', header, 0, b'BM', 54+pitch*240, 54, 40, width, 240, 1, 24)
                raw = bytes((i*11 + i//pitch*17) % 256 for i in range(pitch*240))
                diff = bytes(v if i % pitch < 3 else ((v-raw[i-3]) & 255) for i,v in enumerate(raw))
                part = zlib.compress(diff, 1)
                path.write_bytes(struct.pack('<48sI54s', b'one', len(part), header)+part)
                self.assertEqual(list(unpack(path, width)), [('one', bytes(header)+raw)])
                with self.assertRaises(ValueError):
                    list(unpack(path, 720-width))
                path.write_bytes(struct.pack('<48sI54s', b'two', len(part)+1, header)+part+b'!')
                with self.assertRaises(ValueError):
                    list(unpack(path, width))


if __name__ == '__main__':
    unittest.main()
