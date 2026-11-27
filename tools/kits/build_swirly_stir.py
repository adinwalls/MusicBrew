#!/usr/bin/env python3
"""Makes the brush stir for the Swirly kit: the swirl of a brush on the snare head, as short swells
that play where the drummer's shaker, cabasa or tambourine would on the other kits.

Swirly Drums (Karoryfer Samples, CC0) has the stir as long continuous recordings. This cuts swells
out of them: a quarter of a second each, rising for 60 ms and dying away, so that played one after
another on the eighths or sixteenths they join into a swirl with a pulse. Writes
<out>/<piece>_v1_r<n>.flac and <out>/kit.txt, with every percussion piece name mapped to a stir so
whichever instrument a drummer normally brings, the brush plays instead.

    python3 build_swirly_stir.py "<Swirly Drums folder>" resources/kits/swirly-stir
"""
import glob, os, subprocess, sys
import numpy as np

SR = 44100
RISE, LENGTH = 0.06, 0.26
# piece -> (which stir recording: 1 slowest .. 4 fastest, with the wires ("") or on the bare skin ("_skin"), gain)
# The gains sit the stir about as far under the kit as the shaker sits under the other kits.
PIECES = {
    'shaker_down': (3, '', 1.0), 'shaker_up': (4, '', 1.0),
    'cabasa_soft': (2, '', 1.0), 'cabasa_hard': (4, '', 1.0),
    'tambourine': (3, '', 1.0),
}
GAIN = 0.19


def decode(path):
    raw = subprocess.run(['ffmpeg', '-v', 'error', '-i', path, '-ac', '1', '-ar', str(SR), '-f', 'f32le', '-'],
                         capture_output=True, check=True).stdout
    return np.frombuffer(raw, np.float32)


def main(src, out):
    os.makedirs(out, exist_ok=True)
    for f in glob.glob(os.path.join(out, '*.flac')):
        os.remove(f)
    lines = ['name Brush stir', 'source Karoryfer Samples, Swirly Drums 1.104', 'licence CC0 1.0']
    n, rise = int(LENGTH * SR), int(RISE * SR)
    shape = np.concatenate([np.linspace(0, 1, rise) ** 1.5, np.exp(-np.arange(n - rise) / (0.07 * SR))]).astype(np.float32)
    strokes, peak = {}, 0.0
    for piece, (speed, skin, gain) in PIECES.items():
        for rr in range(1, 5):
            x = decode(os.path.join(src, 'Samples', 'snare_stir', f'stir_dl{speed}{skin}_rr{rr}.wav'))
            # the loudest steady stretch of the recording, away from its start and end
            hop = SR // 20
            level = np.array([np.sqrt(np.mean(x[i:i + n] ** 2)) for i in range(SR, len(x) - SR - n, hop)])
            at = SR + int(np.argmax(level)) * hop
            s = x[at:at + n] * shape * gain
            strokes[f'{piece}_v1_r{rr}'] = s
            peak = max(peak, float(np.abs(s).max()))
        lines.append(f'piece {piece} pan 0 gain {GAIN:g} lead {RISE:g} velocity linear')
    for name, s in strokes.items():
        pcm = (np.clip(s / peak * 0.9, -1, 1) * 32767).astype('<i2').tobytes()
        subprocess.run(['ffmpeg', '-v', 'error', '-y', '-f', 's16le', '-ar', str(SR), '-ac', '1', '-i', '-',
                        '-compression_level', '12', os.path.join(out, name + '.flac')], input=pcm, check=True)
    with open(os.path.join(out, 'kit.txt'), 'w') as f:
        f.write('\n'.join(lines) + '\n')
    print(f'{len(strokes)} stir strokes written to {out}')


if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2])
