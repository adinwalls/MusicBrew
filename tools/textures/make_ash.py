#!/usr/bin/env python3
"""Cuts the ash side strips from a photograph of real ash veneer.

Source: "Ash Veneer" from Poly Haven (polyhaven.com/a/ash_veneer), CC0. The photo's grain runs
across, so it is turned to run up the strip; two different slices make the left and right strips.
Each slice is graded to Studio White's warm cream (keeping the photo's own grain contrast, a little
lifted so it reads at strip size) and its ends are cross-faded so it tiles vertically.

    python3 make_ash.py ../../resources/textures/source/ash_veneer_diff_2k.jpg ../../resources/textures
"""
import sys, os
import numpy as np
from PIL import Image

W, H, FADE = 96, 2048, 160
TARGET = np.array([232, 214, 178.])     # Studio White's ash


def strip(photo, x0):
    a = photo[:, x0:x0 + W].astype(np.float32)             # grain already vertical here
    mean = a.reshape(-1, 3).mean(0)
    a = (a - mean) * 2.1 + TARGET                           # recolour around the mean, lift the grain
    # cross-fade the last FADE rows into the first so the strip repeats without a seam
    t = np.linspace(0, 1, FADE, dtype=np.float32)[:, None, None]
    body = a[:H - FADE].copy()
    body[:FADE] = a[H - FADE:H] * (1 - t) + a[:FADE] * t
    return np.clip(body, 0, 255).astype(np.uint8)


if __name__ == '__main__':
    src, out = sys.argv[1], sys.argv[2]
    photo = np.asarray(Image.open(src).convert('RGB').rotate(90, expand=True))
    for name, x0 in (('ash-left', 300), ('ash-right', 1500)):
        Image.fromarray(strip(photo, x0)).save(os.path.join(out, name + '.png'), optimize=True)
        print(name)
