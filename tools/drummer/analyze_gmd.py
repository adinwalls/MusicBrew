#!/usr/bin/env python3
"""Extract per-bar drumming features and per-drummer intensity profiles
from the Groove MIDI Dataset (Google Magenta, CC BY 4.0).

Usage: python3 analyze_gmd.py <path-to-groove-dir> <out-dir>

Outputs:
  bars.csv       one row per bar (the raw data points)
  profiles.json  drummer x style x intensity-level summaries
"""
import csv, json, sys, os, collections
import numpy as np
import mido

# Roland TD-11 note map used by the dataset.
PIECE = {36: 'kick', 38: 'snare', 40: 'snare', 37: 'sidestick',
         48: 'tom', 50: 'tom', 45: 'tom', 47: 'tom', 43: 'tom', 58: 'tom',
         46: 'hat_open', 26: 'hat_open', 42: 'hat_closed', 22: 'hat_closed',
         44: 'hat_pedal', 49: 'crash', 55: 'crash', 57: 'crash', 52: 'crash',
         51: 'ride', 59: 'ride', 53: 'ride_bell'}
PIECES = ['kick', 'snare', 'sidestick', 'tom', 'hat_closed', 'hat_open',
          'hat_pedal', 'crash', 'ride', 'ride_bell']
GHOST_VEL = 45      # snare hits below this count as ghost notes
ACCENT_VEL = 100
LEVELS = 5          # intensity levels per drummer


def load_hits(path):
    """Return (ticks_per_beat, [(beat_position, pitch, velocity)])."""
    mid = mido.MidiFile(path)
    hits, t = [], 0
    for msg in mido.merge_tracks(mid.tracks):
        t += msg.time
        if msg.type == 'note_on' and msg.velocity > 0 and msg.note in PIECE:
            hits.append((t / mid.ticks_per_beat, msg.note, msg.velocity))
    return hits


