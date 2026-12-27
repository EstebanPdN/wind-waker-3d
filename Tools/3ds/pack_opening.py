"""Compile one private touch-screen page from the owner's prologue resources."""
import argparse
from pathlib import Path
import struct
import sys

from PIL import Image, ImageOps

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT/'Tools/checks'))
from check_map_assets import disc, members, require, rgb5a3


def texture(data):
    """The prologue scroll uses RGB5A3."""
    fmt = data[0]
    width,height = struct.unpack_from('>HH',data,2)
    require(fmt in (5,9) and 0 < width <= 1024 and 0 < height <= 1024, 'Unexpected scroll format')
    at = disc.u32(data,28)
    if fmt == 9:
        count,offset = struct.unpack_from('>HI',data,10)
        require(data[9] == 2 and 0 < count <= 256, 'Unexpected logo palette')
        palette = [rgb5a3(v) for v, in struct.iter_unpack('>H',data[offset:offset+count*2])]
    columns = 8 if fmt == 9 else 4
    pixels = bytearray(width*height*4)
    for top in range(0,height,4):
        for left in range(0,width,columns):
            for y in range(top,top+4):
                for x in range(left,left+columns):
                    if fmt == 9:
                        rgba = palette[data[at]]
                        at += 1
                    else:
                        rgba = rgb5a3(struct.unpack_from('>H',data,at)[0])
                        at += 2
                    if x < width and y < height:
                        pos = 4*(y*width+x)
                        pixels[pos:pos+4] = bytes(rgba)
    return Image.frombytes('RGBA',(width,height),bytes(pixels))


def page(iso):
    code = iso.read(6).decode('ascii')
    require(code in ('GZLE01','GZLP01') and iso.read(2)==b'\0\0','Expected USA or Europe revision 0')
    require(disc.image_sha1(iso)==disc.SUPPORTED[code][0],'Unrecognized image')
    entries,paths = disc.read_fst(iso)
    def read(arc,*names):
        file = entries[paths.index('/res/Object/'+arc+'.arc')]
        return members(iso,file['offset'],file['size'],wanted=set(names))
    scroll = texture(read('Opening','demo_1.bti')['demo_1.bti'])
    # Use the original prologue engraving as a dark, still backdrop.
    paper = ImageOps.fit(scroll.convert('L'),(320,240),Image.Resampling.LANCZOS,centering=(.5,.1))
    # The title is already on the top LCD. Keep only the engraving below.
    return ImageOps.colorize(paper,'#040c14','#102638')


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('disc',type=Path)
    parser.add_argument('destination',type=Path)
    args=parser.parse_args()
    with args.disc.open('rb') as f:
        image=page(f)
    # The hardware stores its LCD columns bottom-to-top. Keep the compact
    # indices in ROM and expand only when the title actually becomes visible.
    lcd=image.transpose(Image.Transpose.ROTATE_270).quantize(256,dither=Image.Dither.NONE)
    palette=lcd.getpalette()
    packed=bytearray(512)
    for i in range(0,len(palette),3):
        r,g,b=palette[i:i+3]
        struct.pack_into('<H',packed,2*(i//3),((r>>3)<<11)|((g>>2)<<5)|(b>>3))
    packed.extend(lcd.tobytes())
    require(len(packed)==77312,'Unexpected page size')
    (args.destination/'opening.dat').write_bytes(packed)


if __name__=='__main__':
    main()
