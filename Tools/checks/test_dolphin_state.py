"""Test the PAL checkpoint reader without launching an emulator or using a card."""
from pathlib import Path
import struct
import sys
import tempfile
import unittest

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'mac'))
import dolphin_state as state
from old_survey import locations,ROOT


class Checkpoint(unittest.TestCase):
    def test_invalid_inputs_do_not_load(self):
        with tempfile.TemporaryDirectory() as directory:
            path=Path(directory)/'broken.sav'
            for data in (b'',b'GZLE01'+bytes(100),state.DISC+bytes(130)):
                path.write_bytes(data)
                with self.assertRaises(ValueError):
                    state.unpack(path)

    def test_live_scene_is_unambiguous(self):
        ram=bytearray(state.GAME_INFO+256)
        ram[:8]=state.DISC
        struct.pack_into('>8sbB',ram,state.GAME_INFO+state.RETURN,b'sea',44,128)
        self.assertEqual(state.game_info(ram,('sea',44,128)),state.GAME_INFO)
        with self.assertRaises(ValueError):
            state.game_info(ram,('sea',44,0))
        with self.assertRaises(ValueError):
            state.game_info(ram+ram,('sea',44,128))

    @unittest.skipUnless((ROOT/'Build/compare/GZLP01-entradas.sav').is_file(),'Needs local PAL checkpoint')
    def test_entry_round_trip(self):
        base=state.EntryState(ROOT/'Build/compare/GZLP01-entradas.sav')
        initial=bytes(base.ram)
        regions=locations()
        with tempfile.TemporaryDirectory() as directory:
            slot=Path(directory)/'GZLP01.s03'
            for i in (68,87,158,11):
                stage,room,point=regions[i]
                base.prepare(regions[i],slot)
                header,ram=state.unpack(slot)
                self.assertEqual(header,base.header)
                self.assertEqual(state.game_info(ram,regions[i]),base.base)
                self.assertEqual(ram[base.base+state.RESCUE],0 if i in (68,158) else 1)
                start=base.base+state.NEXT
                self.assertEqual(ram[start:start+12],struct.pack('>8shbb',stage.encode(),point,room,-1))
                for pos,length in ((state.NEXT,12),(state.RETURN,10),(state.RESCUE,1)):
                    at=base.base+pos
                    ram[at:at+length]=initial[at:at+length]
                self.assertEqual(ram,initial)
            with self.assertRaises(ValueError):
                base.prepare(regions[11],base.path)
            with self.assertRaises(ValueError):
                base.prepare(('sea',44,256),slot)
            with self.assertRaises(ValueError):
                base.prepare(('s\0ea',44,0),slot)
            slot.write_bytes(slot.read_bytes()[:-8])
            with self.assertRaises(ValueError):
                state.unpack(slot)
