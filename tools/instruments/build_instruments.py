#!/usr/bin/env python3
"""Packs MusicBrew's sampled instruments from their source libraries into small folders the app loads.

  Piano: Salamander Grand Piano V3 by Alexander Holm (CC BY 3.0), https://github.com/sfzinstruments/SalamanderGrandPiano
         every sampled note (a minor third apart), two of its sixteen loudness layers (5 and 12).
  Bass:  Growlybass by Karoryfer Samples (CC0), https://github.com/sfzinstruments/karoryfer.growlybass
         the sustained notes, first round robin, soft (p) and hard (ff).

usage: build_instruments.py <SalamanderGrandPiano checkout> <karoryfer.growlybass checkout> <resources/instruments>

Each instrument folder holds instrument.txt and one FLAC per note and layer:
  name <shown name>
  release <seconds a note takes to die away after the key is let go>
  zone <MIDI note the sample was played at> <layer, 0 = soft> <gain> <file>
`gain` evens the layers out, so loudness follows how hard the key is hit and only the tone changes between layers.
Needs ffmpeg and numpy.
"""
import os, subprocess, sys
import numpy as np

SR = 48000        # the engine's own rate, so nothing is converted when an instrument loads
NAMES = {'C': 0, 'C#': 1, 'D': 2, 'D#': 3, 'E': 4, 'F': 5, 'F#': 6, 'G': 7, 'G#': 8, 'A': 9, 'A#': 10, 'B': 11}


def read(path, channels):
    raw = subprocess.run(['ffmpeg', '-v', 'error', '-i', path, '-f', 'f32le', '-ac', str(channels), '-ar', str(SR), '-'],
                         check=True, capture_output=True).stdout
    return np.frombuffer(raw, dtype='<f4').reshape(-1, channels).copy()


def write(path, x):
    subprocess.run(['ffmpeg', '-v', 'error', '-y', '-f', 'f32le', '-ac', str(x.shape[1]), '-ar', str(SR), '-i', '-',
                    '-sample_fmt', 's16', '-compression_level', '8', path], input=x.astype('<f4').tobytes(), check=True)


def shape(x, seconds, lead=0.004):
    """Starts just before the note sounds, keeps `seconds`, and fades the end out."""
    env = np.abs(x).max(axis=1)
    start = max(0, int(np.argmax(env > 0.02 * env.max())) - int(lead * SR))
    x = x[start:start + int(seconds * SR)]
    fade = min(len(x), int(0.6 * SR))
    x[-fade:] *= np.linspace(1.0, 0.0, fade)[:, None] ** 2
    return x


def loudness(x):
    return float(np.sqrt(np.mean(x[int(0.05 * SR):int(0.6 * SR)] ** 2)) + 1e-9)     # after the pluck or hammer, which is louder on hard notes


def pitch(x):
    """The note a sample plays, from how well it matches itself one period later."""
    seg = x[int(0.3 * SR):int(1.3 * SR), 0]
    seg = seg - seg.mean()
    spec = np.fft.rfft(seg, 1 << 17)
    ac = np.fft.irfft(np.abs(spec) ** 2)
    lo, hi = int(SR / 700), int(SR / 28)
    lag = lo + int(np.argmax(ac[lo:hi]))
    return int(round(69 + 12 * np.log2(SR / lag / 440.0)))


def piano(src, out):
    os.makedirs(out, exist_ok=True)
    lines = ['name Piano', 'release 0.28']
    notes = sorted({f[:-5].rsplit('v', 1)[0] for f in os.listdir(os.path.join(src, 'Samples')) if f.endswith(('v5.flac', 'v12.flac'))},
                   key=lambda n: (int(n[-1]), NAMES[n[:-1]]))
    peak = 0.0
    made = []
    for n in notes:
        midi = 12 * (int(n[-1]) + 1) + NAMES[n[:-1]]
        seconds = float(np.interp(midi, [21, 60, 108], [9.0, 7.0, 2.5]))       # low strings ring longest
        layers = [shape(read(os.path.join(src, 'Samples', f'{n}v{v}.flac'), 2), seconds) for v in (5, 12)]
        ref = loudness(layers[1])
        for k, x in enumerate(layers):
            made.append((midi, k, ref / loudness(x), x))
            peak = max(peak, float(np.abs(x).max()))
    for midi, k, gain, x in made:
        name = f'n{midi:03d}_l{k}.flac'
        write(os.path.join(out, name), x / peak * 0.9)
        lines.append(f'zone {midi} {k} {gain:.3f} {name}')
    open(os.path.join(out, 'instrument.txt'), 'w').write('\n'.join(lines) + '\n')
    print(f'{out}: {len(made)} samples')


def bass(src, out):
    os.makedirs(out, exist_ok=True)
    lines = ['name Bass', 'release 0.09']
    made = {}
    peak = 0.0
    for f in sorted(os.listdir(os.path.join(src, 'sustain'))):
        for k, tag in enumerate(('_p_rr1', '_ff_rr1')):
            if tag in f:
                x = shape(read(os.path.join(src, 'sustain', f), 1), 6.0)
                made.setdefault(pitch(x), {})[k] = x
                peak = max(peak, float(np.abs(x).max()))
    n = 0
    for midi in sorted(made):
        if len(made[midi]) < 2:
            continue
        ref = loudness(made[midi][1])
        for k in (0, 1):
            name = f'n{midi:03d}_l{k}.flac'
            write(os.path.join(out, name), made[midi][k] / peak * 0.9)
            lines.append(f'zone {midi} {k} {ref / loudness(made[midi][k]):.3f} {name}')
            n += 1
    open(os.path.join(out, 'instrument.txt'), 'w').write('\n'.join(lines) + '\n')
    print(f'{out}: {n} samples, notes {sorted(made)}')


if __name__ == '__main__':
    piano(sys.argv[1], os.path.join(sys.argv[3], 'piano'))
    bass(sys.argv[2], os.path.join(sys.argv[3], 'bass'))