def bar_features(hits, beats_per_bar, bpm):
    """Group hits into bars and compute features for each bar."""
    bars = collections.defaultdict(list)
    for pos, note, vel in hits:
        # A hit slightly ahead of the downbeat belongs to the next bar.
        bars[int((pos + 0.125) // beats_per_bar)].append((pos, note, vel))
    ms_per_16th = 60000.0 / bpm / 4
    out = []
    for idx in sorted(bars):
        hs = bars[idx]
        f = {'bar': idx, 'hits': len(hs)}
        vels = np.array([v for _, _, v in hs], float)
        f['density'] = len(hs) / beats_per_bar                 # hits per beat
        f['vel_mean'] = vels.mean()
        f['vel_std'] = vels.std()
        f['energy'] = (vels / 127).sum() / beats_per_bar       # loudness x density
        f['accent_ratio'] = float((vels >= ACCENT_VEL).mean())
        slots, offs = set(), []
        per = collections.defaultdict(list)
        sync = 0
        for pos, note, vel in hs:
            p = PIECE[note]
            rel = pos - idx * beats_per_bar                    # beats into bar
            grid = round(rel * 4)                              # nearest 16th
            off16 = rel * 4 - grid                             # in 16ths, signed
            slots.add(grid)
            offs.append(off16 * ms_per_16th)
            per[p].append((vel, off16 * ms_per_16th, grid))
            if p in ('kick', 'snare') and grid % 2 == 1:
                sync += 1                                      # on an "e" or "a"
        f['slots_16th'] = len(slots)
        f['syncopation'] = sync / beats_per_bar
        f['offset_ms_mean'] = float(np.mean(offs))            # + = behind the beat
        f['offset_ms_std'] = float(np.std(offs))
        for p in PIECES:
            v = per.get(p, [])
            f[p + '_n'] = len(v)
            f[p + '_vel'] = float(np.mean([x[0] for x in v])) if v else ''
            f[p + '_off_ms'] = float(np.mean([x[1] for x in v])) if v else ''
        sn = [x[0] for x in per.get('snare', [])]
        f['ghost_ratio'] = float(np.mean([v < GHOST_VEL for v in sn])) if sn else 0.0
        # Swing: how late the off-8th hi-hat/ride lands, in 16ths (0 = straight).
        off8 = [x[1] / ms_per_16th for p in ('hat_closed', 'ride')
                for x in per.get(p, []) if x[2] % 4 == 2]
        f['swing_16ths'] = float(np.mean(off8)) if off8 else ''
        out.append(f)
    return out


def main(root, outdir):
    os.makedirs(outdir, exist_ok=True)
    rows = []
    with open(os.path.join(root, 'info.csv')) as fh:
        for r in csv.DictReader(fh):
            num, den = (int(x) for x in r['time_signature'].split('-'))
            beats_per_bar = num * 4 / den
            bpm = float(r['bpm'])
            try:
                hits = load_hits(os.path.join(root, r['midi_filename']))
            except Exception as e:
                print('skip', r['midi_filename'], e, file=sys.stderr)
                continue
            for f in bar_features(hits, beats_per_bar, bpm):
                f.update(drummer=r['drummer'], style=r['style'].split('/')[0],
                         substyle=r['style'], bpm=bpm, beat_type=r['beat_type'],
                         time_signature=r['time_signature'], file=r['midi_filename'])
                rows.append(f)

    # Intensity: each bar's energy ranked within its own drummer (0..1),
    # so every drummer gets a full soft-to-loud scale of their own.
    by_d = collections.defaultdict(list)
    for i, r in enumerate(rows):
        if r['beat_type'] == 'beat':
            by_d[r['drummer']].append(i)
    for d, idxs in by_d.items():
        e = np.array([rows[i]['energy'] for i in idxs])
        rank = e.argsort().argsort() / max(1, len(e) - 1)
        for i, rk in zip(idxs, rank):
            rows[i]['intensity'] = float(rk)
            rows[i]['level'] = min(LEVELS - 1, int(rk * LEVELS)) + 1
    for r in rows:
        r.setdefault('intensity', ''); r.setdefault('level', '')

    lead = ['drummer', 'style', 'substyle', 'bpm', 'beat_type', 'time_signature',
            'file', 'bar', 'intensity', 'level']
    cols = lead + [k for k in rows[0] if k not in lead]
    with open(os.path.join(outdir, 'bars.csv'), 'w', newline='') as fh:
        w = csv.DictWriter(fh, fieldnames=cols)
        w.writeheader()
        for r in rows:
            w.writerow({k: (round(v, 3) if isinstance(v, float) else v) for k, v in r.items()})

    # Profiles: drummer -> style ("all" included) -> level -> feature summary.
    def summarise(rs):
        def m(k):
            v = [r[k] for r in rs if r[k] != '']
            return round(float(np.mean(v)), 3) if v else None
        s = {'bars': len(rs)}
        for k in ['density', 'vel_mean', 'vel_std', 'energy', 'accent_ratio',
                  'slots_16th', 'syncopation', 'ghost_ratio', 'offset_ms_mean',
                  'offset_ms_std', 'swing_16ths']:
            s[k] = m(k)
        s['pieces'] = {p: {'hits_per_bar': m(p + '_n'), 'vel': m(p + '_vel'),
                           'offset_ms': m(p + '_off_ms'),
                           'bars_used': round(float(np.mean([r[p + '_n'] > 0 for r in rs])), 3)}
                       for p in PIECES}
        return s

    groups = collections.defaultdict(list)
    for r in rows:
        if r['level'] == '':
            continue
        groups[(r['drummer'], 'all', r['level'])].append(r)
        groups[(r['drummer'], r['style'], r['level'])].append(r)
    prof = collections.defaultdict(lambda: collections.defaultdict(dict))
    for (d, st, lv), rs in sorted(groups.items()):
        if len(rs) >= 8:                      # too few bars is not a trend
            prof[d][st][str(lv)] = summarise(rs)
    meta = {'source': 'Groove MIDI Dataset v1.0.0, Google LLC, CC BY 4.0',
            'levels': LEVELS, 'ghost_vel_below': GHOST_VEL,
            'intensity': 'rank of bar energy (sum of velocity/127 per beat) within each drummer',
            'bars_total': len(rows), 'hits_total': int(sum(r['hits'] for r in rows))}
    with open(os.path.join(outdir, 'profiles.json'), 'w') as fh:
        json.dump({'meta': meta, 'drummers': prof}, fh, indent=1)
    print(json.dumps(meta, indent=1))


if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2])
