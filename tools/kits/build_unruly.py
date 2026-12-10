#!/usr/bin/env python3
"""Packs Unruly Drums (Karoryfer Samples, CC0) into a compact MusicBrew kit: a small, rough, lo-fi
kit for when polished drums are wrong for the song. Uses its "dirty" kick and toms (the toms are its
snare drums with the wires off).

Mixes the close and overhead microphones of each hit to one mono file, keeps a spread of velocity
layers and round robins, trims long tails, and writes

    <out>/<piece>_v<layer>_r<round robin>.flac     (44.1 kHz, 16 bit, mono)
    <out>/kit.txt

    python3 build_unruly.py "<Unruly Drums folder>" resources/kits/unruly
"""
import glob, os, re, subprocess, sys, collections
import numpy as np

SR = 44100
# How loud the whole kit is written, set so the drummers' grooves play as loud as on Big Rusty Drums.
KIT_GAIN = 1.0
# piece -> (drum folder, stroke, velocity layers to keep, round robins, longest tail in seconds, pan,
#           part of the velocity range to use (0..1), gain against the rest of the kit)
# The gains bring the kit's balance close to Big Rusty's on the same grooves (the balance already checked by ear).
PIECES = {
    'kick':       ('k20', 'kick_dirty', 5, 3, 1.4, 0.0, (0.1, 1.0), 1.0),
    'snare':      ('s14', 's14_center', 6, 3, 1.4, 0.0, (0.1, 1.0), 0.6),
    'rimshot':    ('s14', 's14_rimshot', 3, 3, 1.4, 0.0, (0.3, 1.0), 0.6),
    'sidestick':  ('s14', 's14_sstick', 3, 2, 1.0, 0.0, (0.2, 1.0), 0.6),
    'hat_closed': ('h14', 'hh_closed_tip', 5, 3, 0.8, -0.35, (0.1, 1.0), 0.42),
    'hat_hard':   ('h14', 'hh_closed_shank', 3, 3, 1.2, -0.35, (0.2, 1.0), 0.42),   # the shank of the stick: the accented closed hat
    'hat_open':   ('h14', 'hh_open_tip', 4, 2, 3.0, -0.35, (0.1, 1.0), 0.42),
    'hat_pedal':  ('h14', 'hh_footchik', 3, 2, 0.8, -0.35, (0.2, 1.0), 0.42),
    'tom_hi':     ('s13', 's13_tom_dirty', 4, 2, 2.0, -0.25, (0.1, 1.0), 0.47),     # the 13 inch snare, wires off
    'tom_mid':    ('s14', 's14_tom_dirty', 4, 2, 2.2, 0.15, (0.1, 1.0), 0.47),      # the 14 inch snare, wires off
    'tom_lo':     ('s22', 's22_tom_dirty', 4, 2, 2.6, 0.4, (0.1, 1.0), 0.47),       # the 22 inch drum, played from above
    'crash':      ('c16', 'cr_edge', 3, 2, 4.5, -0.45, (0.3, 1.0), 1.12),
    'crash2':     ('r20', 'ride_edge', 3, 2, 4.5, 0.45, (0.3, 1.0), 1.12),          # the ride, crashed on its edge, is the second crash
    'ride':       ('r20', 'ride_bow', 4, 2, 3.5, 0.4, (0.1, 1.0), 1.12),
    'ride_bell':  ('r20', 'ride_bell', 3, 2, 3.5, 0.4, (0.2, 1.0), 1.12),
}
MICS = {'in': 1.0, 'out': 0.7, 'top': 1.0, 'btm': 0.5, 'cl': 1.0, 'oh': 0.5, 'ohl': 0.3, 'ohr': 0.3}
NAME = re.compile(r'_vl(\d+)_rr(\d+)\.flac$')


def decode(path):
    raw = subprocess.run(['ffmpeg', '-v', 'error', '-i', path, '-ac', '1', '-ar', str(SR), '-f', 'f32le', '-'],
                         capture_output=True, check=True).stdout
    return np.frombuffer(raw, np.float32)


def main(src, out):
    os.makedirs(out, exist_ok=True)
    for f in glob.glob(os.path.join(out, '*.flac')):
        os.remove(f)
    lines = ['name Unruly', 'source Karoryfer Samples, Unruly Drums', 'licence CC0 1.0']
    hits, peak = {}, 0.0
    for piece, (folder, prefix, keep, rrs, tail, pan, (lo, hi), gain) in PIECES.items():
        found = collections.defaultdict(lambda: collections.defaultdict(list))     # [velocity layer][round robin] = [(file, gain)]
        for f in glob.glob(os.path.join(src, 'Samples', folder, '*', 'rr*', prefix + '_vl*.flac')):
            m, mic = NAME.search(f), f.split(os.sep)[-3]
            if m and mic in MICS:
                found[int(m.group(1))][int(m.group(2))].append((f, MICS[mic]))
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
