#!/usr/bin/env python3
"""Paints the side-strip textures: a plank of ash for Studio White and a sheet of aged, brushed
copper for Copper Kettle. Both tile vertically. Made here rather than photographed so they are ours
to ship; the wood follows how a real plank looks (growth rings cut lengthwise, ring-porous early
wood, fibres, rays, a little colour drift), the copper has brushing, tarnish and a rolled highlight.

    python3 make_textures.py ../../resources/textures
"""
import sys, os
import numpy as np
from PIL import Image

W, H = 96, 2048          # drawn at 2x and wider than the strip, so it stays sharp and can be cropped


def noise(rng, gx, gy, w=W, h=H):
    """Smooth noise with gx x gy cells, periodic in y."""
    g = rng.random((gy, gx + 1)).astype(np.float32)
    g = np.concatenate([g, g[:3]], 0)                       # wrap in y
    img = Image.fromarray((g * 255).astype(np.uint8)).resize((w, int(h * (gy + 3) / gy)), Image.BICUBIC)
    return np.asarray(img, np.float32)[:h] / 255.0


def fbm(rng, gx, gy, octaves=4):
    out, amp, total = np.zeros((H, W), np.float32), 1.0, 0.0
    for o in range(octaves):
        out += amp * noise(rng, gx * 2 ** o, gy * 2 ** o); total += amp; amp *= 0.5
    return out / total


def mix(a, b, t):
    return a[None, None, :] * (1 - t[..., None]) + b[None, None, :] * t[..., None]


def ash(seed):
    rng = np.random.default_rng(seed)
    x = np.linspace(0, 1, W, dtype=np.float32)[None, :].repeat(H, 0)
    # Growth rings cut along the plank: nearly straight lines that wander and now and then swell into a cathedral.
    wander = (fbm(rng, 2, 5, 3) - 0.5) * 0.9 + (noise(rng, 1, 3) - 0.5) * 0.8
    rings = (x * 5.2 + wander * 2.6)
    phase = rings - np.floor(rings)
    late = np.exp(-((phase - 0.93) / 0.06) ** 2)            # the thin dark late wood
    early = np.clip(1 - phase / 0.35, 0, 1)                 # ash is ring-porous: open pores at the start of each ring
    fibres = noise(rng, 48, 14) * 0.6 + noise(rng, 96, 40) * 0.4          # long vertical streaks
    pores = (noise(rng, 96, 160) > 0.62).astype(np.float32) * early       # short dark dashes in the early wood
    rays = (noise(rng, 30, 400) > 0.8).astype(np.float32) * 0.5           # tiny flecks across the grain
    drift = fbm(rng, 1, 3, 2)
    light, mid, dark = np.array([238, 220, 184.]), np.array([214, 187, 142.]), np.array([150, 116, 74.])
    t = np.clip(0.30 + 0.35 * (fibres - 0.5) + 0.25 * (drift - 0.5) + 0.22 * early, 0, 1)
    col = mix(light, mid, t)
    col = col * (1 - 0.42 * late[..., None]) + dark[None, None, :] * 0.42 * late[..., None]
    col -= pores[..., None] * 34 + rays[..., None] * 6
    col += (rng.random((H, W, 1)).astype(np.float32) - 0.5) * 5          # a little tooth
    # a satin finish: a soft sheen down the middle and darker edges where the strip curves away
    sheen = np.exp(-((x - 0.42) / 0.30) ** 2)
    col = col * (0.90 + 0.14 * sheen[..., None])
    return np.clip(col, 0, 255).astype(np.uint8)


def copper(seed):
    rng = np.random.default_rng(seed)
    x = np.linspace(0, 1, W, dtype=np.float32)[None, :].repeat(H, 0)
    brushed = noise(rng, 96, 6) * 0.55 + noise(rng, 96, 20) * 0.3 + noise(rng, 48, 3) * 0.15     # fine vertical brushing
    tarnish = fbm(rng, 2, 14, 4)                                                                    # darker, browner patches
    spots = np.clip((fbm(rng, 10, 110, 3) - 0.66) * 7, 0, 1)                                           # small dark oxide spots
    bright, base, brown = np.array([236, 158, 100.]), np.array([186, 104, 56.]), np.array([96, 52, 28.])
    t = np.clip(0.5 + 0.9 * (brushed - 0.5), 0, 1)
    col = mix(base, bright, t)
    k = np.clip((tarnish - 0.48) * 1.6, 0, 1) * 0.38
    col = col * (1 - k[..., None]) + brown[None, None, :] * k[..., None]
    col = col * (1 - 0.22 * spots[..., None]) + np.array([70, 44, 30.])[None, None, :] * 0.22 * spots[..., None]
    green = np.clip((fbm(rng, 3, 30, 3) - 0.66) * 5, 0, 1) * 0.18                                    # a breath of verdigris
    col = col * (1 - green[..., None]) + np.array([92, 140, 118.])[None, None, :] * green[..., None]
    # rolled sheet: a bright band where the light catches it, falling away to the edges
    band = np.exp(-((x - 0.36) / 0.16) ** 2) * 0.42 + np.exp(-((x - 0.80) / 0.10) ** 2) * 0.10
    col = col * (0.72 + 0.20 * np.sin(x * np.pi))[..., None] + band[..., None] * np.array([255, 214, 170.])[None, None, :] * 0.55
    col += (rng.random((H, W, 1)).astype(np.float32) - 0.5) * 7
    return np.clip(col, 0, 255).astype(np.uint8)


if __name__ == '__main__':
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    for name, img in (('ash-left', ash(11)), ('ash-right', ash(29)), ('copper-left', copper(7)), ('copper-right', copper(19))):
        Image.fromarray(img).save(os.path.join(out, name + '.png'), optimize=True)
        print(name, img.shape)
