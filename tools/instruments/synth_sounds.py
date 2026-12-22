"""The synths chosen by audition (2026-12-22), for build_sampled.py. Each note is a synth note with a real instrument from
the app layered under it; what moves (phaser, amp, tape, ensemble, tremolo, compressor) is done live by Finish.hpp.

They read `synth2/<id>_<note>_<layer>.f32` in the sources folder, written by the program of tools/auditions/synth_notes.cpp
(NOTES=1 OUT=synth2), and `lay2/`, written by `synth_sounds.py <sources> <resources/instruments> <level_sampled program>`."""
import os, subprocess, sys
from concurrent.futures import ProcessPoolExecutor
import numpy as np
SR = 48000

# id: name, group, words, the C its keyboard starts on, one note at a time (glide in seconds) or None,
#     patch, [(sound under it, how much, transposed)], wooden body, breath, seconds a note is made for, layers, lowest, highest, held,
#     time constant of the release, live finish, space
V = {}
def sound(id, group, name, about, low, line, patch, under, body, breath, seconds, layers, lo, hi, held, release, finish, space):
    V[id] = dict(group=group, name=name, about=about, low=low, line=line, patch=patch, under=under, body=body, breath=breath, seconds=seconds,
                 layers=layers, lo=lo, hi=hi, held=held, release=release, finish=finish, space=space)

B, K, P, S, L = 'Synth basses', 'Synth keys and plucks', 'Synth pads', 'Strum plates', 'Leads'
def amp(mix, drive=4, top=4500, low=95): return dict(mix=mix, drive=drive, top=top, low=low)

