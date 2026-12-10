#!/usr/bin/env python3
"""Packs Virtuosity Drums (Versilian Studios, CC0) into a compact MusicBrew kit: a natural,
contemporary jazz kit played with sticks.

The original has one file per microphone per hit (kick mic, snare mic, overheads, mid, room).
This mixes the microphones of each hit to one mono file, keeps a spread of velocity layers and
round robins, trims long tails, and writes

    <out>/<piece>_v<layer>_r<round robin>.flac     (44.1 kHz, 16 bit, mono)
    <out>/kit.txt

Where a drum was sampled at many loudness levels with no round robins (the snare has 36), the
level just above each chosen one serves as its second round robin.

    python3 build_virtuosity.py "<Virtuosity Drums folder>" resources/kits/virtuosity
"""
import glob, os, re, subprocess, sys, collections
import numpy as np

SR = 44100
# How loud the whole kit is written. Set so that the drummers' grooves play at the same loudness
# as on Big Rusty Drums (measured with the engine; see docs/DESIGN.md).
KIT_GAIN = 0.63
# piece -> (drum folder, articulation, velocity layers to keep, round robins, longest tail in seconds, pan, which microphones)
CLOSE_KICK = {'kickmic': 1.0, 'oh': 0.45, 'mid': 0.35, 'room': 0.12}
CLOSE_SNARE = {'snaremic': 1.0, 'oh': 0.6, 'mid': 0.35, 'room': 0.12}
OVERHEAD = {'oh': 1.0, 'mid': 0.45, 'room': 0.12}
TOMS = {'oh': 1.0, 'mid': 0.6, 'snaremic': 0.3, 'room': 0.12}
PIECES = {
    'kick':       ('kick', 'snon', 4, 3, 1.6, 0.0, CLOSE_KICK),
    'snare':      ('snare', 'center', 6, 2, 1.6, 0.0, CLOSE_SNARE),
    'rimshot':    ('snare', 'rimshot', 3, 2, 1.6, 0.0, CLOSE_SNARE),
    'sidestick':  ('snare', 'crossstick', 3, 2, 1.0, 0.0, CLOSE_SNARE),
    'hat_closed': ('hh', 'closed', 4, 3, 0.8, -0.35, OVERHEAD),
    'hat_hard':   ('hh', 'half', 3, 3, 1.2, -0.35, OVERHEAD),
    'hat_open':   ('hh', 'open', 4, 2, 3.0, -0.35, OVERHEAD),
    'hat_pedal':  ('hh', 'pedal', 3, 2, 0.8, -0.35, OVERHEAD),
    'tom_hi':     ('htom', 'center', 4, 2, 2.2, -0.25, TOMS),
    'tom_mid':    ('ltom', 'offcenter', 4, 2, 2.4, 0.15, TOMS),     # the kit has two toms: the low one, struck off-centre, is the middle voice
    'tom_lo':     ('ltom', 'center', 4, 2, 2.8, 0.4, TOMS),
    'crash':      ('crash', 'crash', 3, 2, 4.5, -0.45, OVERHEAD),
    'crash2':     ('flatride', 'crash', 3, 1, 4.5, 0.45, OVERHEAD),   # the flat ride, crashed, is the second crash
    'ride':       ('ride', 'ride', 3, 2, 3.5, 0.4, OVERHEAD),
    'ride_bell':  ('ride', 'bell', 3, 2, 3.5, 0.4, OVERHEAD),
}
# The hi-hat and cymbals were recorded quiet against the drums, as a jazz kit is played. They are raised so
# the kit's balance sits close to Big Rusty's on the same grooves (the balance already checked by ear).
BALANCE = {'hat_': 1.8, 'crash': 1.9, 'ride': 1.9}


def balance(piece):
    return next((g for prefix, g in BALANCE.items() if piece.startswith(prefix)), 1.0)


VL = re.compile(r'_vl(\d+)(?:_rr(\d+))?\.flac$')


def decode(path):
    raw = subprocess.run(['ffmpeg', '-v', 'error', '-i', path, '-ac', '1', '-ar', str(SR), '-f', 'f32le', '-'],
                         capture_output=True, check=True).stdout
    return np.frombuffer(raw, np.float32)


def main(src, out):
    os.makedirs(out, exist_ok=True)
    for f in glob.glob(os.path.join(out, '*.flac')):
        os.remove(f)
    lines = ['name Virtuosity', 'source Versilian Studios, Virtuosity Drums (beta 0.924)', 'licence CC0 1.0']
    hits, peak = {}, 0.0
    for piece, (drum, artic, keep, rrs, tail, pan, mics) in PIECES.items():
        # found[velocity layer][round robin] = [(file, microphone gain), ...]
        found = collections.defaultdict(lambda: collections.defaultdict(list))
        for mic, g in mics.items():
            for f in glob.glob(os.path.join(src, 'Samples', mic, drum, f'{mic}_{drum}_{artic}_vl*.flac')):
                m = VL.search(f)
                if m:
                    found[int(m.group(1))][int(m.group(2) or 1)].append((f, g))
        layers = sorted(found)
        if not layers:
            sys.exit(f'no samples found for {piece} ({drum}/{artic})')
        robins = max(len(found[v]) for v in layers)
        if robins == 1 and len(layers) >= 2 * keep:      # many levels, no round robins: neighbouring levels take turns
            low = round(0.12 * len(layers))               # the very quietest levels are barely a touch: start a little above them
            pick = [layers[low + round(i * (len(layers) - rrs - low) / max(1, keep - 1))] for i in range(keep)]
            chosen = [[found[layers[layers.index(v) + k]][1] for k in range(rrs)] for v in pick]
        else:
            pick = sorted({layers[round(i * (len(layers) - 1) / max(1, keep - 1))] for i in range(keep)})
            chosen = [[found[v][rr] for rr in sorted(found[v])[:rrs]] for v in pick]
        for li, takes in enumerate(chosen, 1):
            for ri, files in enumerate(takes, 1):
                mix = np.zeros(0, np.float32)
                for f, g in files:
                    s = decode(f) * g * balance(piece)
                    if len(s) > len(mix):
                        mix = np.concatenate([mix, np.zeros(len(s) - len(mix), np.float32)])
                    mix[:len(s)] += s
                n = min(len(mix), int(tail * SR))
                mix = mix[:n].copy()
                fade = min(n, int(0.25 * tail * SR))
                mix[n - fade:] *= np.linspace(1, 0, fade, dtype=np.float32) ** 2
                hits[f'{piece}_v{li}_r{ri}'] = mix
                peak = max(peak, float(np.abs(mix).max()))
        lines.append(f'piece {piece} pan {pan:g} layers {len(chosen)}')
    scale = 0.9 / peak * KIT_GAIN            # one gain for the whole kit keeps the balance between pieces
    for name, mix in hits.items():
        pcm = (np.clip(mix * scale, -1, 1) * 32767).astype('<i2').tobytes()
        subprocess.run(['ffmpeg', '-v', 'error', '-y', '-f', 's16le', '-ar', str(SR), '-ac', '1', '-i', '-',
                        '-compression_level', '12', os.path.join(out, name + '.flac')], input=pcm, check=True)
    with open(os.path.join(out, 'kit.txt'), 'w') as f:
        f.write('\n'.join(lines) + '\n')
    print(f'{len(hits)} hits written to {out}, loudest sample {peak:.3f} before scaling')


if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2])
