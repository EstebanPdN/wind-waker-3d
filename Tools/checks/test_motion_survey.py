import json
from pathlib import Path
import unittest

import numpy as np

from motion_survey import burst, clipped_edge, consecutive
from old_survey import groups, locations


class MotionChecks(unittest.TestCase):
    def setUp(self):
        self.a = np.zeros((240, 400, 3), dtype=np.uint8)
        self.b = self.a.copy()
        self.b[90:120, 3:15] = 255

    def test_flicker_and_persistent_change(self):
        self.assertEqual(burst((self.a, self.b, self.a)), (360, 0, 0))
        self.assertEqual(burst((self.a, self.b[:, ::-1], self.a)), (0, 360, 0))
        self.assertEqual(burst((self.a, self.b, self.b)), (0, 0, 1))

    def test_frozen_burst(self):
        self.assertEqual(burst((self.b, self.b, self.b)), (0, 0, 2))

    def test_sequence_numbers(self):
        self.assertTrue(consecutive((130, 131, 132)))
        for ids in (None, (1, 2), (1, 1, 2), (1, 2, 4), (11, 12, 11)):
            self.assertFalse(consecutive(ids))

    def test_new_hardware_routes(self):
        panel = Path(__file__).resolve().parents[1] / '3ds/forge_panel.json'
        sets = json.loads(panel.read_text())['sets']
        rooms = locations()
        self.assertEqual(len(rooms), 435)
        actual = sets['new-pal-motion']
        self.assertEqual(actual, [500000 + 100 * first + size for first, size in groups(rooms, 16)])
        visits = []
        for code in actual:
            first, size = divmod(code - 500000, 100)
            self.assertTrue(1 <= size <= 16)
            for stage, room, _ in rooms[first:first + size]:
                if stage in ('Mjtower', 'M2tower') or (stage, room) in (('sea', 23), ('KATA_RM', 3)):
                    self.assertEqual(size, 1)
            visits.extend(range(first, first + size))
        self.assertEqual(visits, list(range(435)))
        self.assertFalse(set(sets['new-pal-hd-checks']) & set(range(8101, 8110)))

    def test_shadow_map_boundary(self):
        self.b[113:239, 273:399] = 180
        self.assertEqual(clipped_edge(self.b), 114)
        self.assertLessEqual(clipped_edge(np.roll(self.b, 1, axis=1)), 0)

    def test_dense_detail(self):
        self.b[:, ::2] = 200
        self.assertEqual(clipped_edge(self.b), 0)


if __name__ == '__main__':
    unittest.main()