sound('fm-punch', B, 'FM punch', 'Double bass pluck, small amp', 24, 0, 'b2', [('upright-bass', .4, 0)], 0, 0, 5, 2, 24, 60, 1, .07, ('lowcut 32 drive 0.1 low 1.7 high 2 comp 0.8 tape 0.3 warm 0.3', amp(.35)), '0 8 0 0')
sound('fold-growl', B, 'Fold growl', 'Slow phaser into an amp', 24, .03, 'b4', [], 0, 0, 5, 2, 24, 60, 1, .08, ('lowcut 32 drive 0.1 low 1 high 1 comp 0.85 phaser 0.8 phaserHz 0.18 phaserLow 300 phaserHigh 2600', amp(.5)), '0 9 0 0')
sound('picked-string', B, 'Picked string', 'Double bass, wooden body, amp', 24, 0, 'b5', [('upright-bass', .55, 0)], .3, 0, 5, 2, 24, 60, 1, .10, ('lowcut 36 drive 0.1 low 1.5 high 2 comp 0.9', amp(.35)), '1 9 0 0')
sound('reese', B, 'Reese', 'Detuned, slow phaser, wide on top', 24, .05, 'b6', [], 0, 0, 6, 1, 24, 60, 1, .12, ('lowcut 30 drive 0.1 low 1 high 1 comp 0.8 dark 1100 opens 3.5 opensHz 0.11 phaser 0.7 phaserHz 0.09 phaserLow 200 phaserHigh 1800 wide 1.7', amp(.4)), '0 9 0 0')
sound('solid-fm', B, 'Solid FM', 'Double bass pluck, amp, tape', 24, 0, 'b7', [('upright-bass', .4, 0)], 0, 0, 5, 2, 24, 60, 0, .07, ('lowcut 32 drive 0.1 low 1.8 high 2 comp 0.9 tape 0.5 warm 0.5', amp(.4)), '0 8 0 0')
sound('sequence-bass', B, 'Sequence bass', 'Made for the arpeggiator', 24, 0, 'b8', [], 0, 0, 4, 2, 24, 60, 1, .05, ('lowcut 34 drive 0.1 low 0.7 high 2 comp 0.8 dark 900 opens 6 opensHz 0.06 tape 0.4 warm 0.4', amp(.3)), '0 9 2 16')
sound('fm-slap', B, 'FM slap bass', 'Double bass pluck, wooden body', 24, 0, 'y6', [('upright-bass', .35, 0)], .22, 0, 5, 2, 24, 60, 1, .06, ('lowcut 36 drive 0.1 low 1 high 0 comp 0.9', amp(.2)), '1 9 0 0')
sound('fm-keys', K, 'FM keys', 'Electric piano, phaser, tape', 36, None, 'k1', [('epiano', .75, 0)], 0, 0, 6, 2, 36, 96, 0, .30, ('lowcut 50 drive 0.1 low 2 high 2 comp 0.65 phaser 0.55 phaserHz 0.22 phaserLow 300 phaserHigh 2400 spin 0.18 spinHz 0.8 spinDepth 33 tape 0.35 warm 0.35 wide 0.5', None), '7 20 0 0')
sound('poly-keys', K, 'Poly keys', 'Felt piano, ensemble, tape', 36, None, 'k3', [('felt', .6, 0)], 0, 0, 6, 2, 36, 96, 1, .25, ('lowcut 60 drive 0.1 low 2.2 high 2 comp 0.75 ensemble 0.5 tape 0.55 warm 0.55', None), '13 20 0 0')
sound('super-pluck', K, 'Super pluck', 'A harp on every note; try the arpeggiator', 48, None, 'k4', [('harp', .7, 0)], .2, 0, 3, 2, 36, 96, 0, .18, ('lowcut 90 drive 0.05 low 1 high 2 comp 0.55', None), '6 22 3 24')
sound('glass-pluck', K, 'Glass pluck', 'Thumb piano and a glass haze', 48, None, 'k5', [('kalimba', .6, 0), ('wine-glasses', .3, -12)], 0, 0, 3, 2, 36, 96, 0, .25, ('lowcut 90 drive 0.05 low 1.2 high 2 comp 0.55 tape 0.2 warm 0.2', None), '13 26 3 26')
sound('fm-epiano', K, 'FM electric piano', 'Real tines under it, tremolo', 36, None, 'y4', [('epiano', .75, 0)], 0, 0, 6, 2, 36, 96, 0, .16, ('lowcut 50 drive 0.1 low 1.5 high 2 comp 0.8 phaser 0.5 phaserHz 0.2 phaserLow 350 phaserHigh 2600 spin 0.16 spinHz 4.4 spinDepth 5 tremolo 0.16 tremoloHz 4.2', amp(.18)), '7 22 0 0')
sound('fm-brass', K, 'FM brass', 'Real horns inside', 36, None, 'y7', [('horns', .7, 0)], 0, .05, 5, 2, 36, 96, 1, .14, ('lowcut 70 drive 0.15 low 2 high 2 comp 0.75 chorus 0.2 chorusHz 0.4 tape 0.4 warm 0.4', None), '4 24 0 0')
sound('home-organ', K, 'Home keyboard organ', 'Pipes, through its own little speaker', 36, None, 'y9', [('chapel-organ', .7, 0)], 0, 0, 5, 1, 36, 96, 1, .07, ('lowcut 60 drive 0.1 low 2.7 high 1 comp 0.8 spin 0.2 spinHz 0.8 spinDepth 33 tape 0.9 warm 0.5 wide 0.6', amp(.35, 3, 5200)), '1 20 0 0')
sound('tone-organ', K, 'Tone organ', 'Pipes, slowly turning speaker', 36, None, 'p2', [('chapel-organ', .8, 0)], 0, 0, 6, 1, 36, 96, 1, .25, ('lowcut 45 drive 0.15 low 1.5 high 1 comp 0.75 spin 0.24 spinHz 0.75 spinDepth 41 wide 0.65', amp(.25)), '13 26 0 0')
sound('haze-pad', P, 'Haze pad', 'Soft piano, violas and air', 36, None, 'p3', [('felt-cloud', .8, 0)], 0, .08, 8, 1, 36, 92, 1, 1.2, ('lowcut 45 drive 0.1 low 2.3 high 2 chorus 0.2 chorusHz 0.3 comp 0.65 dark 2200 opens 3 opensHz 0.08 tape 0.7 warm 0.7 wide 1.05', None), '21 36 0 0')
sound('super-pad', P, 'Super pad', 'Violins and cellos inside', 36, None, 'p4', [('string-cloud', .8, 0)], 0, 0, 8, 1, 36, 92, 1, .8, ('lowcut 50 drive 0.1 low 1.5 high 2 comp 0.7 dark 2600 opens 3 opensHz 0.07 phaser 0.5 phaserHz 0.07 phaserLow 300 phaserHigh 3500 wide 1.3', None), '14 34 0 0')
sound('wave-pad', P, 'Wave pad', 'Bowed metal and air', 36, None, 'n3', [('bowed-metal', .7, 0)], 0, .06, 8, 1, 36, 92, 1, 1.3, ('lowcut 45 drive 0.1 low 2 high 2 comp 0.65 dark 2400 opens 3 opensHz 0.07 ensemble 0.45 tape 0.6 warm 0.4 wide 1.3', None), '14 36 0 0')
sound('vintage-strings', P, 'Vintage strings', 'Real strings inside, tape', 36, None, 'n5', [('strings', .5, 0), ('string-cloud', .5, 0)], 0, 0, 8, 1, 36, 92, 1, .8, ('lowcut 60 drive 0.15 low 2 high 2 comp 0.65 dark 3500 opens 2.5 ensemble 0.45 tape 0.7 warm 0.55 wide 1.2', None), '13 32 0 0')
sound('big-brass', P, 'Big brass pad', 'Slow analog brass, horns inside', 36, None, 'y1', [('horn-cloud', .8, 0)], 0, 0, 8, 1, 36, 92, 1, 1.1, ('lowcut 40 drive 0.1 low 2 high 2 comp 0.65 dark 2200 opens 3.2 opensHz 0.07 tape 0.55 warm 0.4 wide 1.25', None), '14 34 0 0')
sound('ensemble-strings', P, 'Ensemble strings', 'Real strings, slow phaser, tape', 36, None, 'y3', [('strings', .75, 0)], 0, 0, 8, 1, 36, 92, 1, .9, ('lowcut 60 drive 0.1 low 2 high 1 comp 0.75 phaser 0.6 phaserHz 0.12 phaserLow 250 phaserHigh 3000 ensemble 0.55 tape 0.55 warm 0.45', None), '13 30 0 0')
sound('fm-glass', P, 'FM glass pad', 'Flute, violas and wine glasses', 36, None, 'y8', [('breath-glass', .8, 0)], 0, .05, 8, 1, 36, 92, 1, 1.2, ('lowcut 55 drive 0.1 low 2 high 1 chorus 0.2 chorusHz 0.3 comp 0.65 dark 3000 opens 3 opensHz 0.08 wide 1.01', None), '14 36 0 0')
sound('strum-plate', S, 'Strum plate, classic', 'Slide along the keys, or use Strum', 48, None, 'q1', [], 0, 0, 5, 2, 48, 99, 0, .9, ('lowcut 120 comp 0.3', None), '7 22 0 0')
sound('strum-plate-tape', S, 'Strum plate, worn tape', 'Slide along the keys, or use Strum', 48, None, 'q3', [], 0, 0, 5, 2, 48, 99, 0, 1.0, ('lowcut 110 comp 0.4 tape 0.8 warm 0.5', None), '1 18 3 18')
sound('chords-strum', S, 'Chords and strum', 'Hold a chord: the strum plays itself', 48, None, 'c1', [('chapel-organ', .8, 0)], 0, 0, 5, 1, 36, 84, 1, .12, ('lowcut 90 drive 0.05 low 1.8 high 2 chorus 0.2 comp 0.6 tape 0.45 warm 0.35', None), '13 26 0 0')
sound('glide-lead', L, 'Glide lead', 'Small amp, tape and air', 48, .06, 'l1', [], 0, .05, 6, 2, 48, 96, 1, .18, ('lowcut 100 drive 0.1 low 1 high 2 chorus 0.2 chorusHz 0.4 comp 0.8 tape 0.35 warm 0.35', amp(.5, 5)), '7 22 3 22')
sound('soft-lead', L, 'Soft lead', 'Round and singing', 48, .07, 'l2', [], 0, 0, 6, 2, 48, 96, 1, .25, ('lowcut 120 comp 0.5', None), '13 26 4 20')
V['harp-strum'] = dict(patch='q1', under=[('harp', .6, 0)], body=0, breath=0, seconds=4, layers=2, lo=57, hi=93, held=0)      # the strum of Chords and strum; not a sound by itself
TILT = {'fm-keys': 7, 'fm-epiano': 3, 'haze-pad': 4, 'super-pad': -4, 'fm-glass': -2}      # dB on the lowest notes, as the synth itself plays them; gone by A3
STRUM = {'chords-strum': 'harp-strum'}

