"""Exercise the read-only GCI verifier using blank, in-memory test records."""
import struct
import unittest

from card_progress import BLOCK, SLOT, read


def fixture(disc, word):
    card = bytearray(64 + 12 * BLOCK)
    card[:6] = disc
    card[8:15] = b'gczelda'
    struct.pack_into('>H', card, 56, 12)
    block = bytearray(BLOCK)
    struct.pack_into('>I', block, 0, word)
    for i in range(3):
        struct.pack_into('>II', block, (i+1)*SLOT, 0, (8-SLOT) & 0xffffffff)
    values = struct.unpack('>4094H', block[:-4])
    struct.pack_into('>HH', block, BLOCK-4, sum(values) & 65535, sum(~v for v in values) & 65535)
    card[64+BLOCK:64+3*BLOCK] = block * 2
    return bytes(card)


class CardCheck(unittest.TestCase):
    def test_european_languages_and_usa_save_counter(self):
        for index in range(5):
            self.assertEqual(len(read(fixture(b'GZLP01', index), 'GZLP01')), 3)
        with self.assertRaisesRegex(ValueError, 'language'):
            read(fixture(b'GZLP01', 5))
        self.assertEqual(len(read(fixture(b'GZLE01', 152), 'GZLE01')), 3)

    def test_mismatch_and_damaged_backup(self):
        original = fixture(b'GZLP01', 3)
        with self.assertRaisesRegex(ValueError, 'region'):
            read(original, 'GZLE01')
        damaged = bytearray(original)
        damaged[64 + 2 * BLOCK + 10] ^= 4
        with self.assertRaisesRegex(ValueError, 'checksum'):
            read(bytes(damaged))
        with self.assertRaisesRegex(ValueError, 'backup'):
            read(original[:64 + 2 * BLOCK] + fixture(b'GZLP01', 1)[64 + 2 * BLOCK:])
