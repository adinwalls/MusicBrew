#!/usr/bin/env python3
"""Generate a drum groove from real bars of one Groove MIDI Dataset drummer.

    python3 groove.py <groove-dir> --drummer drummer1 --style rock \
        --loud 0.8 --complex 0.3 --bars 8 --bpm 110 --out groove.mid

--loud and --complex are 0..1 positions on that drummer's own range for
that style (0 = their softest / simplest bars, 1 = their loudest / busiest).
"""
import argparse, csv, os, random, collections
import numpy as np
import mido
from analyze_gmd import load_hits, bar_features

PHRASE = 4  # bars taken together from one performance, to keep it musical


def rank01(x):
    x = np.asarray(x, float)
    return x.argsort().argsort() / max(1, len(x) - 1)


def load_bars(root, drummer, style):
    """All 4/4 groove bars for one drummer and style, with their hits."""
    bars = []
    with open(os.path.join(root, 'info.csv')) as fh:
        for r in csv.DictReader(fh):
            if (r['drummer'] != drummer or r['style'].split('/')[0] != style
                    or r['beat_type'] != 'beat' or r['time_signature'] != '4-4'):
                continue
            hits = load_hits(os.path.join(root, r['midi_filename']))
            by_bar = collections.defaultdict(list)
            for pos, note, vel in hits:
                by_bar[int((pos + 0.125) // 4)].append((pos, note, vel))
            for f in bar_features(hits, 4, float(r['bpm'])):
                if f['hits'] < 4:
                    continue          # count-ins and near-empty bars
                f['file'], f['bpm'] = r['midi_filename'], float(r['bpm'])
                f['raw'] = [(p - f['bar'] * 4, n, v) for p, n, v in by_bar[f['bar']]]
                bars.append(f)
    if not bars:
        raise SystemExit(f'no 4/4 groove bars for {drummer} / {style}')
    # The two slider axes, each ranked within this drummer and style.
    z = lambda k: (lambda a: (a - a.mean()) / (a.std() or 1))(np.array([b[k] for b in bars]))
    for b, l, c in zip(bars, rank01([b['vel_mean'] for b in bars]),
                       rank01(z('density') + z('slots_16th') + z('syncopation'))):
        b['loud'], b['complex'] = float(l), float(c)
    return bars


def pick(bars, loud, cx, n_bars, bpm, seed):
    """Choose phrases of consecutive real bars closest to the target point."""
    rng = random.Random(seed)
    by_file = collections.defaultdict(dict)
    for b in bars:
        by_file[b['file']][b['bar']] = b
    cands = []
    for f, d in by_file.items():
        for start in d:
            run = [d.get(start + i) for i in range(PHRASE)]
            if None in run:
                continue
            dist = np.mean([np.hypot(b['loud'] - loud, b['complex'] - cx) for b in run])
            tempo_pen = 0.15 * abs(np.log2(run[0]['bpm'] / bpm))   # prefer similar tempo
            cands.append((dist + tempo_pen, f, start, run))
    if not cands:  # no 4-bar run exists: fall back to single bars
        cands = [(np.hypot(b['loud'] - loud, b['complex'] - cx), b['file'], b['bar'], [b])
                 for b in bars]
    cands.sort(key=lambda c: c[0])
    out, used = [], set()
    pool = cands[:max(3, len(cands) // 20)]
    while len(out) < n_bars:
        fresh = [c for c in pool if (c[1], c[2]) not in used] or pool
        c = rng.choice(fresh[:6])
        used.add((c[1], c[2]))
        out.extend(c[3])
    return out[:n_bars]


def to_events(sel):
    """[(beat_position, note, velocity)] for the chosen bars, back to back."""
    ev = []
    for i, b in enumerate(sel):
        ev += [(i * 4 + rel, n, v) for rel, n, v in b['raw']]
    ev = [(max(0.0, p), n, v) for p, n, v in ev]
    return sorted(ev)


def write_midi(events, bpm, path, tpb=480):
    mid = mido.MidiFile(ticks_per_beat=tpb)
    tr = mido.MidiTrack(); mid.tracks.append(tr)
    tr.append(mido.MetaMessage('set_tempo', tempo=mido.bpm2tempo(bpm)))
    msgs = []
    for p, n, v in events:
        t = int(round(p * tpb))
        msgs.append((t, mido.Message('note_on', channel=9, note=n, velocity=int(v))))
        msgs.append((t + tpb // 8, mido.Message('note_off', channel=9, note=n, velocity=0)))
    last = 0
    for t, m in sorted(msgs, key=lambda x: x[0]):
        m.time = t - last; last = t; tr.append(m)
    mid.save(path)


def generate(root, drummer, style, loud, cx, n_bars=8, bpm=None, seed=1):
    bars = load_bars(root, drummer, style)
    bpm = bpm or float(np.median([b['bpm'] for b in bars]))
    sel = pick(bars, loud, cx, n_bars, bpm, seed)
    return to_events(sel), bpm, sel, len(bars)


if __name__ == '__main__':
    ap = argparse.ArgumentParser()
    ap.add_argument('root'); ap.add_argument('--drummer', default='drummer1')
    ap.add_argument('--style', default='rock')
    ap.add_argument('--loud', type=float, default=0.5)
    ap.add_argument('--complex', type=float, default=0.5, dest='cx')
    ap.add_argument('--bars', type=int, default=8); ap.add_argument('--bpm', type=float)
    ap.add_argument('--seed', type=int, default=1); ap.add_argument('--out', default='groove.mid')
    a = ap.parse_args()
    ev, bpm, sel, n = generate(a.root, a.drummer, a.style, a.loud, a.cx, a.bars, a.bpm, a.seed)
    write_midi(ev, bpm, a.out)
    print(f'{a.out}: {len(ev)} hits, {a.bars} bars at {bpm:g} bpm, from {n} source bars; '
          f'got loud {np.mean([b["loud"] for b in sel]):.2f}, complex {np.mean([b["complex"] for b in sel]):.2f}')
