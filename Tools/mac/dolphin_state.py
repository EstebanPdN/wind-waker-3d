"""Local PAL Dolphin 2609a test checkpoints. Never read or write a memory card.

Use a paused checkpoint after file selection, before the PLAY scene begins.
The two stage records mirror dComIfGs_gameStart() in the PAL executable.
Only work on a copy of the validated checkpoint in a private emulator profile.
"""
import ctypes as ct
from ctypes.util import find_library
import hashlib
from pathlib import Path
import re
import struct


DISC = b'GZLP01\0\0'
BUILD = b'Dolphin 2609a'
GAME_INFO = 0x3CC530  # g_dComIfG_gameInfo, GZLP01 revision 0, relative to MEM1
RETURN = 0x30
CURRENT = 0x12A0 + 0x3E94
NEXT = CURRENT + 12
RESCUE = 0x624 + 0x2D


def state_path(root, index):
    return root/'Build/compare'/f'GZLP01-{index:03d}.sav'


def library():
    name = find_library('lz4') or '/opt/homebrew/opt/lz4/lib/liblz4.dylib'
    dll = ct.CDLL(name)
    for func in (dll.LZ4_compress_default,dll.LZ4_decompress_safe):
        func.argtypes = [ct.c_void_p,ct.c_void_p,ct.c_int,ct.c_int]
        func.restype = ct.c_int
    dll.LZ4_compressBound.argtypes = [ct.c_int]
    dll.LZ4_compressBound.restype = ct.c_int
    return dll


def unpack(path):
    """Read only the single-block PAL format produced by this Dolphin build."""
    data = Path(path).read_bytes()
    if len(data)<65 or data[:6]!=DISC[:6] or struct.unpack_from('<I',data,28)[0]!=len(BUILD):
        raise ValueError('Expected an isolated GZLP01 checkpoint')
    start = 32+len(BUILD)
    if data[32:start]!=BUILD:
        raise ValueError('Checkpoint version does not match Dolphin 2609a')
    version,codec,skip,size,packed = struct.unpack_from('<HHIQi',data,start)
    if (version,codec,skip)!=(1,1,0) or not 0<size<128*1024**2 or packed!=len(data)-start-20:
        raise ValueError('Unsupported state payload')
    ram = bytearray(size)
    n = library().LZ4_decompress_safe(data[start+20:],ct.addressof(ct.c_char.from_buffer(ram)),packed,size)
    if n!=size:
        raise ValueError('Incomplete state payload')
    return data[:start+16],ram


def game_info(ram, requested):
    """Find the live PAL game object independently of the variable GPU block."""
    stage,room,point = requested
    signature = struct.pack('>8sbB',stage.encode('ascii'),room,point)
    matches = []
    pos = ram.find(DISC)
    while pos>=0:
        base = pos+GAME_INFO
        if ram[base+RETURN:base+RETURN+10] == signature:
            matches.append(base)
        pos = ram.find(DISC,pos+1)
    if len(matches)!=1:
        raise ValueError('Expected one active PAL scene record')
    return matches[0]


def active_stage(path,requested):
    _,ram=unpack(path)
    start=game_info(ram,requested)
    stage,point,room,layer=struct.unpack_from('>8shbb',ram,start+CURRENT)
    return stage.partition(b'\0')[0].decode('ascii'),room,point,layer


class EntryState:
    def __init__(self,path):
        self.path=Path(path).resolve()
        self.digest=hashlib.sha256(self.path.read_bytes()).hexdigest()
        self.header,self.ram=unpack(self.path)
        self.base=game_info(self.ram,('sea',44,128))
        start=self.base+CURRENT
        expected=struct.pack('>8shbb8shbbB',b'Name',0,0,-1,b'sea',128,44,-1,1)
        if self.ram[start:start+len(expected)]!=expected or self.ram[self.base+RESCUE]!=1:
            raise ValueError('Not a pre-PLAY Outset test state')
        self.lz4=library()
        self.buffer=ct.create_string_buffer(self.lz4.LZ4_compressBound(len(self.ram)))

    def prepare(self,entry,destination):
        stage,room,point=entry
        destination=Path(destination)
        if destination.resolve()==self.path or destination.name!='GZLP01.s03':
            raise ValueError('Only the scratch entry slot can be replaced')
        if not re.fullmatch(r'[A-Za-z0-9_]{1,7}',stage) or not 0<=room<64 or not 0<=point<256:
            raise ValueError('Invalid PAL entry')
        name=stage.encode('ascii')
        struct.pack_into('>8sbB',self.ram,self.base+RETURN,name,room,point)
        struct.pack_into('>8shbb',self.ram,self.base+NEXT,name,point,room,-1)
        # These two entrances require the pre-rescue animation bank.
        self.ram[self.base+RESCUE]=int(stage not in ('Mjtower','M2tower'))
        n=self.lz4.LZ4_compress_default(ct.addressof(ct.c_char.from_buffer(self.ram)),
                                        self.buffer,len(self.ram),len(self.buffer))
        if n<=0:
            raise ValueError('Could not encode the entry checkpoint')
        tmp=destination.with_suffix('.pending')
        with tmp.open('wb') as f:
            f.write(self.header)
            f.write(struct.pack('<i',n))
            f.write(memoryview(self.buffer)[:n])
        tmp.replace(destination)