def spaced(v): return 4 if v['seconds'] >= 8 else 3
def slots(v): return list(range(v['lo'], v['hi'] + 1, spaced(v)))

def load(p): return np.nan_to_num(np.fromfile(p, '<f4').reshape(-1, 2).astype(float))
def even(x, start=0.0, span=2.5):
    y = x[int(start * SR):int((start + span) * SR)]
    return x * 0.1 / (np.sqrt((y ** 2).mean()) + 1e-9)
def filtered(x, H):
    n = len(x) + SR // 2
    return np.fft.irfft(np.fft.rfft(x, n, axis=0) * H(np.fft.rfftfreq(n, 1 / SR))[:, None], n, axis=0)[:len(x)]

def body(o, mix, seed=5, lo=140, hi=3800):      # a wooden box round it: short ringing resonances, a little different left and right
    g = np.random.default_rng(seed); n = int(.16 * SR); t = np.arange(n) / SR; h = np.zeros((n, 2))
    for _ in range(22):
        f = lo * (hi / lo) ** g.random(); d = .008 + .035 * (lo / f) ** .5
        for s in (0, 1): h[:, s] += np.sin(2 * np.pi * f * (1 + .004 * s) * t + g.uniform(0, 6)) * np.exp(-t / d) * g.uniform(.3, 1)
    m = len(o) + n
    y = np.fft.irfft(np.fft.rfft(o, m, axis=0) * np.fft.rfft(h, m, axis=0), m, axis=0)[:len(o)]
    return even(o) + mix * even(y)

