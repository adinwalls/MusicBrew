#!/usr/bin/env python3
"""Packs the shaker, cabasa and tambourine from Virtuosity Drums (Versilian Studios, CC0) into
MusicBrew's percussion kit.

Each stroke mixes the close and mid microphones to mono and is cut around its loudest moment:
a little before it (the swoosh that leads into a shaker stroke) and a short tail after. The lead
time is written to kit.txt so the sampler can start each stroke early and land its peak on the
beat. Writes <out>/<piece>_v1_r<n>.flac and <out>/kit.txt.

    python3 build_percussion.py "<Virtuosity Drums folder>" resources/kits/percussion
"""
import glob, os, re, subprocess, sys
import numpy as np

SR = 44100
# piece -> (folder, file pattern, seconds before the peak, seconds after it, gain, pan).
# The gains sit each instrument about 14 dB under the kit at a medium loudness, measured on the
# drummers' grooves (the landing-page preview was turned down to about there after Adin's ears).
PIECES = {
    'shaker_down': ('shaker', 'LShaker_Shake1D_rr*_{mic}.wav', 0.045, 0.20, 0.10, 0.30),
    'shaker_up':   ('shaker', 'LShaker_Shake1U_rr*_{mic}.wav', 0.045, 0.20, 0.10, 0.30),
    'cabasa_soft': ('cabasa', 'Cabasa1_Rub_v1_rr*_{mic}.wav', 0.030, 0.17, 0.30, 0.30),
    'cabasa_hard': ('cabasa', 'Cabasa1_Rub_v2_rr*_{mic}.wav', 0.030, 0.17, 0.14, 0.30),
    'tambourine':  ('tambourine', 'Tamb1_Shake_rr*_{mic}.wav', 0.030, 0.24, 0.17, -0.30),
}
MICS = {'Close': 1.0, 'Mid': 0.5}


def decode(path):
    raw = subprocess.run(['ffmpeg', '-v', 'error', '-i', path, '-ac', '1', '-ar', str(SR), '-f', 'f32le', '-'],
                         capture_output=True, check=True).stdout
    return np.frombuffer(raw, np.float32)


def main(src, out):
    os.makedirs(out, exist_ok=True)
    for f in glob.glob(os.path.join(out, '*.flac')):
        os.remove(f)
    lines = ['name Percussion', 'source Versilian Studios, Virtuosity Drums', 'licence CC0 1.0']
    strokes = {}
    for piece, (folder, pattern, pre, post, gain, pan) in PIECES.items():
        files = sorted(glob.glob(os.path.join(src, 'Samples', 'perc', 'close', folder, pattern.format(mic='Close'))),
                       key=lambda p: int(re.search(r'_rr(\d+)_', p).group(1)))
        for rr, close in enumerate(files, 1):
            mix = None
            for mic, g in MICS.items():
                x = decode(close.replace('/close/', '/' + mic.lower() + '/').replace('_Close.wav', '_' + mic + '.wav')) * g
                mix = x if mix is None else (np.pad(mix, (0, max(0, len(x) - len(mix)))) + np.pad(x, (0, max(0, len(mix) - len(x)))))
            env = np.convolve(np.abs(mix), np.ones(int(0.005 * SR)) / (0.005 * SR), 'same')
            peak = int(env.argmax())
            a, b = max(0, peak - int(pre * SR)), min(len(mix), peak + int(post * SR))
            cut = mix[a:b].copy()
            fin, fout = int(0.004 * SR), int(len(cut) * 0.45)
            cut[:fin] *= np.linspace(0, 1, fin)
            cut[-fout:] *= np.linspace(1, 0, fout) ** 2
            strokes[(piece, rr)] = cut
        lines.append(f'piece {piece} pan {pan:g} gain {gain:g} lead {pre:g} velocity linear')
    scale = 0.9 / max(float(np.abs(c).max()) for c in strokes.values())
    for (piece, rr), cut in strokes.items():
        pcm = (np.clip(cut * scale, -1, 1) * 32767).astype('<i2').tobytes()
        subprocess.run(['ffmpeg', '-v', 'error', '-y', '-f', 's16le', '-ar', str(SR), '-ac', '1', '-i', '-',
                        '-compression_level', '12', os.path.join(out, f'{piece}_v1_r{rr}.flac')], input=pcm, check=True)
    open(os.path.join(out, 'kit.txt'), 'w').write('\n'.join(lines) + '\n')
    print(f'{len(strokes)} strokes written to {out}')


if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2])
