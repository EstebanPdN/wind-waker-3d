"""Read-only GZLE01 and GZLP01 save verification for isolated test cards.

Validate both savedata blocks and all three slot checksums. Report actual bits
from dSv_save_c_PACKED. A valid save or a nonzero inventory is not proof that
the items were obtainable in play. Never edit the input or repair a bad block.
"""
import argparse
import json
from pathlib import Path
import struct

BLOCK = 0x2000
SLOT = 0x770
PAL_LANGUAGES = ('English', 'German', 'French', 'Spanish', 'Italian')
STAGES = ('sea','sea2','FF','DRC','FW','TOTG','ET','WT','GT','Hyrule','Ship','Misc',
          'Subdungeon','Subdungeon2','BlueChu','Test')


def check_copy(data):
    if len(data) != BLOCK:
        raise ValueError('bad block length')
    parts = struct.unpack('>4094H', data[:-4])
    checksum = (sum(parts) & 65535, sum(~x for x in parts) & 65535)
    if checksum != struct.unpack('>HH',data[-4:]):
        raise ValueError('bad savedata checksum')
    slots = []
    for i in range(3):
        offset = 8 + i * SLOT
        raw = data[offset:offset+SLOT]
        body = raw[:-8]
        if (sum(body),sum(~v for v in body)&0xffffffff) != struct.unpack('>II',raw[-8:]):
            raise ValueError(f'bad checksum on slot {i+1}')
        slots.append(body)
    return slots


def bit_ids(buf):
    return [i for i in range(8*len(buf)) if buf[i//8] & (1 << (i%8))]


def chart_ids(buf):
    words = struct.unpack('>4I',buf)
    return [i for i in range(128) if words[i//32] & (1 << (i%32))]


def report(slot):
    maximum,life,rupees = struct.unpack_from('>HHH',slot)
    stage = slot[0x30:0x38].split(b'\0')[0].decode('ascii',errors='replace')
    room,point = struct.unpack_from('>bB',slot,0x38)
    memory = {}
    for i,name in enumerate(STAGES):
        off = 0x374+i*0x24
        chests, = struct.unpack_from('>I',slot,off)
        flags = slot[off+0x21]
        if chests or flags:
            memory[name]=dict(chests=chests.bit_count(),map=bool(flags&1),compass=bool(flags&2),
                              boss_key=bool(flags&4),boss=bool(flags&8),reward=bool(flags&16))
    return dict(has_name=bool(slot[0x157]), return_point=[stage,room,point],max_life=maximum,life=life,
                rupees=rupees,max_magic=slot[0x13],items=slot[0x3c:0x51].hex(),
                songs=bit_ids(slot[0xbb:0xbc]),triforce=bit_ids(slot[0xbc:0xbd]),symbols=bit_ids(slot[0xbd:0xbe]),
                charts=chart_ids(slot[0xcf:0xdf]),completed_charts=chart_ids(slot[0xef:0xff]),
                sea_visits=[i+1 for i,v in enumerate(slot[0xff:0x130]) if v&1],
                memory=memory,clear_counter=slot[0x19b])


def read(raw, expected=None):
    if len(raw)!=64+12*BLOCK or raw[:6] not in (b'GZLE01', b'GZLP01') or raw[8:40].split(b'\0')[0]!=b'gczelda':
        raise ValueError('expected a 12-block USA or PAL gczelda card')
    if expected and raw[:6]!=expected.encode('ascii'):
        raise ValueError('save region differs from the requested game')
    if int.from_bytes(raw[56:58],'big')!=12:
        raise ValueError('wrong GCI block count')
    copies=[raw[64+i*BLOCK:64+(i+1)*BLOCK] for i in (1,2)]
    slots=[check_copy(block) for block in copies]
    if copies[0]!=copies[1]:
        raise ValueError('backup differs from primary block')
    # The European game stores a language in the word the USA game uses as a save counter.
    if raw[:6]==b'GZLP01' and struct.unpack_from('>I', copies[0])[0] >= len(PAL_LANGUAGES):
        raise ValueError('invalid PAL language index')
    return slots[0]


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('card',type=Path)
    parser.add_argument('--slot',type=int,choices=(1,2,3),default=1)
    parser.add_argument('--disc', choices=('GZLE01', 'GZLP01'))
    args=parser.parse_args()
    data=args.card.read_bytes()
    state=report(read(data,args.disc)[args.slot-1])
    state['disc']=data[:6].decode('ascii')
    if data[:6]==b'GZLP01':
        state['language']=PAL_LANGUAGES[struct.unpack_from('>I',data,64+BLOCK)[0]]
    print(json.dumps(state,indent=2))
