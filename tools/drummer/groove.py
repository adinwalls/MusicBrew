#!/usr/bin/env python3
"""Generate a drum groove from real bars of one Groove MIDI Dataset drummer.

    python3 groove.py <groove-dir> --drummer drummer1 --style rock \
        --loud 0.8 --complex 0.3 --bars 8 --bpm 110 --out groove.mid

One groove, graded: a rich 4-bar phrase of the drummer's real playing is the
base. --complex (0..1) thins it, dropping the hits this drummer is least
likely to play in their own simple bars. --loud (0..1) sets absolute
dynamics (soft taps to full hits) and swaps articulations (rimshots, crash).
Timing and accent shape stay the drummer's own.
"""
import argparse, csv, os, random, collections
import numpy as np
import mido
from analyze_gmd import load_hits, bar_features, PIECE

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


METRIC = {0: 1.0, 8: 0.9, 4: 0.8, 12: 0.8, 2: 0.5, 6: 0.5, 10: 0.5, 14: 0.5}
KEEPERS = ('hat_closed', 'ride')


def slot_prior(bars):
    """How often this drummer plays each (piece, 16th slot) in their simple bars."""
    simple = [b for b in bars if b['complex'] < 0.3] or bars
    c = collections.Counter()
    for b in simple:
        for key in {(PIECE[n], int(round(rel * 4)) % 16) for rel, n, v in b['raw']}:
            c[key] += 1
    return {k: v / len(simple) for k, v in c.items()}


def base_phrase(bars, bpm, seed):
    """A rich, standard groove: backbeat snare, kick, steady hat or ride."""
    by_file = collections.defaultdict(dict)
    for b in bars:
        by_file[b['file']][b['bar']] = b
    cands = []
    for f, d in by_file.items():
        for start in d:
            run = [d.get(start + i) for i in range(PHRASE)]
            if None in run:
                continue
            ok = 0
            for b in run:
                sl = collections.defaultdict(set); n = collections.Counter()
                for rel, note, v in b['raw']:
                    p = PIECE[note]; n[p] += 1
                    if v >= 45:
                        sl[p].add(int(round(rel * 4)) % 16)
                keeper = max(n[k] for k in KEEPERS)
                quarters = max(len(sl[k] & {0, 4, 8, 12}) for k in KEEPERS)
                if ({4, 12} <= sl['snare'] and len(sl['snare']) <= 4 and n['kick'] >= 2
                        and keeper >= 7 and quarters >= 3
                        and n['tom'] == 0 and n['crash'] <= 1):
                    ok += 1
            if ok < PHRASE:
                continue
            rich = np.mean([b['complex'] for b in run])
            cands.append((rich - 1.5 * abs(np.log2(run[0]['bpm'] / bpm)), f, start, run))
    if not cands:
        raise SystemExit('no standard backbeat groove found for this drummer and style')
    cands.sort(key=lambda c: -c[0])
    return random.Random(seed).choice(cands[:3])[3]


def thin(run, prior, cx):
    """Keep the most essential hits of each kit piece; cx=1 keeps everything.
    Hats and ride thin by subdivision (16ths go first, then 8ths); kick and
    snare lose the hits this drummer plays least in their simple bars."""
    frac = 0.3 + 0.7 * cx
    out = []
    for i, b in enumerate(run):
        groups = collections.defaultdict(list)
        for rel, note, v in b['raw']:
            p, slot = PIECE[note], int(round(rel * 4)) % 16
            g = 'keeper' if p in KEEPERS or p.startswith('hat') else p
            core = ((p == 'snare' and slot in (4, 12) and v >= 45)
                    or (p == 'kick' and slot == 0) or (g == 'keeper' and slot % 4 == 0))
            m = METRIC.get(slot, 0.25)
            if slot % 4 == 0:
                m = 1.0 if g == 'keeper' else m
            imp = (m + 0.1 * v / 127) if g == 'keeper' else (
                0.5 * m + 0.3 * v / 127 + prior.get((p, slot), 0.0))
            groups[g].append((3.0 if core else imp, rel, note, v))
        for g, scored in groups.items():
            scored.sort(key=lambda x: -x[0])
            n_core = sum(1 for x in scored if x[0] == 3.0)
            keep = max(n_core, int(round(len(scored) * frac)))
            if g in ('tom', 'crash', 'sidestick') and cx < 0.5:
                keep = n_core                      # decorations only when busy
            out += [(i * 4 + rel, note, v) for _, rel, note, v in scored[:keep]]
    return sorted((max(0.0, p), n, v) for p, n, v in out)


