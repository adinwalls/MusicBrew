#!/usr/bin/env python3
"""Minimal listening renderer: plays groove events through a CC0 kit,
either Big Rusty Drums (Karoryfer) or Virtuosity Drums (Versilian), or
through the built-in 808-style synth (pass 808 as the kit). Not the real
engine; it exists so grooves can be auditioned before the app does.

    python3 render.py <groove-dir> <kit-dir> --drummer drummer1 \
        --style rock --loud 0.8 --complex 0.3 --out demo.wav
"""
import argparse, glob, os, re, subprocess, wave, collections
import numpy as np
from groove import generate
import synth808

SR = 48000
# Dataset (Roland TD-11) note -> kit piece, used by both kits below.
ROLE = {36: 'kick', 38: 'snare', 40: 'rimshot', 37: 'sidestick',
        48: 'tom_hi', 50: 'tom_hi', 45: 'tom_mid', 47: 'tom_mid', 43: 'tom_lo', 58: 'tom_lo',
        46: 'hat_open', 26: 'hat_open', 42: 'hat_closed', 22: 'hat_closed', 44: 'hat_pedal',
        49: 'crash', 57: 'crash', 55: 'crash2', 52: 'crash2',
        51: 'ride', 59: 'ride', 53: 'ride_bell'}

# Virtuosity Drums (jazz): Samples/<mic>/<folder>/<mic>_<folder>_<artic>_vlN[_rrM].flac
VIRT = {'kick': ('kick', 'snon'), 'snare': ('snare', 'center'), 'rimshot': ('snare', 'rimshot'),
        'sidestick': ('snare', 'crossstick'), 'tom_hi': ('htom', 'center'),
        'tom_mid': ('ltom', 'halfopen'), 'tom_lo': ('ltom', 'center'),
        'hat_open': ('hh', 'open'), 'hat_closed': ('hh', 'closed'), 'hat_hard': ('hh', 'half'),
        'hat_pedal': ('hh', 'pedal'), 'crash': ('crash', 'crash'), 'crash2': ('crash', 'sizzle'),
        'ride': ('ride', 'ride'), 'ride_bell': ('ride', 'bell')}
VIRT_MICS = {'oh': 1.0, 'kickmic': 0.9, 'snaremic': 0.8, 'room': 0.5}

# Big Rusty Drums (rock): Samples/<drum>/<artic>/<mic>/<file>, same file name per mic.
RUSTY = {'kick': ('kick_24', 'kick'), 'snare': ('snare_14', 'center'),
         'rimshot': ('snare_14', 'rimshot'), 'sidestick': ('snare_14', 'sidestick'),
         'tom_hi': ('tom_14', 'center'), 'tom_mid': ('tom_15', 'center'),
         'tom_lo': ('tom_18', 'center'), 'hat_open': ('hihat_14', 'open'),
         'hat_closed': ('hihat_14', 'cl'), 'hat_hard': ('hihat_14', 'lc'),
         'hat_pedal': ('hihat_14', 'chik'), 'crash': ('crash_17', 'cr'),
         'crash2': ('crash_sizzle_17', 'cr'), 'ride': ('ride_22', 'rd'),
         'ride_bell': ('ride_22', 'bl')}
RUSTY_MICS = {'kick': 1.0, 'top': 1.0, 'cl': 1.0, 'btm': 0.5, 'oh': 0.8, 'sn': 0.25}
_cache = {}
VL = re.compile(r'_vl(\d+)(?:_rr(\d+))?\.flac$')


def decode(path):
    if path not in _cache:
        raw = subprocess.run(['ffmpeg', '-v', 'error', '-i', path, '-ac', '2', '-ar', str(SR),
                              '-f', 'f32le', '-'], capture_output=True, check=True).stdout
        _cache[path] = np.frombuffer(raw, np.float32).reshape(-1, 2)
    return _cache[path]


def voices(kit, role):
    """{velocity_layer: [[(file, gain) per mic] per round robin]} for one kit piece."""
    out = collections.defaultdict(lambda: collections.defaultdict(list))
    if os.path.exists(os.path.join(kit, 'Big Rusty Drums.bank.xml')):
        if role not in RUSTY:
            return {}
        drum, artic = RUSTY[role]
        for d in glob.glob(os.path.join(kit, 'Samples', drum, artic, '*')):
            g = RUSTY_MICS.get(os.path.basename(d))
            for f in glob.glob(os.path.join(d, '*.flac')) if g else []:
                m = VL.search(f)
                if m:
                    out[int(m.group(1))][int(m.group(2) or 1)].append((f, g))
    else:
        folder, artic = VIRT[role]
        for mic, g in VIRT_MICS.items():
            for f in glob.glob(os.path.join(kit, 'Samples', mic, folder, f'{mic}_{folder}_{artic}_vl*.flac')):
                m = VL.search(f)
                out[int(m.group(1))][int(m.group(2) or 1)].append((f, g))
    return {vl: [rrs[k] for k in sorted(rrs)] for vl, rrs in out.items()}


def sampled(kit, role, vel, lay, rr):
    """One sampled hit: pick the velocity layer and next round robin, sum the mics."""
    if role not in lay:
        lay[role] = voices(kit, role)
    L = lay[role]
    if not L:
        return None, 1.0
    n = max(L)
    x = (vel / 127.0) * n
    li = min(n, max(1, int(np.ceil(x))))
    while li not in L:
        li -= 1
    gain = 0.75 + 0.25 * (x - (li - 1))             # small move inside a layer
    mics = L[li][rr[role] % len(L[li])]; rr[role] += 1
    hit = np.zeros((0, 2), np.float32)
    for path, g in mics:
        s = decode(path) * g
        if len(s) > len(hit):
            hit = np.vstack([hit, np.zeros((len(s) - len(hit), 2), np.float32)])
        hit[:len(s)] += s
    return hit, gain


def render(events, bpm, kit, tail=3.0, normalize=True):
    spb = 60.0 / bpm
    total = int((max(p for p, _, _ in events) * spb + tail) * SR)
    mix = np.zeros((total, 2), np.float32)
    lay, rr, pending = {}, collections.Counter(), None
    for pos, note, vel in events:
        role = ROLE.get(note)
        if role is None:
            continue
        if role == 'hat_closed' and vel >= 108:
            role = 'hat_hard'                        # hard hats open up a little
        start = int(pos * spb * SR)
        if kit == '808':
            hit = synth808.voice(role, vel)
            gain = 1.0
        else:
            hit, gain = sampled(kit, role, vel, lay, rr)
        if hit is None:
            continue
        folder = 'hh' if role.startswith('hat') else role
        artic = 'open' if role == 'hat_open' else role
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
