#!/usr/bin/env python3
"""Packs Swirly Drums (Karoryfer Samples, CC0) into a compact MusicBrew kit: a small kit played with
brushes, for quiet, indie and jazz-leaning songs.

Uses the dry close microphones (not the "wet" room versions). Keeps a spread of velocity layers
and round robins, trims long tails, and writes

    <out>/<piece>_v<layer>_r<round robin>.flac     (44.1 kHz, 16 bit, mono)
    <out>/kit.txt

    python3 build_swirly.py "<Swirly Drums folder>" resources/kits/swirly
"""
import glob, os, re, subprocess, sys, collections
import numpy as np

SR = 44100
# How loud the whole kit is written, set so the drummers' grooves play as loud as on Big Rusty Drums.
KIT_GAIN = 1.0
# piece -> (folder, file prefix, velocity layers to keep, round robins, longest tail in seconds, pan,
#           part of the velocity range to use (0..1), gain against the rest of the kit)
# The gains bring the kit's balance close to Big Rusty's on the same grooves (the balance already checked by
# ear): as recorded, the dug-in snare stroke was far louder than everything else and the toms and cymbals far quieter.
PIECES = {
    'kick':       ('marching_kick', 'marching_kick', 5, 3, 1.4, 0.0, (0.1, 1.0), 1.1),
    'snare':      ('snare_main', 'snare_hit', 6, 3, 1.2, 0.0, (0.1, 1.0), 0.6),
    'rimshot':    ('snare_dig', 'snare_dig', 3, 3, 1.2, 0.0, (0.3, 1.0), 0.26),     # the brush dug in: the kit's accent stroke
    'sidestick':  ('snare_edge', 'snare_edge', 3, 2, 1.0, 0.0, (0.2, 1.0), 0.42),   # the edge of the head, where a stick kit has a side-stick
    'hat_closed': ('hat_closed', 'hh_closed', 5, 3, 0.8, -0.35, (0.1, 1.0), 0.8),
    'hat_hard':   ('hat_half', 'hh_half', 3, 3, 1.2, -0.35, (0.2, 1.0), 0.8),
    'hat_open':   ('hat_open', 'hh_open', 4, 2, 3.0, -0.35, (0.1, 1.0), 0.8),
    'hat_pedal':  ('hat_foot', 'hh_foot', 3, 2, 0.8, -0.35, (0.2, 1.0), 0.8),
    'tom_hi':     ('tom_mhi', 'tom_mhi', 4, 2, 2.0, -0.25, (0.1, 1.0), 3.5),
    'tom_mid':    ('tom_mlow', 'tom_mlow', 4, 2, 2.2, 0.15, (0.1, 1.0), 3.5),
    'tom_lo':     ('tom_floor', 'tom_floor', 4, 2, 2.6, 0.4, (0.1, 1.0), 3.5),
    'crash':      ('crash', 'crash', 3, 2, 4.5, -0.45, (0.3, 1.0), 2.5),
    'crash2':     ('splash', 'splash', 3, 2, 3.0, 0.45, (0.3, 1.0), 2.5),          # the splash is the second, lighter crash
    'ride':       ('ride', 'ride', 4, 2, 3.5, 0.4, (0.1, 0.75), 2.5),
    'ride_bell':  ('ride', 'ride', 3, 2, 3.5, 0.4, (0.8, 1.0), 2),               # no bell was sampled: the ride's hardest strokes stand in
}
# The two microphones on the kick and the snare, mixed to one.
MICS = {'beater': 1.0, 'reso': 0.7, 'top': 1.0, 'btm': 0.5, None: 1.0}
NAME = re.compile(r'_vl(\d+)_rr(\d+)(?:_([a-z]+))?\.wav$')


def decode(path):
    raw = subprocess.run(['ffmpeg', '-v', 'error', '-i', path, '-ac', '1', '-ar', str(SR), '-f', 'f32le', '-'],
                         capture_output=True, check=True).stdout
    return np.frombuffer(raw, np.float32)


def main(src, out):
    os.makedirs(out, exist_ok=True)
    for f in glob.glob(os.path.join(out, '*.flac')):
        os.remove(f)
    lines = ['name Swirly', 'source Karoryfer Samples, Swirly Drums 1.104', 'licence CC0 1.0']
    hits, peak = {}, 0.0
    for piece, (folder, prefix, keep, rrs, tail, pan, (lo, hi), gain) in PIECES.items():
        found = collections.defaultdict(lambda: collections.defaultdict(list))     # [velocity layer][round robin] = [(file, gain)]
        for f in glob.glob(os.path.join(src, 'Samples', folder, prefix + '_vl*.wav')):
            m = NAME.search(f)
            if m and m.group(3) in MICS:
                found[int(m.group(1))][int(m.group(2))].append((f, MICS[m.group(3)]))
        layers = sorted(found)
        if not layers:
            sys.exit(f'no samples found for {piece} ({folder}/{prefix})')
        a, b = round(lo * (len(layers) - 1)), round(hi * (len(layers) - 1))
        pick = sorted({layers[a + round(i * (b - a) / max(1, keep - 1))] for i in range(keep)})
        for li, vl in enumerate(pick, 1):
            for ri, rr in enumerate(sorted(found[vl])[:rrs], 1):
                mix = np.zeros(0, np.float32)
                for f, g in found[vl][rr]:
                    s = decode(f) * g * gain
                    if len(s) > len(mix):
                        mix = np.concatenate([mix, np.zeros(len(s) - len(mix), np.float32)])
                    mix[:len(s)] += s
                n = min(len(mix), int(tail * SR))
                mix = mix[:n].copy()
                fade = min(n, int(0.25 * tail * SR))
                mix[n - fade:] *= np.linspace(1, 0, fade, dtype=np.float32) ** 2
                hits[f'{piece}_v{li}_r{ri}'] = mix
                peak = max(peak, float(np.abs(mix).max()))
        lines.append(f'piece {piece} pan {pan:g} layers {len(pick)}')
    scale = 0.9 / peak * KIT_GAIN
    for name, mix in hits.items():
        pcm = (np.clip(mix * scale, -1, 1) * 32767).astype('<i2').tobytes()
        subprocess.run(['ffmpeg', '-v', 'error', '-y', '-f', 's16le', '-ar', str(SR), '-ac', '1', '-i', '-',
                        '-compression_level', '12', os.path.join(out, name + '.flac')], input=pcm, check=True)
    with open(os.path.join(out, 'kit.txt'), 'w') as f:
        f.write('\n'.join(lines) + '\n')
    print(f'{len(hits)} hits written to {out}, loudest sample {peak:.3f} before scaling')


if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2])
