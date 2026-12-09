#!/usr/bin/env python3
"""Draws MusicBrew's application icon: a copper mug on the dark Copper Kettle green, with the song's
level bars rising out of it like steam. Drawn here from shapes, so it is ours.

    python3 make_icon.py ../../packaging/icons
"""
import sys, os
from PIL import Image, ImageDraw

S = 1024


def icon():
    im = Image.new('RGBA', (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle((40, 40, S - 40, S - 40), 200, fill=(19, 32, 28, 255), outline=(59, 90, 73, 255), width=10)
    copper, light, amber = (201, 106, 43, 255), (236, 150, 86, 255), (255, 178, 46, 255)
    # the mug's handle, then its body over it
    d.ellipse((610, 520, 850, 780), outline=copper, width=54)
    d.rounded_rectangle((250, 470, 690, 850), 70, fill=copper)
    d.rounded_rectangle((250, 470, 690, 540), 34, fill=light)            # the rim catching the light
    d.rounded_rectangle((300, 580, 336, 800), 18, fill=(236, 150, 86, 150))  # a highlight down the side
    # level bars rising out of the mug
    for i, h in enumerate((150, 250, 330, 210, 120)):
        x = 292 + i * 78
        d.rounded_rectangle((x, 420 - h, x + 44, 420), 22, fill=amber)
    return im


if __name__ == '__main__':
    out = sys.argv[1]
    big = icon()
    for size in (512, 256, 128, 64, 48):
        big.resize((size, size), Image.LANCZOS).save(os.path.join(out, f'musicbrew-{size}.png'), optimize=True)
