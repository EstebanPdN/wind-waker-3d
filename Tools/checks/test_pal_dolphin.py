"""Offline checks for the fixed PAL comparison geometry."""
import unittest

try:
    import numpy as np
    from PIL import Image
except ImportError:
    np = None
else:
    from pal_dolphin import cases, difference, pixels


@unittest.skipIf(np is None, 'Requires the image comparison environment')
class DolphinTest(unittest.TestCase):
    def test_fixed_pal_geometry(self):
        ref = pixels(Image.new('RGB',(724,532),'navy'),'dolphin')
        for kind,w,h in (('old',400,240),('mac',800,480)):
            wide=Image.new('RGB',(w,h),'white')
            wide.paste('navy',(w//10,0,w-w//10,h))
            np.testing.assert_array_equal(pixels(wide,kind),ref)
        with self.assertRaises(ValueError):
            pixels(Image.new('RGB',(320,240)),'old')

    def test_hud_exclusion_keeps_the_scene(self):
        plain = np.zeros((240,320,3),np.int16)
        shown = plain.copy()
        shown[180:210,25:65] = 255
        shown[25:35,245:285] = 255
        self.assertEqual(difference(plain,shown),0)
        shown[90:150,140:160] = 255
        self.assertGreater(difference(plain,shown),0)
        self.assertEqual(difference(plain,shown),difference(shown,plain))

    def test_separate_locations_and_outfits(self):
        names = [tag for tag,_,_ in cases()]
        self.assertEqual(len(names),466)
        self.assertEqual(len(set(names)),466)
        self.assertEqual(sum(n.startswith('zone-') for n in names),435)
