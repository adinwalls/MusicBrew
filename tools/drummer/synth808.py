"""808-style analog drum voices, synthesised from scratch (no samples).

Classic recipe: sine kick with a pitch drop, two-tone snare with noise,
six detuned square waves through a high-pass for the metallic hats and
cymbals, burst-noise clap, pitched toms, two-square cowbell. Because the
sounds are generated, MusicBrew owns them outright.

voice(role, velocity) -> stereo float32 array at 48 kHz.
"""
import numpy as np

SR = 48000
METAL = (205.3, 304.4, 369.6, 522.7, 540.0, 800.0)   # the six hat oscillators
_rng = np.random.default_rng(808)


def _t(dur):
    return np.arange(int(dur * SR)) / SR


def _band(x, lo=None, hi=None):
    """Smooth-edged FFT filter (keeps the file numpy-only)."""
    X = np.fft.rfft(x)
    f = np.fft.rfftfreq(len(x), 1 / SR)
    g = np.ones_like(f)
    if lo:
        g *= 1 / (1 + (lo / np.maximum(f, 1)) ** 6)
    if hi:
        g *= 1 / (1 + (f / hi) ** 6)
    return np.fft.irfft(X * g, len(x))


def _metal(dur):
    t = _t(dur)
    return sum(np.sign(np.sin(2 * np.pi * f * t + i)) for i, f in enumerate(METAL)) / len(METAL)


def kick(a):
    t = _t(0.35 + 0.55 * a)                       # harder hits ring longer
    f = 48 + 130 * np.exp(-t / 0.018)             # fast pitch drop into the sub
    body = np.sin(2 * np.pi * np.cumsum(f) / SR) * np.exp(-t / (0.12 + 0.22 * a))
    click = _band(_rng.standard_normal(len(t)), lo=1500) * np.exp(-t / 0.003) * 0.25 * a
    return np.tanh((body + click) * (1.0 + 1.5 * a)) * 0.9


def snare(a):
    t = _t(0.3)
    tone = (np.sin(2 * np.pi * 180 * t) + 0.6 * np.sin(2 * np.pi * 330 * t)) * np.exp(-t / 0.06)
    noise = _band(_rng.standard_normal(len(t)), lo=1800, hi=9000 + 4000 * a) * np.exp(-t / (0.07 + 0.06 * a))
    return 0.55 * tone + 0.75 * noise


def clap(a):
    t = _t(0.45)
    env = sum(np.where(t >= d, np.exp(-(t - d) / 0.008), 0) for d in (0, 0.011, 0.022))
    env = env * 0.6 + np.where(t >= 0.033, np.exp(-(t - 0.033) / 0.09), 0)
    return _band(_rng.standard_normal(len(t)), lo=700, hi=3200) * env * 0.9


def hat(a, decay, lo=7000):
    dur = max(0.08, decay * 5)
    t = _t(dur)
    return _band(_metal(dur), lo=lo - 1500 * a) * np.exp(-t / decay) * 0.9


def cymbal(a, decay=0.9, lo=3500):
    t = _t(decay * 3.5)
    x = _band(_metal(len(t) / SR), lo=lo) * (0.7 * np.exp(-t / decay) + 0.3 * np.exp(-t / 0.08))
    return x * 0.8


def tom(a, f0):
    t = _t(0.5)
    f = f0 * (1 + 0.6 * np.exp(-t / 0.03))
    return np.sin(2 * np.pi * np.cumsum(f) / SR) * np.exp(-t / (0.14 + 0.1 * a)) * 0.85


def rim(a):
    t = _t(0.06)
    x = np.sin(2 * np.pi * 1700 * t) + 0.7 * np.sin(2 * np.pi * 455 * t)
    return x * np.exp(-t / 0.008) * 0.8


def cowbell(a):
    t = _t(0.5)
    x = np.sign(np.sin(2 * np.pi * 540 * t)) + np.sign(np.sin(2 * np.pi * 800 * t))
    return _band(x, lo=500, hi=4000) * (0.6 * np.exp(-t / 0.02) + 0.4 * np.exp(-t / 0.15)) * 0.5


VOICES = {
    'kick': kick, 'snare': snare, 'rimshot': lambda a: snare(a) + 0.8 * clap(a)[:int(0.3 * SR)],
    'sidestick': rim, 'clap': clap,
    'tom_hi': lambda a: tom(a, 165), 'tom_mid': lambda a: tom(a, 120), 'tom_lo': lambda a: tom(a, 82),
    'hat_closed': lambda a: hat(a, 0.035), 'hat_hard': lambda a: hat(a, 0.07),
    'hat_pedal': lambda a: hat(a, 0.02), 'hat_open': lambda a: hat(a, 0.32),
    'crash': lambda a: cymbal(a, 0.9), 'crash2': lambda a: cymbal(a, 0.6, 5000),
    'ride': lambda a: cymbal(a, 0.25, 6000) * 0.6, 'ride_bell': cowbell,
}
GAIN = {'kick': 1.0, 'snare': 0.7, 'rimshot': 0.65, 'clap': 1.2, 'hat_closed': 1.5, 'hat_hard': 1.5,
        'hat_pedal': 1.3, 'hat_open': 1.3, 'crash': 1.6, 'crash2': 1.6, 'ride': 2.0}


def voice(role, vel):
    a = vel / 127.0
    x = VOICES[role](a) * GAIN.get(role, 0.7) * a ** 1.6      # velocity sets level and tone
    x = x.astype(np.float32)
    n = min(len(x), int(0.004 * SR))
    x[-n:] *= np.linspace(1, 0, n, dtype=np.float32)           # no click at the tail
    return np.stack([x, x], axis=1)
