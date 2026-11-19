#!/usr/bin/env python3
"""Writes a groove as a MusicBrew drum pattern (text: one hit per line) for the app's demo and tests.

    python3 export_pattern.py <groove-dir> out.txt --drummer drummer1 --style rock --loud 0.7 --complex 0.6
The pattern is 8 bars: four plain, then four ending in a fill.
"""
import argparse
from groove import generate
from render import ROLE

ap = argparse.ArgumentParser()
ap.add_argument('root'); ap.add_argument('out')
ap.add_argument('--drummer', default='drummer1'); ap.add_argument('--style', default='rock')
ap.add_argument('--loud', type=float, default=0.7); ap.add_argument('--complex', type=float, default=0.6, dest='cx')
ap.add_argument('--bpm', type=float)
a = ap.parse_args()
plain, bpm, _, _ = generate(a.root, a.drummer, a.style, a.loud, a.cx, 4, a.bpm, 1, fills=False)
fill, _, _, _ = generate(a.root, a.drummer, a.style, a.loud, a.cx, 4, a.bpm, 1, fills=True)
hits = [(p, n, v) for p, n, v in plain if p < 16] + [(p + 16, n, v) for p, n, v in fill if p < 16]
with open(a.out, 'w') as f:
    f.write(f'# {a.drummer} {a.style}, loudness {a.loud:g}, complexity {a.cx:g}. Groove MIDI Dataset (CC BY 4.0).\n')
    f.write(f'tempo {bpm:g}\nbeats 32\n')
    for p, n, v in sorted(hits):
        role = ROLE.get(n)
        if role is None:
            continue
        if role == 'hat_closed' and v >= 108:
            role = 'hat_hard'
        f.write(f'{max(0.0, p):.4f} {role} {v / 127:.3f}\n')
print(a.out, len(hits), 'hits at', bpm, 'bpm')
