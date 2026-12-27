"""Regression tests for captured and truncated PICA command lists."""
from pathlib import Path
import struct
import tempfile
import unittest

from read_list import List


class CommandListTest(unittest.TestCase):
    final = (0x12345678, 0x000F0010)

    def parse(self, words, declared=None):
        with tempfile.TemporaryDirectory() as root:
            path = Path(root) / "list-00000-0.bin"
            count = len(words) if declared is None else declared
            path.write_bytes(struct.pack(f"<II{len(words)}I", 0x14000000, count, *words))
            capture = List(path)
            capture.run()
            return capture

    def test_finish_and_alignment(self):
        self.assertFalse(self.parse(self.final * 2).faults)
        self.assertFalse(self.parse((1, 0x000F0111) + self.final).faults)
        self.assertTrue(self.parse(self.final).faults)
        self.assertIn("no final command", self.parse((1, 0x000F0111) * 2).faults[0])

    def test_missing_data_after_header(self):
        self.assertIn("size mismatch", self.parse(self.final * 2, 1000).faults[0])

    def test_picture_448(self):
        # Last four words of the first Hyroom dump. The file has the announced
        # length and is aligned, but the final command has no payload after its head.
        capture = self.parse((0x80000049, 0x000F02C0, 0xB8A3D70A, 0x01FF02C1))
        self.assertIn("expected 31 more values", capture.faults[0])

    def test_four_bit_bindings(self):
        for unit, (size, address, fmt) in enumerate(((0x82, 0x85, 0x8E), (0x92, 0x95, 0x96), (0x9A, 0x9D, 0x9E))):
            for base, kind, rejected in ((0x18000000, 12, True), (0x18000000, 10, True),
                                         (0x18000000, 3, False), (0x20000000, 12, False)):
                pairs = [(0x80, 1 << unit), (size, 8 << 16 | 8), (address, base >> 3),
                         (fmt, kind), (0x228, 3), (0x22E, 1)]
                words = tuple(x for reg, data in pairs for x in (data, 0xF0000 | reg))
                capture = self.parse(words + self.final * 2)
                self.assertEqual(bool(capture.faults), rejected, (unit, kind, capture.faults))


if __name__ == "__main__":
    unittest.main()
