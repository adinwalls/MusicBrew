#!/usr/bin/env python3
"""List candidate base grooves ("moods") for auditioning, and render each.

    python3 candidates.py <groove-dir> <kit-dir|808> <style> <out-dir>

A candidate is 4 consecutive bars from one take with a kick, a backbeat and
some time-keeping, and no fill. One per take; up to three from long takes.
Writes <out-dir>/candidates.json and <out-dir>/audio/<id>.mp3, each clip
played as recorded, at its own tempo.
"""
import sys, os, json, csv, collections, subprocess
import numpy as np
from groove import load_bars, PHRASE
from analyze_gmd import PIECE
from render import render, save_wav

TIME = ('hat_closed', 'hat_open', 'hat_pedal', 'ride', 'ride_bell', 'tom')


def ok_bar(b):
    n = collections.Counter(); back = 0
    for rel, note, v in b['raw']:
        p = PIECE[note]; n[p] += 1
        if p in ('snare', 'sidestick') and v >= 45:
            back += 1
    return n['kick'] >= 2 and back >= 1 and sum(n[k] for k in TIME) >= 4 and n['crash'] <= 1


def find(root, style):
    drummers = sorted({r['drummer'] for r in csv.DictReader(open(os.path.join(root, 'info.csv')))},
                      key=lambda d: int(d[7:]))
    out = []
    for d in drummers:
        try:
            bars = load_bars(root, d, style)
        except SystemExit:
            continue
        by = collections.defaultdict(dict)
        for b in bars:
            by[b['file']][b['bar']] = b
        for ti, f in enumerate(sorted(by)):
            dd = by[f]
            starts = [i for i in sorted(dd)
                      if all(dd.get(i + k) and ok_bar(dd[i + k]) for k in range(PHRASE))]
            if not starts:
                continue
            want = 1 if len(dd) < 40 else 3
            picks = sorted({starts[int(q * (len(starts) - 1))] for q in np.linspace(0.15, 0.85, want)})
            picks = [p for i, p in enumerate(picks) if i == 0 or p - picks[i - 1] >= PHRASE]
            for s in picks:
                run = [dd[s + k] for k in range(PHRASE)]
                ev = sorted((k * 4 + max(0.0, rel) if k or rel > 0 else 0.0, n, v)
                            for k, b in enumerate(run) for rel, n, v in b['raw'])
                pieces = collections.Counter(PIECE[n] for _, n, _ in ev)
                keeper = max(('hat_closed', 'ride', 'tom', 'hat_open', 'hat_pedal', 'ride_bell'),
                             key=lambda k: pieces[k])
                out.append(dict(
                    id=f'{d[7:]}-{ti:02d}-{s:03d}', drummer=d, style=style, file=f, start_bar=s,
                    bpm=run[0]['bpm'], hits_per_bar=round(len(ev) / PHRASE, 1),
                    vel=round(float(np.mean([v for _, _, v in ev])), 1),
                    loud=round(float(np.mean([b['loud'] for b in run])), 2),
                    complex=round(float(np.mean([b['complex'] for b in run])), 2),
                    ghost=round(float(np.mean([b['ghost_ratio'] for b in run])), 2),
                    push_ms=round(float(np.mean([b['offset_ms_mean'] for b in run])), 1),
                    keeper=keeper, substyle=os.path.basename(f).split('_')[1], events=ev))
    return out


if __name__ == '__main__':
    root, kit, style, outdir = sys.argv[1:5]
    os.makedirs(os.path.join(outdir, 'audio'), exist_ok=True)
    cands = find(root, style)
    for i, c in enumerate(cands):
        a = render(c.pop('events'), c['bpm'], kit, tail=1.5)
        save_wav(a, os.path.join(outdir, 'tmp.wav'))
        subprocess.run(['ffmpeg', '-v', 'error', '-y', '-i', os.path.join(outdir, 'tmp.wav'),
                        '-b:a', '128k', os.path.join(outdir, 'audio', c['id'] + '.mp3')], check=True)
        if i % 20 == 0:
            print(i, '/', len(cands), flush=True)
    os.remove(os.path.join(outdir, 'tmp.wav'))
    json.dump(cands, open(os.path.join(outdir, 'candidates.json'), 'w'), indent=1)
    print('done', len(cands), collections.Counter(c['drummer'] for c in cands))
