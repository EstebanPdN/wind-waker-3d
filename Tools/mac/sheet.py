#!/usr/bin/env python3
"""Put pictures side by side on one labelled sheet, or compare two pictures of the same scene.

  sheet.py grid OUT.png [--columns N] [--width W] A.png B.png ...
  sheet.py pair OUT.png REFERENCE.png PORT.png [--size WxH]

`pair` scales the reference to the port's size (area filter), shows reference, port and the absolute
difference (x4), and prints the mean absolute error per channel and the share of pixels that differ by more
than 16 levels. Needs Pillow and NumPy (the bundled interpreter in $HOME/.cache/codex-runtimes has both).
"""
import argparse
import os

import numpy
from PIL import Image, ImageDraw


def labelled(image, text):
    out = Image.new("RGB", (image.width, image.height + 14), (24, 24, 24))
    out.paste(image, (0, 14))
    ImageDraw.Draw(out).text((3, 1), text, fill=(255, 255, 255))
    return out


def grid(images, columns):
    columns = min(columns, len(images))
    width = max(i.width for i in images)
    height = max(i.height for i in images)
    rows = (len(images) + columns - 1) // columns
    sheet = Image.new("RGB", (columns * (width + 4) - 4, rows * (height + 4) - 4), (0, 0, 0))
    for n, image in enumerate(images):
        sheet.paste(image, (n % columns * (width + 4), n // columns * (height + 4)))
    return sheet


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = parser.add_subparsers(dest="mode", required=True)
    g = sub.add_parser("grid")
    g.add_argument("out")
    g.add_argument("images", nargs="+")
    g.add_argument("--columns", type=int, default=4)
    g.add_argument("--width", type=int, default=400)
    p = sub.add_parser("pair")
    p.add_argument("out")
    p.add_argument("reference")
    p.add_argument("port")
    p.add_argument("--size")
    args = parser.parse_args()

    if args.mode == "grid":
        cells = []
        for path in args.images:
            image = Image.open(path).convert("RGB")
            image = image.resize((args.width, round(image.height * args.width / image.width)), Image.BOX)
            cells.append(labelled(image, os.path.basename(path)))
        grid(cells, args.columns).save(args.out)
        print(args.out, len(cells), "pictures")
        return

    port = Image.open(args.port).convert("RGB")
    size = tuple(map(int, args.size.split("x"))) if args.size else port.size
    if port.size != size:
        port = port.resize(size, Image.BOX)
    reference = Image.open(args.reference).convert("RGB").resize(size, Image.BOX)
    a = numpy.asarray(reference, dtype=numpy.int16)
    b = numpy.asarray(port, dtype=numpy.int16)
    difference = numpy.abs(a - b)
    shown = Image.fromarray(numpy.clip(difference * 4, 0, 255).astype(numpy.uint8))
    grid([labelled(reference, "reference"), labelled(port, "port"), labelled(shown, "difference x4")], 3).save(args.out)
    mean = difference.reshape(-1, 3).mean(axis=0)
    print("%s: mean error R %.2f G %.2f B %.2f, over 16 levels: %.2f %%" %
          (args.out, *mean, 100.0 * (difference.max(axis=2) > 16).mean()))


if __name__ == "__main__":
    main()
