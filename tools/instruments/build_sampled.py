#!/usr/bin/env python3
"""Builds the sampled instruments chosen by audition (2026-12-22) into resources/instruments.

usage: build_sampled.py <folder with the source checkouts> <resources/instruments> [sample sets...]   (`sounds`: only the settings, no samples)

The folder holds checkouts named as below; only the parts named in SETS are read:
  vsco    https://github.com/sgossner/VSCO-2-CE                        CC0 1.0
  vcsl    https://github.com/sgossner/VCSL                             CC0 1.0
  meat    https://github.com/sfzinstruments/karoryfer.meatbass         CC0 1.0
  rhodes  https://github.com/sfzinstruments/jlearman.jRhodes3d         CC BY 4.0 (Jeffrey Learman)
  synth   NOTES=1 OUT=synth <the program tools/auditions/make_vintage.py writes>: two synth pads, note by note

Every third note of an instrument is made here from the recordings: tuned, evened out in loudness, layered and placed in the
stereo field as it was in the audition. Held sounds get a loop with its crossfade already in the file. What moves over time
(chorus, tremolo, tape, compression) is done by the app: see Finish.hpp and the settings in TABLE.
Needs ffmpeg and numpy. See build_instruments.py for the format of instrument.txt; `loop` here gives a loop's start and end in frames.
"""
import glob, os, re, subprocess, sys
from concurrent.futures import ProcessPoolExecutor
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import synth_sounds

SR = 48000
STEP = {'c': 0, 'd': 2, 'e': 4, 'f': 5, 'g': 7, 'a': 9, 'b': 11}


def named(text):          # the MIDI note in a file name such as VlnEns_susVib_A#2_v1
    m = re.search(r'(?:^|_)([A-Ga-g])([#b]?)(-?\d)(?=_|\.|$)', text)
    return STEP[m[1].lower()] + {'#': 1, 'b': -1, '': 0}[m[2]] + 12 * (int(m[3]) + 1)


def load(path):
    raw = subprocess.run(['ffmpeg', '-v', 'error', '-i', path, '-t', '14', '-f', 'f32le', '-ac', '2', '-ar', str(SR), '-'],
                         capture_output=True, check=True, stdin=subprocess.DEVNULL).stdout
    x = np.frombuffer(raw, '<f4').reshape(-1, 2).astype(float)
    env = np.abs(x).max(1)
    return x[max(0, int(np.argmax(env > env.max() * 0.02)) - 60):]