def dynamics(events, loud):
    """Absolute loudness: scale each piece so its accents land on a target,
    keeping the drummer's own accent-to-ghost shape."""
    target = 42 + 85 * loud                      # velocity of a full accent
    by = collections.defaultdict(list)
    for _, n, v in events:
        by[PIECE[n]].append(v)
    p90 = {p: np.percentile(v, 90) for p, v in by.items()}
    trim = {'hat_closed': 0.82, 'ride': 0.82, 'hat_pedal': 0.6}   # timekeepers sit under
    out = []
    for pos, n, v in events:
        p = PIECE[n]
        nv = int(np.clip(v / p90[p] * target * trim.get(p, 1.0), 6, 127))
        slot = int(round(pos * 4)) % 16
        if p == 'snare' and n == 38 and loud >= 0.75 and slot in (4, 12) and nv >= 100:
            n = 40                               # rimshot on the backbeat
        out.append((pos, n, nv))
    if loud >= 0.7:                              # crash into the phrase
        out = [(pos, n, v) for pos, n, v in out
               if not (pos < 0.12 and PIECE[n] in KEEPERS)]
        out.append((0.0, 49, int(min(127, target))))
    return sorted(out)


TOMS = {48, 50, 45, 47, 43, 58}


def find_fill(root, drummer, style, bpm):
    """The drummer's own fill bar for this style: the bar with the most tom
    hits in their recorded fills, preferring takes near the song tempo.
    Returns [(beat_in_bar, note, velocity)] or None."""
    best = None
    with open(os.path.join(root, 'info.csv')) as fh:
        for r in csv.DictReader(fh):
            if (r['drummer'] != drummer or r['style'].split('/')[0] != style
                    or r['beat_type'] != 'fill' or r['time_signature'] != '4-4'):
                continue
            hits = load_hits(os.path.join(root, r['midi_filename']))
            bars = collections.defaultdict(list)
            for pos, note, vel in hits:
                bars[int((pos + 0.125) // 4)].append((pos, note, vel))
            for b, hs in bars.items():
                toms = sum(1 for _, n, _ in hs if n in TOMS)
                if toms < 4:
                    continue
                score = toms - 6 * abs(np.log2(float(r['bpm']) / bpm))
                if best is None or score > best[0]:
                    best = (score, [(max(0.0, p - b * 4), n, v) for p, n, v in hs if p - b * 4 < 3.95])
    return best[1] if best else None


def with_fill(run_events, fill, cx, n_bars):
    """Replace the end of the last bar with the fill: none when simple,
    the last two beats at medium, the whole bar when busy."""
    if not fill or cx < 0.34:
        return run_events
    start = 2.0 if cx < 0.67 else 0.0
    last = (n_bars - 1) * 4
    keep = [(p, n, v) for p, n, v in run_events if not (p >= last + start)]
    return sorted(keep + [(last + p, n, v) for p, n, v in fill if p >= start])


def generate(root, drummer, style, loud, cx, n_bars=4, bpm=None, seed=1, fills=False):
    bars = load_bars(root, drummer, style)
    bpm = bpm or float(np.median([b['bpm'] for b in bars]))
    run = base_phrase(bars, bpm, seed)
    reps = [run[i % len(run)] for i in range(n_bars)]
    ev = thin(reps, slot_prior(bars), cx)
    if fills:
        ev = with_fill(ev, find_fill(root, drummer, style, bpm), cx, n_bars)
    ev = dynamics(ev, loud)
    return ev, bpm, reps, len(bars)


if __name__ == '__main__':
    ap = argparse.ArgumentParser()
    ap.add_argument('root'); ap.add_argument('--drummer', default='drummer1')
    ap.add_argument('--style', default='rock')
    ap.add_argument('--loud', type=float, default=0.5)
    ap.add_argument('--complex', type=float, default=0.5, dest='cx')
    ap.add_argument('--bars', type=int, default=4); ap.add_argument('--bpm', type=float)
    ap.add_argument('--seed', type=int, default=1); ap.add_argument('--out', default='groove.mid')
    a = ap.parse_args()
    ev, bpm, sel, n = generate(a.root, a.drummer, a.style, a.loud, a.cx, a.bars, a.bpm, a.seed)
    write_midi(ev, bpm, a.out)
    print(f'{a.out}: {len(ev)} hits, {a.bars} bars at {bpm:g} bpm; base phrase from '
          f'{sel[0]["file"]} ({sel[0]["bpm"]:g} bpm)')
