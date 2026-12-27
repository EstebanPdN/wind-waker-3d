"""Headroom is checked independently from presentation cadence."""
import unittest

from pace import check, check_movie, check_reserve


EXAMPLE = """The Wind Waker for the New 3DS. New 3DS: yes.
screen title: 598 new pictures in 9.9948 s, 59.83 fps, 0 repeats
measure title: 300 steps in sea_T; pictures late 0, things lost 0, draws 378, triangles 49958
  game   mean  17.05  95%  20.17  most  23.39 ms
  paint  mean   2.82  95%   3.88  most   5.80 ms
  build  mean   2.90  95%   3.84  most   4.20 ms
  gpu    mean   9.00  95%  11.32  most  11.69 ms
test passed: done
"""


class ReserveTest(unittest.TestCase):
    def test_half_rate_logic(self):
        self.assertFalse(check(EXAMPLE)[1])
        rows, failures = check_reserve(EXAMPLE, 30)
        self.assertFalse(failures)
        self.assertEqual([r[1] for r in rows], ['game', 'build', 'gpu'])
        self.assertTrue(all(r[-1] >= 30 for r in rows))

    def test_old_hardware_only(self):
        old = EXAMPLE.replace("New 3DS. New 3DS: yes.", "Old 3DS. New 3DS: no.")
        self.assertFalse(check(old, model="old")[1])
        self.assertTrue(check(old)[1])
        self.assertTrue(check(EXAMPLE, model="old")[1])
        self.assertTrue(check(old.replace("no.", "no, emulated."), model="old")[1])

    def test_spikes(self):
        for timer, original, high in [('game', '23.39', '23.41'), ('build', '4.20', '11.71'), ('gpu', '11.69', '11.71')]:
            text = EXAMPLE.replace(original, high)
            self.assertFalse(check(text)[1])
            _, failures = check_reserve(text, 30)
            self.assertEqual(len(failures), 1)
            self.assertIn(timer, failures[0])

    def test_per_picture_peak(self):
        marker = ('logic title: 0 single peak 0.0000 ms, 300 double peak 23.3902 ms\n'
                  'presented title: 598 timed, build peak 6.5030 ms, gpu peak 11.6980 ms')
        log = EXAMPLE.replace('  game   mean', marker + '\n  game   mean')
        rows, failures = check_reserve(log, 30, True)
        self.assertFalse(failures)
        self.assertEqual(rows[-1][4], 11.698)
        # The once-per-step samples miss this GPU spike.
        self.assertIn('gpu peak', check_reserve(log.replace('11.6980', '17.4121'), 30)[1][0])
        self.assertTrue(check_reserve(EXAMPLE, 30, True)[1])
        mixed = log.replace('0 single peak 0.0000 ms, 300 double', '2 single peak 12.0000 ms, 298 double')
        self.assertIn('game peak for 1 refresh', check_reserve(mixed, 30, True)[1][0])
        self.assertFalse(check_reserve(mixed.replace('12.0000', '10.0000'), 30, True)[1])
        self.assertTrue(check_reserve(log.replace('300 double', '299 double'), 30, True)[1])
        for broken in ('597 timed', '0 timed', '598 missed'):
            self.assertTrue(check_reserve(log.replace('598 timed', broken), 30)[1])
        self.assertTrue(check_reserve(log.replace('presented title', 'presented other'), 30)[1])
        self.assertTrue(check_reserve(log + '\n' + marker, 30)[1])

    def test_movie_source_progress(self):
        plan = 'until movie\nmeasure loop 600\nuntil title-return\nmeasure returned 100'
        log = 'movie loop: 600 draws, frames 7 through 307 of 2113, skipped 0\ntitle returned at step 701'
        self.assertFalse(check_movie(log, plan))
        for bad in ('', log.replace('307', '9'), log.replace('skipped 0', 'skipped 2'),
                    log.replace('600 draws', '599 draws'), log.splitlines()[0]):
            self.assertTrue(check_movie(bad, plan))

    def test_incomplete(self):
        for text in ['', EXAMPLE.replace('gpu', 'paint'), EXAMPLE.replace('11.69', '0.00'),
                     EXAMPLE + EXAMPLE.replace('build', 'game')]:
            self.assertTrue(check_reserve(text, 30)[1])


if __name__ == '__main__':
    unittest.main()
