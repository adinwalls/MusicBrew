#!/usr/bin/env python3
"""Renders MusicBrew's own 808-style kit from the synthesiser in tools/drummer/synth808.py.

Every sound is generated, so the kit is MusicBrew's outright. Each piece is rendered at four
strengths (the synth changes tone as well as level with how hard it is hit) and written as
<out>/<piece>_v<layer>_r1.flac plus kit.txt, the same layout as the sampled kits.

    python3 build_808.py resources/kits/808
"""
import os, sys, glob, subprocess
import numpy as np
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'drummer'))
import synth808

SR = 48000
LAYERS = (32, 64, 96, 127)           # each layer is rendered at the top of the quarter of the velocity range it covers
PAN = {'hat_closed': -0.3, 'hat_hard': -0.3, 'hat_open': -0.3, 'hat_pedal': -0.3, 'tom_hi': -0.25, 'tom_mid': 0.15,
       'tom_lo': 0.4, 'crash': -0.4, 'crash2': 0.4, 'ride': 0.35, 'ride_bell': 0.35}
PIECES = ['kick', 'snare', 'rimshot', 'sidestick', 'hat_closed', 'hat_hard', 'hat_open', 'hat_pedal',
          'tom_hi', 'tom_mid', 'tom_lo', 'crash', 'crash2', 'ride', 'ride_bell']


def main(out, gain):
    os.makedirs(out, exist_ok=True)
    for f in glob.glob(os.path.join(out, '*.flac')):
        os.remove(f)
    lines = ['name 808', 'source MusicBrew (synthesised, tools/drummer/synth808.py)', 'licence MusicBrew\'s own']
    for piece in PIECES:
        for li, vel in enumerate(LAYERS, 1):
            x = synth808.voice(piece, vel)[:, 0] * gain
            pcm = (np.clip(x, -1, 1) * 32767).astype('<i2').tobytes()
            subprocess.run(['ffmpeg', '-v', 'error', '-y', '-f', 's16le', '-ar', str(SR), '-ac', '1', '-i', '-',
                            '-compression_level', '12', os.path.join(out, f'{piece}_v{li}_r1.flac')], input=pcm, check=True)
        lines.append(f'piece {piece} pan {PAN.get(piece, 0):g} layers {len(LAYERS)}')
    open(os.path.join(out, 'kit.txt'), 'w').write('\n'.join(lines) + '\n')
    print(f'{len(PIECES) * len(LAYERS)} sounds written to {out}')


if __name__ == '__main__':
    main(sys.argv[1], float(sys.argv[2]) if len(sys.argv) > 2 else 0.5)
