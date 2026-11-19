#!/usr/bin/env python3
"""Packs Big Rusty Drums (Karoryfer Samples, CC0) into a compact MusicBrew kit.

The original has one mono file per microphone per hit. This mixes the close and
overhead microphones of each hit into one mono file, keeps a spread of velocity
layers and round robins, trims long tails, and writes

    <out>/<piece>_v<layer>_r<round robin>.flac     (44.1 kHz, 16 bit, mono)
    <out>/kit.txt                                  (name, licence, per-piece pan and gain)

    python3 build_kit.py "<Big Rusty Drums folder>" resources/kits/big-rusty
"""
import glob, os, re, subprocess, sys, collections
import numpy as np

SR = 44100
# piece -> (drum folder, articulation, velocity layers to keep, round robins, longest tail in seconds, pan)
PIECES = {
    'kick':       ('kick_24', 'kick', 5, 3, 1.6, 0.0),
    'snare':      ('snare_14', 'center', 6, 3, 1.6, 0.0),
    'rimshot':    ('snare_14', 'rimshot', 3, 3, 1.6, 0.0),
    'sidestick':  ('snare_14', 'sidestick', 3, 2, 1.0, 0.0),
    'hat_closed': ('hihat_14', 'cl', 5, 3, 0.8, -0.35),
    'hat_hard':   ('hihat_14', 'lc', 3, 3, 1.2, -0.35),
    'hat_open':   ('hihat_14', 'open', 4, 2, 3.0, -0.35),
    'hat_pedal':  ('hihat_14', 'chik', 3, 2, 0.8, -0.35),
    'tom_hi':     ('tom_14', 'center', 4, 2, 2.2, -0.25),
    'tom_mid':    ('tom_15', 'center', 4, 2, 2.4, 0.15),
    'tom_lo':     ('tom_18', 'center', 4, 2, 2.8, 0.4),
    'crash':      ('crash_17', 'cr', 3, 2, 4.5, -0.45),
    'crash2':     ('crash_sizzle_17', 'cr', 3, 2, 4.5, 0.45),
    'ride':       ('ride_22', 'rd', 4, 2, 3.5, 0.4),
    'ride_bell':  ('ride_22', 'bl', 3, 2, 3.5, 0.4),
}
MICS = {'kick': 1.0, 'top': 1.0, 'cl': 1.0, 'btm': 0.5, 'oh': 0.8, 'sn': 0.25}
VL = re.compile(r'_vl(\d+)(?:_rr(\d+))?\.flac$')


def decode(path):
    raw = subprocess.run(['ffmpeg', '-v', 'error', '-i', path, '-ac', '1', '-ar', str(SR), '-f', 'f32le', '-'],
                         capture_output=True, check=True).stdout
    return np.frombuffer(raw, np.float32)


def main(src, out):
    os.makedirs(out, exist_ok=True)
    for f in glob.glob(os.path.join(out, '*.flac')):
        os.remove(f)
    lines = ['name Big Rusty Drums', 'source Karoryfer Samples, Big Rusty Drums 1.000', 'licence CC0 1.0']
    hits, peak = {}, 0.0
    for piece, (drum, artic, keep, rrs, tail, pan) in PIECES.items():
        found = collections.defaultdict(lambda: collections.defaultdict(list))
        for d in glob.glob(os.path.join(src, 'Samples', drum, artic, '*')):
            g = MICS.get(os.path.basename(d))
            for f in glob.glob(os.path.join(d, '*.flac')) if g else []:
                m = VL.search(f)
                if m:
                    found[int(m.group(1))][int(m.group(2) or 1)].append((f, g))
        layers = sorted(found)
        pick = sorted({layers[round(i * (len(layers) - 1) / max(1, keep - 1))] for i in range(keep)})
        for li, vl in enumerate(pick, 1):
            for ri, rr in enumerate(sorted(found[vl])[:rrs], 1):
                mix = np.zeros(0, np.float32)
                for f, g in found[vl][rr]:
                    s = decode(f) * g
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
    scale = 0.9 / peak                       # one gain for the whole kit keeps the balance between pieces
    for name, mix in hits.items():
        pcm = (np.clip(mix * scale, -1, 1) * 32767).astype('<i2').tobytes()
        subprocess.run(['ffmpeg', '-v', 'error', '-y', '-f', 's16le', '-ar', str(SR), '-ac', '1', '-i', '-',
                        '-compression_level', '12', os.path.join(out, name + '.flac')], input=pcm, check=True)
    with open(os.path.join(out, 'kit.txt'), 'w') as f:
        f.write('\n'.join(lines) + '\n')
    print(f'{len(hits)} hits written to {out}')


if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2])
