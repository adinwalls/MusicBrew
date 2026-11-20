#!/usr/bin/env python3
"""Cuts the copper side strips from a photograph of real, smudged copper sheet.

Source: "Metal 058 A" from ambientCG (ambientcg.com/a/Metal058A), CC0. The file is the surface's
colour without reflections, so it is pale and flat; here its streaks and smudges are kept, the
colour is brought to Copper Kettle's warm copper, and the light a rolled sheet catches (a bright
band, darker edges) is added. The photo tiles, so the strips repeat without a seam.

    python3 make_copper.py ../../resources/textures/source/Metal058A_1K-JPG_Color.jpg ../../resources/textures
"""
import sys, os
import numpy as np
from PIL import Image

W = 96
BASE = np.array([182, 100, 54.])      # Copper Kettle's copper
DARK = np.array([92, 46, 22.])


def strip(photo, x0):
    a = photo[:, x0:x0 + W].astype(np.float32)
    lum = a.mean(2)
    d = (lum - lum.mean()) / (lum.std() + 1e-6)             # the photo's own streaks and smudges
    col = BASE[None, None, :] * (1 + 0.12 * np.clip(d, -3, 3))[..., None]
    k = np.clip(-d - 0.4, 0, 2.5)[..., None] * 0.22           # the darker smudges go browner, as tarnish does
    col = col * (1 - k) + DARK[None, None, :] * k
    x = np.linspace(0, 1, W, dtype=np.float32)[None, :]
    band = np.exp(-((x - 0.36) / 0.15) ** 2) * 0.42 + np.exp(-((x - 0.80) / 0.09) ** 2) * 0.10
    col = col * (0.74 + 0.22 * np.sin(x * np.pi))[..., None] + band[..., None] * np.array([255, 212, 168.])[None, None, :] * (0.50 + 0.06 * d)[..., None]
    return np.clip(col, 0, 255).astype(np.uint8)


if __name__ == '__main__':
    src, out = sys.argv[1], sys.argv[2]
    photo = np.asarray(Image.open(src).convert('RGB'))
    for name, x0 in (('copper-left', 120), ('copper-right', 640)):
        Image.fromarray(strip(photo, x0)).save(os.path.join(out, name + '.png'), optimize=True)
        print(name, photo.shape)