def pitch(x):             # in Hz, from how well the sound matches itself one period later
    y = x.mean(1)[3000:3000 + SR]
    if len(y) < 4000:
        return 0.0
    y = y * np.hanning(len(y))
    a = np.fft.irfft(np.abs(np.fft.rfft(y, 1 << 17)) ** 2)[:SR // 25]
    if a[0] <= 0:
        return 0.0
    a = a / a[0]
    lo = SR // 2500
    k = lo + int(np.argmax(a[lo:]))
    for q in range(lo + 1, k):
        if a[q] > 0.9 * a[k] and a[q] > a[q - 1] and a[q] >= a[q + 1]:
            k = q
            break
    if k <= lo or k + 1 >= len(a):
        return 0.0
    return SR / (k + (a[k - 1] - a[k + 1]) / (2 * (a[k - 1] - 2 * a[k] + a[k + 1]) + 1e-12))


def partial(x, near):      # the strongest partial within a semitone of `near` Hz: for tines and bars, whose overtones confuse pitch()
    y = x.mean(1)[2000:40000]
    s = np.abs(np.fft.rfft(y * np.hanning(len(y)), 1 << 18))
    f = np.fft.rfftfreq(1 << 18, 1 / SR)
    s[(f < near / 1.06) | (f > near * 1.06)] = 0
    return float(f[s.argmax()])


def bank(paths, layer, struck=False):
    """[note it really plays, layer, sound], with the library's way of numbering octaves worked out from the sound itself."""
    rows = []
    for p in sorted(paths):
        b = os.path.basename(p)
        l = layer(b)
        if l is not None:
            rows.append((named(b.rsplit('.', 1)[0]), l, load(p)))
    hz = [pitch(x) for _, _, x in rows]
    off = [69 + 12 * np.log2(f / 440) - n if f > 0 else None for f, (n, _, _) in zip(hz, rows)]
    octave = 12 * round(np.median([o for o in off if o is not None]) / 12)
    out = []
    for (n, l, x), o in zip(rows, off):
        if struck:
            o = 69 + 12 * np.log2(partial(x, 440 * 2 ** ((n + octave - 69) / 12)) / 440) - n
        c = 0.0 if o is None else o - octave
        c -= 12 * round(c / 12)
        out.append((n + octave + (c if abs(c) <= 0.6 else 0.0), l, x))
    return out


def note(B, n, seconds, v, layer=None, detune=0.0, pan=0.0, shift=0):
    """One note of a bank: the nearest recording, moved to the pitch, at an even loudness."""
    n += shift
    layers = sorted({b[1] for b in B})
    q = layers[min(len(layers) - 1, int(v * len(layers) * 0.999))] if layer is None else layer
    root, _, x = min([b for b in B if b[1] == q] or B, key=lambda b: abs(b[0] - n))
    r = 2 ** ((n - root + detune / 100) / 12)
    p = np.arange(min(int(seconds * SR), int(len(x) / r) - 1)) * r
    y = np.stack([np.interp(p, np.arange(len(x)), x[:, c]) for c in (0, 1)], 1)
    y *= 0.1 / (np.sqrt((x[2000:26000] ** 2).mean()) + 1e-9)
    return y * np.array([min(1, 1 - pan), min(1, 1 + pan)])


def add(*xs):
    out = np.zeros((max(len(x) for x in xs), 2))
    for x in xs:
        out[:len(x)] += x
    return out


def tone(x, f):           # a gentle filter given by its response over frequency
    n = len(x) + 4096
    s = np.fft.rfft(x, n, axis=0)
    return np.fft.irfft(s * f(np.fft.rfftfreq(n, 1 / SR))[:, None], n, axis=0)[:len(x)]


def looped(x):
    """Finds a loop in a held note and works its crossfade into the sound. Returns the sound, the loop's start and its end."""
    fade = int(0.4 * SR)
    a = max(fade, int(len(x) * 0.30))
    m = x.mean(1)
    ref = m[a - fade:a]
    lo, hi = int(len(x) * 0.80), len(x) - 200
    n = 1 << int(np.ceil(np.log2(hi - lo + 2 * fade)))
    seg = m[lo - fade:hi]
    c = np.fft.irfft(np.fft.rfft(seg, n) * np.conj(np.fft.rfft(ref, n)), n)[:hi - lo]
    power = np.concatenate([[0.0], np.cumsum(seg ** 2)])
    e = np.sqrt(np.maximum(1e-12, power[fade:fade + hi - lo] - power[:hi - lo]))
    end = lo + int(np.argmax(c / e))
    match = float((c / e).max() / np.sqrt((ref ** 2).sum()))
    t = np.linspace(0, 1, fade)[:, None]
    # Sounds that match add up in level, unrelated ones in power: the crossfade follows how well the two ends match.
    up, down = t, 1 - t
    norm = np.sqrt(up ** 2 + down ** 2 + 2 * up * down * max(0.0, min(1.0, match)))
    y = x[:end + 4].copy()
    y[end - fade:end] = (x[end - fade:end] * down + x[a - fade:a] * up) / norm
    y[end:] = x[a:a + 4]
    return y, a, end


ROOT = ''
def files(folder, pattern, skip=None):
    return [p for p in glob.glob(os.path.join(ROOT, folder.replace('[', '[[]'), pattern)) if not (skip and re.search(skip, p))]


def num(p):
    return lambda b: int(re.search(p, b)[1]) if re.search(p, b) else None


one = lambda b: 1
sizes = lambda b: {'soft': 1, 'med': 2, 'medium': 2, 'loud': 3}[re.search(r'soft|medium|med|loud', b)[0]]
VLN = 'vsco/Strings/Violin Section/'
PIANO = 'vcsl/Chordophones/Zithers/'
STRUCK = 'vcsl/Idiophones/Struck Idiophones/'


def upright():
    B = bank(files(PIANO + 'Upright Piano, Knight/Sustains', '*.wav'), num(r'vl(\d)'))
    return lambda n, v, s: note(B, n, s, v)

def felt():
    B = bank(files(PIANO + 'Upright Piano, Knight/Sustains', '*vl1*.wav'), one)
    return lambda n, v, s: tone(note(B, n, s, v), lambda f: 1 / np.sqrt(1 + (f / 1500) ** 2.6))

def grand():
    B = bank(files(PIANO + 'Grand Piano, Steinway B/Sus', '*.wav'), num(r'vl(\d)'))
    return lambda n, v, s: note(B, n, s, v)

def tines():
    B = bank(files('rhodes/jRhodes3d-mono', '*.flac'), num(r'_(\d)\.flac'))
    return lambda n, v, s: note(B, n, s, v)

def worn():
    f = tines()
    return lambda n, v, s: tone(f(n, v, s), lambda q: 1 / np.sqrt(1 + (q / 3600) ** 6) * (q / (q + 110)))

def organ():
    B = bank(files('vcsl/Aerophones/Edge-blown Aerophones/Pipe Organ/Quiet', '*Man3Quiet_*.wav'), one)
    return lambda n, v, s: note(B, n, s, v)

def strings():
    hi = bank(files(VLN + 'susVib', '*.wav'), num(r'_v(\d)'))
    mid = bank(files('vsco/Strings/Viola Section/susvib', '*.wav'), num(r'_v(\d)'))
    low = bank(files('vsco/Strings/Cello Section/susvib', '*.wav'), num(r'_v(\d)'))
    def f(n, v, s):
        if n < 54: return note(low, n, s, v, pan=0.35)
        if n < 62: return note(mid, n, s, v, pan=0.15)
        return add(note(hi, n, s, v, pan=-0.35), 0.6 * note(hi, n, s, v, shift=12, pan=-0.2, detune=5)) if n <= 80 else note(hi, n, s, v, pan=-0.35)
    return f

def pizz():
    hi = bank(files(VLN + 'Pizz', '*rr1.wav'), num(r'_v(\d)'))
    low = bank(files('vsco/Strings/Cello Section/pizzT', '*RR1.wav'), num(r'_v(\d)'))
    return lambda n, v, s: note(low, n, s, v, pan=0.3) if n < 58 else note(hi, n, s, v, pan=-0.3)

def horns():
    B = bank(files('vsco/Brass/F Horn/sus', '*.wav'), num(r'_v(\d)'))
    return lambda n, v, s: note(B, n, s, v * 0.6)

def simple(folder, pattern, layer, shift=0, skip=None, struck=False):
    def make():
        B = bank(files(folder, pattern, skip), layer, struck)
        return lambda n, v, s: note(B, n, s, v, shift=shift)
    return make


# ---- organs and layered pads (the third audition) ----
PIPES = 'vcsl/Aerophones/Edge-blown Aerophones/'

def quiet(): return bank(files(PIPES + 'Pipe Organ/Quiet', '*Man3Quiet_*.wav'), one)
def ranks(k): return bank(files(PIPES + 'Renaissance Organ/' + k, '*.wav'), one)
def section(where): return bank(files('vsco/Strings/' + where, '*.wav'), num(r'_v(\d)'))
def violins(): return section('Violin Section/susVib')
def violas(): return section('Viola Section/susvib')
def cellos(): return section('Cello Section/susvib')

def plain(B):
    X = B()
    return lambda n, v, s: note(X, n, s, v)

def organ_pedals():
    B, P = quiet(), bank(files(PIPES + 'Pipe Organ/Quiet Pedal', '*.wav'), one)
    return lambda n, v, s: add(note(B, n, s, v), note(P, n, s, v)) if n < 50 else note(B, n, s, v)

def two(a, b, k):
    A, B = a(), b()
    return lambda n, v, s: add(note(A, n, s, v), k * note(B, n, s, v))

def reed():
    B = bank(files('vcsl/Aerophones/Free Aerophones/Harmonica-Hohner-Super64/Sustains/Normal', '*.wav'), one)
    return lambda n, v, s: add(note(B, n, s, v, detune=-6, pan=-0.4), note(B, n, s, v, detune=6, pan=0.4))

def recorders():
    X = [bank(files(PIPES + f'Baroque {k} Recorder/SusVib', '*.wav'), one) for k in ('Bass', 'Tenor', 'Alto')]
    return lambda n, v, s: note(X[0], n, s, v, pan=0.3) if n < 58 else note(X[1], n, s, v, pan=-0.3) if n < 66 else note(X[2], n, s, v)

def swell(x, seconds):
    return x * np.minimum(1, np.arange(len(x)) / (seconds * SR))[:, None]

def organ_strings():
    B, hi, low = quiet(), violins(), cellos()
    return lambda n, v, s: add(note(B, n, s, v), 0.6 * swell(note(hi, n, s, v, pan=-0.3), 0.5) if n >= 57 else 0.6 * swell(note(low, n, s, v, pan=0.3), 0.5))

def organ_glass():
    B, G = quiet(), bank(files('vcsl/Idiophones/Friction Idiophones/Wine Glasses/Sustains', '**/*.wav'), one)
    return lambda n, v, s: add(swell(note(B, n, s, v), 0.25), 0.4 * swell(note(G, n, s, v, shift=12), 0.6)) if n >= 57 else swell(note(B, n, s, v), 0.25)


def cloud(B, n, seconds, size=0.22, overlap=7, spread=0.8, detune=7, octave=0.12, seed=1, where=(0.12, 0.6), shift=0):
    """A held note made of short overlapping pieces of a recording, scattered in time, place and pitch. It swells in over about a second."""
    g = np.random.default_rng(seed * 1000 + n)
    n += shift
    layers = sorted({b[1] for b in B})
    root, _, x = min([b for b in B if b[1] == layers[len(layers) // 2]], key=lambda b: abs(b[0] - n))
    x = x.mean(1)
    level = 0.1 / (np.sqrt((x[2000:26000] ** 2).mean()) + 1e-9)
    out = np.zeros((int(seconds * SR), 2))
    for i in range(int(seconds / size * overlap)):
        at = max(0.0, (i + g.uniform(-0.5, 0.5)) * size / overlap)
        up = 12 if g.random() < octave else 0
        r = 2 ** ((n - root + up + g.normal(0, detune) / 100) / 12)
        m = int(size * g.uniform(0.7, 1.5) * SR)
        p = g.uniform(*where) * len(x) + np.arange(m) * r
        if p[-1] >= len(x) - 2:
            p = p - (p[-1] - len(x) + 3)
        if p[0] < 0:
            continue
        y = np.interp(p, np.arange(len(x)), x) * np.hanning(m) * (1 - np.exp(-3 * at)) * level * (0.55 if up else 1) / np.sqrt(overlap / 2)
        pan = g.uniform(-spread, spread)
        a = int(at * SR)
        y = y[:len(out) - a]
        out[a:a + len(y), 0] += y * np.sqrt(0.5 * (1 - pan))
        out[a:a + len(y), 1] += y * np.sqrt(0.5 * (1 + pan))
    return out * 1.4


def sub(n, seconds):      # a plain low tone under the lowest notes
    t = np.arange(int(seconds * SR)) / SR
    f = 440 * 2 ** ((n - 69) / 12)
    return ((np.sin(2 * np.pi * f * t) + 0.15 * np.sin(4 * np.pi * f * t)) * np.minimum(1, t / 0.5) * 0.14)[:, None] * np.ones(2)


def layers(*parts):
    """parts: (bank, weight, lowest note, highest note, settings of the cloud, or None for the recording held as it is)."""
    def make():
        loaded = [(b(), w, lo, hi, k) for b, w, lo, hi, k in parts]
        def f(n, v, s):
            xs = [w * (cloud(B, n, s, seed=i + 2, **k) if k is not None else swell(note(B, n, s, v), 0.9)) for i, (B, w, lo, hi, k) in enumerate(loaded) if lo <= n <= hi]
            return add(*xs, *([0.7 * sub(n, s)] if n < 50 else []))
        return f
    return make

def tine(): return bank(files('rhodes/jRhodes3d-mono', '*.flac'), num(r'_(\d)\.flac'))
def flutes(): return bank(files('vsco/Woodwinds/Flute/susvib', '*_1.wav'), one)
def glass(): return bank(files('vcsl/Idiophones/Friction Idiophones/Wine Glasses/Sustains', '**/*.wav'), one)
def harps(): return bank(files('vsco/Strings/Harp', '*.wav'), one)
def bowed(): return bank(files(STRUCK + 'Vibraphone/Bowed', '*.wav'), one)
def soft(): return bank(files(PIANO + 'Upright Piano, Knight/Sustains', '*vl1*.wav'), one)
def horn(): return bank(files('vsco/Brass/F Horn/sus', '*.wav'), num(r'_v(\d)'))

def synth(patch, *parts):
    """One of the synths of the second audition, rendered note by note by tools/auditions (NOTES=1), with clouds round it."""
    def make():
        rest = layers(*parts)()
        def f(n, v, s):
            x = np.fromfile(os.path.join(ROOT, 'synth', f'{patch}_{n}.f32'), '<f4').reshape(-1, 2)[:int(s * SR)].astype(float)
            return add(x * 0.1 / np.sqrt((x[SR:3 * SR] ** 2).mean()), rest(n, v, s))
        return f
    return make


# how it is made, lowest and highest note, seconds at the bottom and at the top, loudness layers, held (looped), stereo
SETS = {
    'upright':  (upright, 24, 105, 5.0, 1.8, 2, False, True),
    'felt':     (felt, 24, 105, 5.0, 1.8, 1, False, True),
    'grand80':  (grand, 24, 105, 5.0, 1.8, 2, False, True),
    'tines':    (tines, 29, 98, 6.0, 2.5, 2, False, False),
    'worn':     (worn, 29, 98, 6.0, 2.5, 2, False, False),
    'organ':    (organ, 36, 96, 5.0, 5.0, 1, True, True),
    'strings':  (strings, 36, 91, 6.0, 6.0, 1, True, True),
    'pizz':     (pizz, 36, 88, 1.6, 0.8, 2, False, True),
    'horns':    (horns, 36, 78, 6.0, 6.0, 1, True, True),
    'harp':     (simple('vsco/Strings/Harp', '*.wav', one), 28, 101, 4.5, 1.8, 1, False, True),
    'vibes':    (simple(STRUCK + 'Vibraphone/Soft Mallets', '*.wav', num(r'_v(\d)')), 53, 89, 5.0, 3.0, 2, False, True),
    'marimba':  (simple(STRUCK + 'Marimba', '*.wav', sizes), 41, 97, 2.4, 1.0, 2, False, True),
    'kalimba':  (simple('vcsl/Idiophones/Plucked Idiophones/Kalimba, Kenya', '*.wav', one, 0, '_k15_', True), 56, 83, 3.5, 2.0, 1, False, True),
    'glock':    (simple(STRUCK + 'Glockenspiel', '*.wav', sizes, 12), 65, 98, 3.0, 2.0, 1, False, True),
    'glasses':  (simple('vcsl/Idiophones/Friction Idiophones/Wine Glasses/Sustains', '**/*.wav', one, 12), 60, 78, 6.0, 6.0, 1, True, True),
    'upbass':   (simple('meat/Samples/pizz', '*rr1.wav', num(r'vl(\d)'), 0, 'perc'), 24, 62, 4.0, 2.5, 2, False, False),
    'sax':      (simple('vcsl/Aerophones/Reed Aerophones/Tenor Saxophone/Vibrato', '*.wav', num(r'var(\d)')), 46, 79, 4.5, 4.5, 1, True, True),
    'flute':    (simple('vsco/Woodwinds/Flute/susvib', '*_1.wav', one), 60, 96, 4.5, 4.5, 1, True, True),
    'organ-pedals':  (organ_pedals, 28, 96, 5.0, 5.0, 1, True, True),
    'organ-full':    (lambda: plain(lambda B=bank(files(PIPES + 'Pipe Organ/Loud', '*Man3*.wav'), one): B), 36, 96, 5.0, 5.0, 1, True, True),
    'flute-organ':   (lambda: plain(lambda B=ranks("8'"): B), 36, 88, 5.0, 5.0, 1, True, True),
    'two-ranks':     (lambda: two(lambda: ranks("8'"), lambda: ranks("4'"), 0.55), 36, 88, 5.0, 5.0, 1, True, True),
    'small-full':    (lambda: plain(lambda B=ranks('Full'): B), 36, 88, 5.0, 5.0, 1, True, True),
    'spin-organ':    (lambda: two(quiet, lambda: ranks("4'"), 0.35), 36, 96, 5.0, 5.0, 1, True, True),
    'reed':          (reed, 36, 96, 5.0, 5.0, 1, True, True),
    'recorders':     (recorders, 41, 89, 4.0, 4.0, 1, True, True),
    'organ-strings': (organ_strings, 36, 91, 6.0, 6.0, 1, True, True),
    'organ-glass':   (organ_glass, 36, 91, 6.0, 6.0, 1, True, True),
    'string-cloud':  (layers((violins, 1.0, 56, 127, dict(size=0.28)), (cellos, 1.0, 0, 61, dict(size=0.35, octave=0.05))), 36, 92, 8.0, 8.0, 1, True, True),
    'organ-cloud':   (layers((quiet, 1.0, 0, 127, dict(size=0.4, overlap=8, detune=9, octave=0.2)), (quiet, 0.45, 0, 127, None)), 36, 92, 8.0, 8.0, 1, True, True),
    'breath':        (layers((glass, 0.5, 57, 127, dict(size=0.3, shift=12, octave=0.05)), (flutes, 0.8, 57, 127, dict(size=0.18)), (violas, 0.75, 0, 127, dict(size=0.35, octave=0))), 36, 92, 8.0, 8.0, 1, True, True),
    'tine-cloud':    (layers((tine, 1.0, 0, 127, dict(size=0.16, overlap=6, octave=0.18, detune=6, where=(0.02, 0.3))), (tine, 0.35, 0, 127, dict(size=0.5, octave=0, detune=2, where=(0.0, 0.1)))), 36, 92, 8.0, 8.0, 1, True, True),
    'harp-dust':     (layers((violins, 1.0, 56, 127, dict(size=0.35, octave=0)), (cellos, 1.0, 0, 61, dict(size=0.35, octave=0)), (harps, 0.4, 0, 88, dict(size=0.09, overlap=2.2, spread=1, octave=0.4, where=(0.0, 0.03), shift=12))), 36, 92, 8.0, 8.0, 1, True, True),
    'bowed-metal':   (layers((bowed, 1.0, 0, 127, dict(size=0.45, octave=0.1, detune=5))), 36, 92, 8.0, 8.0, 1, True, True),
    'felt-cloud':    (layers((soft, 1.0, 0, 127, dict(size=0.25, octave=0.15, where=(0.01, 0.12))), (violas, 0.5, 0, 127, dict(size=0.4, octave=0))), 36, 92, 8.0, 8.0, 1, True, True),
    'horn-cloud':    (layers((horn, 1.0, 0, 72, dict(size=0.4, overlap=8, detune=8, octave=0)), (quiet, 0.5, 0, 72, dict(size=0.3, octave=0.15)), (quiet, 0.9, 73, 127, dict(size=0.3, octave=0.15))), 36, 92, 8.0, 8.0, 1, True, True),
    'wave-strings':  (synth('n3', (violins, 0.6, 56, 127, dict(size=0.25, octave=0.2)), (cellos, 0.6, 0, 61, dict(size=0.35, octave=0))), 36, 92, 8.0, 8.0, 1, True, True),
    'brass-organ':   (synth('y1', (quiet, 0.6, 0, 127, dict(size=0.35, octave=0.2))), 36, 92, 8.0, 8.0, 1, True, True),
    'on-tape':       (layers((violas, 0.8, 0, 127, dict(size=0.4, octave=0.05)), (quiet, 0.8, 0, 127, dict(size=0.4, octave=0.1)), (tine, 0.5, 0, 127, dict(size=0.5, octave=0, where=(0.0, 0.1)))), 36, 92, 8.0, 8.0, 1, True, True),
}


for _id, _v in synth_sounds.V.items():
    SETS[_id] = ((lambda i: lambda: synth_sounds.maker(ROOT, i))(_id), _v['lo'], _v['hi'], _v['seconds'], _v['seconds'], _v['layers'], bool(_v['held']), True)

def build(name, out):
    make, low, high, s0, s1, layers, held, stereo = SETS[name]
    f = make()
    folder = os.path.join(out, 'samples', name)
    os.makedirs(folder, exist_ok=True)
    for old in glob.glob(os.path.join(folder, 'n*.ogg')):
        os.remove(old)
    made, notes = [], list(range(low, high + 1, 4 if s0 >= 8 else 3))          # the pads change least from note to note
    for n in notes:
        seconds = float(np.interp(n, [low, high], [s0, s1]))
        for k in range(layers):
            v = 0.7 if layers == 1 else (0.5, 0.92)[k]
            x = f(n, v, seconds)
            loop = None
            if name in ('glasses', 'bowed-metal'):        # a finger round a glass, or a bow, comes and goes: evened out, or the loop would pump
                w = SR // 3
                c = np.cumsum(np.pad(x.mean(1) ** 2, (w // 2 + 1, w - w // 2 - 1), 'reflect'))
                e = (c[w:] - c[:-w])[:len(x)] / w                 # the loudness around each moment, over a third of a second
                e = np.pad(e, (0, len(x) - len(e)), 'edge')
                e = np.sqrt(np.maximum(e, e.max() * 1e-3))
                x = x * (0.1 / e)[:, None]
            if held:
                x, a, e = looped(x)
                loop = (a, e)
            else:
                fade = min(len(x) // 2, int(0.5 * SR))
                x[-fade:] *= np.linspace(1, 0, fade)[:, None] ** 2
            if name in ('kalimba', 'marimba', 'pizz'):       # the click of the thumb, mallet or finger stands far above the note: rounded off
                x = 0.8 * np.tanh(x / 0.8)
            made.append((n, k, x, loop))
    lines = [] if stereo else ['mono']
    total = 0
    for n, k, x, loop in made:
        peak = float(np.abs(x).max()) / 0.8
        file = f'n{n:03d}_l{k}.ogg'
        y = (x / peak).astype('<f4')
        if not stereo:
            y = y.mean(1, keepdims=True).astype('<f4')
        subprocess.run(['ffmpeg', '-v', 'error', '-y', '-f', 'f32le', '-ac', str(y.shape[1]), '-ar', str(SR), '-i', '-', '-c:a', 'libvorbis',
                        '-q:a', '5' if s0 >= 8 else '6', '-map_metadata', '-1', '-fflags', '+bitexact', '-flags:a', '+bitexact', os.path.join(folder, file)], input=y.tobytes(), check=True)
        lines.append(f'zone {n} {k} {peak:.4f} {file}')
        if loop:
            lines.append(f'loop {n} {k} {loop[0]} {loop[1]}')
        total += len(x)
    with open(os.path.join(folder, 'samples.txt'), 'w') as t:
        t.write('\n'.join(lines) + '\n')
    size = sum(os.path.getsize(p) for p in glob.glob(folder + '/*.ogg'))
    return f'{name}: {len(made)} samples, {size / 1e6:.1f} MB on disk, {total * 4 * (2 if stereo else 1) / 1e6:.0f} MB in memory'


# The sounds: id, group, name, what it is, the C its keyboard starts on, which samples, attack, release, finish, space, steep low cut.
# `level` and `out` were measured (tools/instruments/level_sampled.cpp) so every sound meets its drive and compressor at the same
# loudness, and leaves as loud as the Piano.
TABLE = [
    ('upright', 'Pianos', 'Upright piano', 'An old player upright in a small room', 36, 'upright', 0, 0.34, 'lowcut 45 drive 0.15 low 1 high 2 comp 0.5', '1 18 0 0', 0),
    ('felt', 'Pianos', 'Felt piano', 'Soft and dark', 36, 'felt', 0, 0.57, 'lowcut 40 drive 0.15 low 2.5 comp 0.6', '13 22 0 0', 0),
    ('grand80', 'Pianos', 'Bright 80s grand', 'Chorused and compressed', 36, 'grand80', 0, 0.40, 'lowcut 60 drive 0.3 low 1 high 5 chorus 0.6 chorusHz 0.7 comp 0.7', '7 16 0 0', 0),
    ('epiano', 'Electric keys', 'Electric piano', 'Tines, played straight', 36, 'tines', 0, 0.34, 'lowcut 45 drive 0.2 low 1 high 2.5 comp 0.5', '1 14 0 0', 0),
    ('epiano-wide', 'Electric keys', 'Electric piano, wide', 'Stereo tremolo and chorus', 36, 'tines', 0, 0.34, 'lowcut 45 drive 0.25 low 1.5 high 3 chorus 0.45 comp 0.5 tremolo 0.32 tremoloHz 4.6', '7 20 0 0', 0),
    ('lofi-keys', 'Electric keys', 'Lo-fi keys', 'Through worn tape', 36, 'worn', 0, 0.34, 'lowcut 70 drive 0.55 low 2 high -2 chorus 0.2 chorusHz 0.4 comp 0.7 tape 1', '1 16 0 0', 0),
    ('chapel-organ', 'Organs', 'Chapel organ', 'Quiet pipes', 36, 'organ', 0.03, 0.71, 'lowcut 45 drive 0.2 low 1 high 1 chorus 0.3 chorusHz 0.8 comp 0.4', '13 24 0 0', 0),
    ('chapel-pedals', 'Organs', 'Chapel organ with pedals', 'Deep foot pedals under the low keys', 36, 'organ-pedals', 0.03, 0.86, 'lowcut 32 drive 0.2 low 1.5 high 1 chorus 0.3 chorusHz 0.8 comp 0.4', '13 26 0 0', 0),
    ('chapel-full', 'Organs', 'Chapel organ, full', 'Opened up and brighter', 36, 'organ-full', 0.03, 0.86, 'lowcut 45 drive 0.15 low 1 chorus 0.2 chorusHz 0.8 comp 0.4', '13 26 0 0', 0),
    ('flute-organ', 'Organs', 'Small flute organ', 'Renaissance pipes, soft and round', 36, 'flute-organ', 0.03, 0.86, 'lowcut 45 drive 0.15 low 1.5 chorus 0.3 chorusHz 0.7 comp 0.4', '13 26 0 0', 0),
    ('two-ranks', 'Organs', 'Small organ, two ranks', 'Two sets of pipes together', 36, 'two-ranks', 0.03, 0.86, 'lowcut 45 drive 0.15 low 1 chorus 0.3 chorusHz 0.7 comp 0.4', '13 26 0 0', 0),
    ('small-full', 'Organs', 'Small organ, full', 'Every pipe: bright and old', 36, 'small-full', 0.03, 0.86, 'lowcut 45 drive 0.1 low 1 high -1 chorus 0.2 chorusHz 0.7 comp 0.4', '13 24 0 0', 0),
    ('tape-organ', 'Organs', 'Worn tape organ', 'Wobbling and dark', 36, 'organ', 0.03, 0.86, 'lowcut 50 drive 0.5 low 2 high -4 chorus 0.3 chorusHz 0.5 comp 0.6 tape 1 dark 2600', '1 20 0 0', 0),
    ('spinning-organ', 'Organs', 'Spinning organ', 'Through a turning speaker', 36, 'spin-organ', 0.03, 0.86, 'lowcut 50 drive 0.45 low 1.5 chorus 0.2 comp 0.5 spin 0.22 spinHz 5.6', '7 20 0 0', 0),
    ('reed-organ', 'Organs', 'Reed organ', 'Like a harmonium', 36, 'reed', 0.03, 0.86, 'lowcut 50 drive 0.3 low 2 high 1 chorus 0.3 comp 0.5 dark 2200', '7 20 0 0', 0),
    ('recorder-choir', 'Organs', 'Recorder choir', 'Breathy wooden pipes', 36, 'recorders', 0.03, 0.71, 'lowcut 60 drive 0.05 low 1.5 high 1 chorus 0.2 comp 0.4', '13 28 0 0', 0),
    ('organ-strings', 'Organs', 'Organ and strings', 'A string section behind the pipes', 36, 'organ-strings', 0.03, 1.4, 'lowcut 40 drive 0.1 low 1.5 high 1 chorus 0.2 chorusHz 0.7 comp 0.4', '13 30 0 0', 0),
    ('organ-glass', 'Organs', 'Organ and glass', 'Slow, with rubbed glasses on top', 36, 'organ-glass', 0, 2.3, 'lowcut 40 drive 0.1 low 1.5 chorus 0.3 comp 0.4', '14 32 0 0', 0),
    ('string-cloud', 'Pads', 'String cloud', 'Violins and cellos in tiny pieces', 36, 'string-cloud', 0, 2.5, 'lowcut 30 drive 0.25 low 1.5 high 2 chorus 0.25 chorusHz 0.4 comp 0.4 dark 2200 opens 2.2', '14 32 0 0', 0),
    ('organ-cloud', 'Pads', 'Organ cloud', 'The chapel organ, blurred and slow', 36, 'organ-cloud', 0, 2.5, 'lowcut 30 drive 0.25 low 1.5 high 2 chorus 0.25 chorusHz 0.4 comp 0.4 dark 2000 opens 2', '14 32 0 0', 0),
    ('breath-glass', 'Pads', 'Breath and glass', 'Flute, violas and wine glasses', 36, 'breath', 0, 2.5, 'lowcut 30 drive 0.15 low 1.5 high 1 chorus 0.25 chorusHz 0.4 comp 0.4 dark 2600 opens 1.8', '14 36 0 0', 0),
    ('ep-cloud', 'Pads', 'Electric piano cloud', 'Dark and warm', 36, 'tine-cloud', 0, 2.5, 'lowcut 30 drive 0.3 low 1.5 high 3 chorus 0.35 chorusHz 0.4 comp 0.4 dark 1900 opens 2', '14 32 0 0', 0),
    ('harp-dust', 'Pads', 'Strings with harp dust', 'Soft strings, sparkles of harp', 36, 'harp-dust', 0, 2.5, 'lowcut 30 drive 0.15 low 1.5 high 2 chorus 0.2 chorusHz 0.4 comp 0.4 dark 3000 opens 1.6', '13 36 0 0', 0),
    ('bowed-metal', 'Pads', 'Bowed metal', 'Bowed vibraphone, smooth and glowing', 36, 'bowed-metal', 0, 2.5, 'lowcut 30 drive 0.15 low 1.5 high 1 chorus 0.25 chorusHz 0.4 comp 0.4 dark 3000 opens 1.8', '21 32 0 0', 0),
    ('felt-cloud', 'Pads', 'Felt cloud', 'Soft piano and violas, very warm', 36, 'felt-cloud', 0, 2.5, 'lowcut 30 drive 0.3 low 1.5 high 3 chorus 0.25 chorusHz 0.4 comp 0.4 dark 1500 opens 2', '14 32 0 0', 0),
    ('horn-cloud', 'Pads', 'Horn cloud', 'Horns and organ, round and wide', 36, 'horn-cloud', 0, 2.5, 'lowcut 30 drive 0.3 low 1.5 high 2 chorus 0.25 chorusHz 0.4 comp 0.4 dark 1700 opens 2', '14 32 0 0', 0),
    ('wave-strings', 'Pads', 'Wave pad and strings', 'A synth pad with string grains', 36, 'wave-strings', 0, 2.5, 'lowcut 30 drive 0.2 low 1 high 1 comp 0.3', '14 32 0 0', 0),
    ('brass-organ', 'Pads', 'Big brass and organ', 'Slow analog brass with organ grains', 36, 'brass-organ', 0, 2.5, 'lowcut 30 drive 0.2 low 1 high 1 comp 0.3', '14 32 0 0', 0),
    ('on-tape', 'Pads', 'Everything on tape', 'Violas, organ and electric piano, worn', 36, 'on-tape', 0, 2.5, 'lowcut 30 drive 0.45 low 1.5 high 1 chorus 0.3 chorusHz 0.4 comp 0.5 tape 1.2 dark 1500 opens 1.8', '14 30 0 0', 0),
    ('strings', 'Strings, horns and harp', 'String section', 'Violins, violas and cellos', 36, 'strings', 0.03, 0.46, 'lowcut 75 drive 0.1 low 1 high 2 comp 0.4', '13 26 0 0', 1),
    ('slow-strings', 'Strings, horns and harp', 'Slow strings', 'Swelling, in a big hall', 36, 'strings', 0.30, 1.4, 'lowcut 75 drive 0.05 low 2 high 1.5 comp 0.3', '14 38 0 0', 1),
    ('pizzicato', 'Strings, horns and harp', 'Plucked strings', 'A pizzicato section', 36, 'pizz', 0, 1.4, 'lowcut 45 low 1.5 high 2.5 comp 0.4', '13 24 0 0', 0),
    ('horns', 'Strings, horns and harp', 'Soft horns', 'Warm and held', 36, 'horns', 0.12, 1.0, 'lowcut 75 drive 0.1 low 2 high 1.5 comp 0.3', '14 36 0 0', 1),
    ('harp', 'Strings, horns and harp', 'Harp', 'Concert harp', 36, 'harp', 0, 3.4, 'lowcut 50 low 0.5 high 2 comp 0.3', '13 26 0 0', 0),
    ('vibraphone', 'Mallets and bells', 'Vibraphone', 'Soft mallets, slow tremolo', 48, 'vibes', 0, 2.9, 'lowcut 90 drive 0.05 low 1 high 1.5 comp 0.3 tremolo 0.22 tremoloHz 5', '13 24 0 0', 1),
    ('marimba', 'Mallets and bells', 'Marimba', 'Wooden and close', 36, 'marimba', 0, 2.3, 'lowcut 60 low 1.5 high 2 comp 0.3', '1 22 0 0', 0),
    ('kalimba', 'Mallets and bells', 'Kalimba', 'Thumb piano with an echo', 48, 'kalimba', 0, 2.6, 'lowcut 90 drive 0.1 low 1 high 2.5 comp 0.5', '7 18 3 22', 1),
    ('glockenspiel', 'Mallets and bells', 'Glockenspiel', 'Small and bright; sounds an octave up', 60, 'glock', 0, 3.4, 'lowcut 350 comp 0.2', '13 24 0 0', 1),
    ('wine-glasses', 'Mallets and bells', 'Wine glasses', 'Rubbed glass; sounds an octave up', 48, 'glasses', 0.5, 2.3, 'lowcut 90 low 1 high 1 chorus 0.2 chorusHz 0.4 comp 0.3', '21 36 0 0', 0),
    ('upright-bass', 'Basses', 'Upright bass', 'Plucked double bass', 24, 'upbass', 0, 0.26, 'lowcut 32 drive 0.25 low 1.5 high 3 comp 0.8', '0 8 0 0', 0),
    ('tenor-sax', 'Winds', 'Tenor sax', 'With vibrato', 36, 'sax', 0.015, 0.34, 'lowcut 80 drive 0.2 low 1 high 2 comp 0.6', '7 22 3 12', 1),
    ('flute', 'Winds', 'Flute', 'With vibrato', 48, 'flute', 0.02, 0.40, 'lowcut 110 drive 0.05 low 1 high 2 comp 0.5', '13 28 0 0', 0),
]
LEVELS = {
    'upright': (3.567, 0.457),
    'felt': (3.629, 0.462),
    'grand80': (3.632, 0.513),
    'epiano': (2.952, 0.442),
    'epiano-wide': (2.952, 0.603),
    'lofi-keys': (4.037, 0.537),
    'chapel-organ': (1.369, 0.575),
    'strings': (1.280, 0.398),
    'slow-strings': (1.337, 0.398),
    'pizzicato': (1.597, 0.484),
    'horns': (1.590, 0.437),
    'harp': (2.703, 0.447),
    'vibraphone': (2.650, 0.417),
    'marimba': (2.869, 0.427),
    'kalimba': (2.345, 0.437),
    'glockenspiel': (2.001, 0.299),
    'wine-glasses': (1.200, 0.501),
    'upright-bass': (3.090, 0.531),
    'tenor-sax': (4.235, 0.372),
    'flute': (3.414, 0.343),
    'chapel-pedals': (1.186, 0.603),
    'chapel-full': (1.399, 0.417),
    'flute-organ': (1.542, 0.631),
    'two-ranks': (1.528, 0.589),
    'small-full': (1.566, 0.513),
    'tape-organ': (1.361, 0.556),
    'spinning-organ': (1.335, 0.531),
    'reed-organ': (1.037, 0.490),
    'recorder-choir': (1.140, 0.550),
    'organ-strings': (1.118, 0.519),
    'organ-glass': (1.183, 0.575),
    'string-cloud': (1.066, 0.490),
    'organ-cloud': (1.392, 0.596),
    'breath-glass': (1.425, 0.525),
    'ep-cloud': (2.688, 0.661),
    'harp-dust': (0.969, 0.490),
    'bowed-metal': (1.506, 0.519),
    'felt-cloud': (2.454, 0.603),
    'horn-cloud': (1.418, 0.543),
    'wave-strings': (1.116, 0.412),
    'brass-organ': (1.225, 0.432),
    'on-tape': (1.447, 0.582),
    'fm-punch': (1.955, 0.531),
    'fold-growl': (2.840, 0.513),
    'picked-string': (1.818, 0.575),
    'reese': (2.823, 0.646),
    'solid-fm': (1.921, 0.550),
    'sequence-bass': (1.380, 0.562),
    'fm-slap': (2.755, 0.610),
    'fm-keys': (1.268, 0.543),
    'poly-keys': (1.560, 0.543),
    'super-pluck': (1.093, 0.417),
    'glass-pluck': (0.856, 0.422),
    'fm-epiano': (1.470, 0.507),
    'fm-brass': (1.755, 0.525),
    'home-organ': (1.818, 0.501),
    'tone-organ': (1.159, 0.479),
    'haze-pad': (1.044, 0.550),
    'super-pad': (1.306, 0.468),
    'wave-pad': (1.000, 0.531),
    'vintage-strings': (1.231, 0.513),
    'big-brass': (0.999, 0.447),
    'ensemble-strings': (1.219, 0.543),
    'fm-glass': (1.214, 0.550),
    'strum-plate': (1.089, 0.417),
    'strum-plate-tape': (1.127, 0.380),
    'chords-strum': (1.674, 0.543),
    'glide-lead': (2.929, 0.363),
    'soft-lead': (2.856, 0.376),
}      # id: (level, out), filled in below


def sounds(out):
    """Writes each sound's instrument.txt, and the list the app shows."""
    ours = [('piano', 'Pianos', 'Piano', 'Concert grand', 36), ('bass', 'Basses', 'Bass', 'Electric bass guitar', 24), ('pad', 'Pads', 'Pad', 'Soft synth pad', 36)]
    for (id, group, name, about, low, samples, attack, release, finish, space, steep) in TABLE:
        level, gain = LEVELS.get(id, (1.0, 1.0))
        os.makedirs(os.path.join(out, id), exist_ok=True)
        lines = [f'name {name}', f'release {release}'] + ([f'attack {attack}'] if attack else []) + [f'finish level {level} out {gain} {finish}']
        lines += (['steep'] if steep else []) + [f'space {space}', f'samples samples/{samples}']
        open(os.path.join(out, id, 'instrument.txt'), 'w').write('\n'.join(lines) + '\n')
        ours.append((id, group, name, about, low))
    amps = {l.split()[0]: ' ' + l.split(' ', 1)[1].strip() for l in open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'synth_amps.txt'))}
    for id, v in synth_sounds.V.items():
        if 'name' not in v:
            continue
        level, gain = LEVELS.get(id, (1.0, 1.0))
        os.makedirs(os.path.join(out, id), exist_ok=True)
        lines = [f"name {v['name']}", f"release {v['release'] / 0.35:.2f}"] + ([f"line {v['line']}"] if v['line'] is not None else [])
        lines += [f"finish level {level} out {gain} {v['finish'][0]}{amps.get(id, '')}", f"space {v['space']}", f'samples samples/{id}']
        lines += [f'strum samples/{synth_sounds.STRUM[id]}'] if id in synth_sounds.STRUM else []
        open(os.path.join(out, id, 'instrument.txt'), 'w').write('\n'.join(lines) + '\n')
        ours.append((id, v['group'], v['name'], v['about'], v['low']))
    order = ['Pianos', 'Electric keys', 'Organs', 'Pads', 'Strings, horns and harp', 'Mallets and bells', 'Basses', 'Winds', 'Synth basses', 'Synth keys and plucks', 'Synth pads', 'Strum plates', 'Leads']
    ours.sort(key=lambda r: order.index(r[1]))
    open(os.path.join(out, 'sounds.txt'), 'w').write('# id | group | name | what it is | the C its keyboard starts on. Written by tools/instruments/build_sampled.py\n'
                                                     + ''.join(' | '.join(map(str, r)) + '\n' for r in ours))


def start(root):
    global ROOT
    ROOT = root


if __name__ == '__main__':
    sounds(sys.argv[2])
    if sys.argv[3:] == ['sounds']:
        sys.exit()
    ids = sys.argv[3:] or list(SETS)
    with ProcessPoolExecutor(4, initializer=start, initargs=(sys.argv[1],)) as pool:
        jobs = [(i, pool.submit(build, i, sys.argv[2])) for i in ids]
        for i, j in jobs:
            print(j.result(), flush=True)
