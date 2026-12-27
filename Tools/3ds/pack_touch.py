"""Pack the generated screen art and raster type for libctru. Run manually with Pillow on macOS."""
from pathlib import Path
from PIL import Image, ImageFont, ImageDraw
import struct
root = Path(__file__).resolve().parents[2] / 'Assets/3ds'
with (root/'touch.dat').open('wb') as out:
    def emit(im):
        for r,g,b,a in im.convert('RGBA').get_flattened_data():
            out.write(struct.pack('<H', ((r>>3)<<11 | (g>>2)<<5 | b>>3) if a>=100 else 0))
    emit(Image.open(root/'parchment.png').resize((320,240),Image.Resampling.LANCZOS))
    emit(Image.open(root/'compass.png').convert('RGBA').resize((68,68),Image.Resampling.LANCZOS))
    for size in [12,15]:
        font = ImageFont.truetype('/System/Library/Fonts/Supplemental/Arial Rounded Bold.ttf',size)
        for i in range(256):
            c=chr(i) if chr(i).isprintable() else ' '
            im=Image.new('L',(18,20))
            ImageDraw.Draw(im).text((0,16),c,font=font,anchor='ls',fill=255)
            out.write(bytes([round(font.getlength(c))])+im.tobytes())