def breath(o, a, seed):                          # air that follows the note
    n = filtered(np.random.default_rng(seed).standard_normal(o.shape), lambda q: 1 / np.sqrt(1 + (900 / np.maximum(q, 1e-3)) ** 2) / np.sqrt(1 + (q / 6000) ** 2))
    e = np.sqrt(filtered((o ** 2).mean(1)[:, None] * np.ones(2), lambda q: 1 / np.sqrt(1 + (q / 12) ** 2)).clip(0))
    return o + a * even(n * e)

def maker(root, id):
    v = V[id]
    def f(n, vel, seconds):
        k = 1 if v['layers'] == 2 and vel > .7 else 0
        start = .5 if v['seconds'] >= 8 else 0.0
        x = even(load(f"{root}/synth2/{v['patch']}_{n}_{k}.f32")[:int(v['seconds'] * SR)], start)
        for (under, much, _) in v['under']:
            a = load(f'{root}/lay2/{id}_{under}_{k}.f32')
            slot = v['seconds'] + 1.5; i = slots(v).index(n)
            y = a[int(round(i * slot * SR)):][:len(x)]
            x = x + much * even(np.pad(y, ((0, len(x) - len(y)), (0, 0))), start)
        if v['body']: x = body(x, v['body'])
        if v['breath']: x = breath(x, v['breath'], n)
        return x * 10 ** (TILT.get(id, 0) * np.clip((57 - n) / 9, 0, 1) / 20)
    return f

def layer(job):      # one real instrument, playing every note a sound needs, one after the other
    root, inst, program, id, under, shift, k, vel = job
    v = V[id]; slot = v['seconds'] + 1.5; total = slot * len(slots(v)); beat = total / 16
    notes = f'{root}/lay2/{id}_{under}_{k}.txt'
    with open(notes, 'w') as t:
        for i, n in enumerate(slots(v)): t.write(f"{i * slot / beat:.9f} {v['seconds'] / beat:.9f} {n + shift} {vel}\n")
    subprocess.run([program, inst, under, notes, f'{60 / beat:.9f}', notes[:-3] + 'f32'], check=True, stdout=subprocess.DEVNULL)

# How the amp's knobs come out for a signal as loud as Finish makes it (0.2), so its share is what it was in the audition.
def amp_words(root, id):
    a = V[id]['finish'][1]
    if not a: return ''
    f = maker(root, id); s = slots(V[id])
    x = np.concatenate([f(n, .5, 0)[:int(1.5 * SR)] for n in s[2:min(len(s), 9):2]]); x = x * .1 / np.sqrt((x ** 2).mean())
    q = lambda f: 1 / np.sqrt(1 + (a['low'] / np.maximum(f, 1e-3)) ** 4)
    m = filtered(x, q); drive = a['drive'] * 2.5 * .1 / np.sqrt((m ** 2).mean())
    y = np.tanh(m * drive + .15) - np.tanh(.15)
    y = filtered(y, lambda f: (1 + .9 * np.exp(-((f - 130) / 60) ** 2) + np.exp(-((f - 2400) / 900) ** 2)) / np.sqrt(1 + (f / a['top']) ** 8))
    return f" amp {a['mix']} ampDrive {drive / 2:.3f} ampLevel {2 * a['mix'] * .1 / np.sqrt((y ** 2).mean()):.4f} ampTop {a['top']} ampLow {a['low']}"

if __name__ == '__main__':
    root, inst, program = sys.argv[1:4]
    os.makedirs(f'{root}/lay2', exist_ok=True)
    jobs = [(root, inst, program, id, u, sh, k, (.75,) [0] if v['layers'] == 1 else (.5, .95)[k]) for id, v in V.items() for (u, _, sh) in v['under'] for k in range(v['layers'])]
    with ProcessPoolExecutor(4) as p:
        list(p.map(layer, jobs))
        ids = [i for i in V if i in V and 'finish' in V[i] and V[i]['finish'][1]]
        words = list(p.map(amp_words, [root] * len(ids), ids))
    here = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'synth_amps.txt')
    open(here, 'w').write(''.join(f'{i}{w}\n' for i, w in zip(ids, words)))
    print(open(here).read())
