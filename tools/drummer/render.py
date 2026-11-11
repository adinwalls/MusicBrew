#!/usr/bin/env python3
"""Minimal listening renderer: plays groove events through the CC0
Virtuosity Drums samples (Versilian Studios / Karoryfer). Not the real
engine; it exists so grooves can be auditioned before the app does.

    python3 render.py <groove-dir> <virtuosity_drums-dir> --drummer drummer1 \
        --style rock --loud 0.8 --complex 0.3 --out demo.wav
"""
import argparse, glob, os, re, subprocess, wave, collections
import numpy as np
from groove import generate

SR = 48000
MICS = {'oh': 1.0, 'kickmic': 0.9, 'snaremic': 0.8, 'room': 0.5}
# Dataset (Roland TD-11) note -> (sample folder, articulation)
MAP = {36: ('kick', 'snon'), 38: ('snare', 'center'), 40: ('snare', 'rimshot'),
       37: ('snare', 'crossstick'), 48: ('htom', 'center'), 50: ('htom', 'center'),
       45: ('ltom', 'halfopen'), 47: ('ltom', 'halfopen'), 43: ('ltom', 'center'),
       58: ('ltom', 'center'), 46: ('hh', 'open'), 26: ('hh', 'open'),
       42: ('hh', 'closed'), 22: ('hh', 'closed'), 44: ('hh', 'pedal'),
       49: ('crash', 'crash'), 57: ('crash', 'crash'), 55: ('crash', 'sizzle'),
       52: ('crash', 'sizzle'), 51: ('ride', 'ride'), 59: ('ride', 'ride'),
       53: ('ride', 'bell')}
_cache = {}


def decode(path):
    if path not in _cache:
        raw = subprocess.run(['ffmpeg', '-v', 'error', '-i', path, '-ac', '2', '-ar', str(SR),
                              '-f', 'f32le', '-'], capture_output=True, check=True).stdout
        _cache[path] = np.frombuffer(raw, np.float32).reshape(-1, 2)
    return _cache[path]


def layers(kit, folder, artic):
    """{velocity_layer: [round-robin file suffixes]} read from the overhead mic."""
    out = collections.defaultdict(list)
    for f in glob.glob(os.path.join(kit, 'Samples', 'oh', folder, f'oh_{folder}_{artic}_vl*.flac')):
        m = re.search(r'_vl(\d+)(?:_rr(\d+))?\.flac$', f)
        out[int(m.group(1))].append(os.path.basename(f)[3:])   # strip "oh_"
    return {k: sorted(v) for k, v in out.items()}


def render(events, bpm, kit, tail=3.0, normalize=True):
    spb = 60.0 / bpm
    total = int((max(p for p, _, _ in events) * spb + tail) * SR)
    mix = np.zeros((total, 2), np.float32)
    lay, rr, pending = {}, collections.Counter(), None
    for pos, note, vel in events:
        if note not in MAP:
            continue
        folder, artic = MAP[note]
        if artic == 'closed' and vel >= 108:
            artic = 'half'                           # hard hats open up a little
        key = (folder, artic)
        if key not in lay:
            lay[key] = layers(kit, folder, artic)
        L = lay[key]
        if not L:
            continue
        n = max(L)
        x = (vel / 127.0) * n
        li = min(n, max(1, int(np.ceil(x))))
        gain = 0.75 + 0.25 * (x - (li - 1))         # small move inside a layer
        name = L[li][rr[key] % len(L[li])]; rr[key] += 1
        start = int(pos * spb * SR)
        hit = np.zeros((0, 2), np.float32)
        for mic, g in MICS.items():
            p = os.path.join(kit, 'Samples', mic, folder, f'{mic}_{name}')
            if os.path.exists(p):
                s = decode(p) * g
                if len(s) > len(hit):
                    hit = np.vstack([hit, np.zeros((len(s) - len(hit), 2), np.float32)])
                hit[:len(s)] += s
        hit = hit[:total - start] * gain
        if folder == 'hh':
            if pending is not None:                  # closing the hat chokes an open one
                s0, h0 = pending
                cut = start - s0
                if 0 <= cut < len(h0):
                    fade = min(int(0.03 * SR), len(h0) - cut)
                    h0 = h0[:cut + fade].copy()
                    h0[cut:] *= np.linspace(1, 0, fade, dtype=np.float32)[:, None]
                mix[s0:s0 + len(h0)] += h0
                pending = None
            if artic == 'open':
                pending = (start, hit)
                continue
        mix[start:start + len(hit)] += hit
    if pending is not None:
        mix[pending[0]:pending[0] + len(pending[1])] += pending[1]
    if not normalize:          # caller sets one gain across several clips
        return mix
    peak = np.abs(mix).max() or 1.0
    return mix / peak * 0.89


def save_wav(audio, path):
    with wave.open(path, 'wb') as w:
        w.setnchannels(2); w.setsampwidth(2); w.setframerate(SR)
        w.writeframes((np.clip(audio, -1, 1) * 32767).astype('<i2').tobytes())


if __name__ == '__main__':
    ap = argparse.ArgumentParser()
    ap.add_argument('root'); ap.add_argument('kit')
    ap.add_argument('--drummer', default='drummer1'); ap.add_argument('--style', default='rock')
    ap.add_argument('--loud', type=float, default=0.5)
    ap.add_argument('--complex', type=float, default=0.5, dest='cx')
    ap.add_argument('--bars', type=int, default=4); ap.add_argument('--bpm', type=float)
    ap.add_argument('--seed', type=int, default=1); ap.add_argument('--out', default='demo.wav')
    a = ap.parse_args()
    ev, bpm, sel, n = generate(a.root, a.drummer, a.style, a.loud, a.cx, a.bars, a.bpm, a.seed)
    save_wav(render(ev, bpm, a.kit), a.out)
    print(f'{a.out}: {len(ev)} hits at {bpm:g} bpm')
