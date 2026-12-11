#!/usr/bin/env python3
"""Draws the tweed and the grille cloth for AmpBrew's cabinet. Nothing is photographed: both are woven
here from numbers, so they are ours. Each tile repeats without a seam.

    python3 make_tweed.py ../../resources/textures
"""
import sys, os
import numpy as np
from PIL import Image, ImageFilter

rng = np.random.default_rng(5)


def tweed(n=128, period=8):
    """Lacquered tweed: a diagonal twill of straw and brown threads."""
    y, x = np.mgrid[0:n, 0:n]
    d = (x + y) % period                        # across the diagonal ribs
    rib = np.where(d < period * 0.55, 1.0, 0.0)  # straw rib, brown rib
    round_ = np.sin(np.pi * np.where(rib > 0, d / (period * 0.55), (d - period * 0.55) / (period * 0.45)))   # each rib is rounded
    along = ((x - y) % 4) / 4.0                 # the threads crossing each rib
    straw, brown = np.array([214, 170, 84.]), np.array([122, 78, 34.])
    img = np.where(rib[..., None] > 0, straw, brown) * (0.72 + 0.28 * round_[..., None]) * (0.93 + 0.07 * np.cos(2 * np.pi * along))[..., None]
    grain = rng.normal(0, 1, (n, n))
    grain = np.asarray(Image.fromarray(((grain - grain.min()) / np.ptp(grain) * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(0.7)), float) / 255 - 0.5
    img *= (1 + 0.22 * grain)[..., None]
    # years of lacquer: uneven amber patches (wrapped, so the tile still repeats)
    f = np.fft.fft2(rng.normal(0, 1, (n, n))); k = np.hypot(*np.meshgrid(np.fft.fftfreq(n), np.fft.fftfreq(n))); f[k > 0.03] = 0
    patch = np.real(np.fft.ifft2(f)); patch = (patch - patch.min()) / np.ptp(patch)
    img = img * (0.9 + 0.16 * patch[..., None]) + np.array([26, 12, 0.]) * (1 - patch[..., None]) * 0.5
    return Image.fromarray(np.clip(img, 0, 255).astype(np.uint8))


def grille(n=64):
    """Brown grille cloth: a plain, slightly open weave."""
    y, x = np.mgrid[0:n, 0:n]
    weave = 0.5 + 0.25 * np.cos(2 * np.pi * x / 4) * np.cos(2 * np.pi * y / 4) + 0.12 * np.cos(2 * np.pi * (x + (y // 4 % 2) * 2) / 4)
    base = np.array([96, 68, 48.])
    img = base * (0.72 + 0.4 * weave)[..., None] * (1 + 0.1 * rng.normal(0, 1, (n, n)))[..., None]
    return Image.fromarray(np.clip(img, 0, 255).astype(np.uint8))


def striped(n=64):
    """The guitar amp's cloth: brown, with the thicker gold threads that run across an old grille."""
    y, x = np.mgrid[0:n, 0:n]
    weave = 0.5 + 0.3 * np.cos(2 * np.pi * x / 4)
    row = y % 8
    img = np.array([70, 44, 30.]) * (0.75 + 0.4 * weave)[..., None]
    gold = np.array([176, 112, 52.])
    mask = ((row == 3) | (row == 4)).astype(float) * (0.65 + 0.35 * np.cos(2 * np.pi * x / 4))
    img = img * (1 - mask[..., None]) + gold * mask[..., None]
    img *= (1 + 0.08 * rng.normal(0, 1, (n, n)))[..., None]
    return Image.fromarray(np.clip(img, 0, 255).astype(np.uint8))


def silver(n=64):
    """The bass amp's cloth: pale silver basket weave."""
    y, x = np.mgrid[0:n, 0:n]
    cell = ((x // 4) + (y // 4)) % 2
    thread = np.where(cell == 0, np.cos(2 * np.pi * x / 4), np.cos(2 * np.pi * y / 4))
    img = np.array([196, 192, 180.]) * (0.8 + 0.16 * thread + 0.06 * rng.normal(0, 1, (n, n)))[..., None]
    return Image.fromarray(np.clip(img, 0, 255).astype(np.uint8))


def tolex(n=96):
    """Black vinyl covering: a fine pebbled grain."""
    g = rng.normal(0, 1, (n, n))
    f = np.fft.fft2(g); k = np.hypot(*np.meshgrid(np.fft.fftfreq(n), np.fft.fftfreq(n))); f[(k > 0.28) | (k < 0.08)] = 0
    g = np.real(np.fft.ifft2(f)); g = (g - g.min()) / np.ptp(g)
    img = np.array([30, 30, 32.]) * (0.55 + 0.9 * g)[..., None]
    return Image.fromarray(np.clip(img, 0, 255).astype(np.uint8))


if __name__ == '__main__':
    out = sys.argv[1]
    tweed().save(os.path.join(out, 'tweed.png'), optimize=True)
    grille().save(os.path.join(out, 'grille.png'), optimize=True)
    striped().save(os.path.join(out, 'grille-stripe.png'), optimize=True)
    silver().save(os.path.join(out, 'grille-silver.png'), optimize=True)
    tolex().save(os.path.join(out, 'tolex.png'), optimize=True)
