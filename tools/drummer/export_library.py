#!/usr/bin/env python3
"""Exports the Drummer's groove library for the app from Adin's audition ratings.

    python3 export_library.py <groove-dir> audition/rock_ratings ../../resources/drummer/rock.txt
    python3 export_library.py <groove-dir> audition/hiphop_pop_ratings ../../resources/drummer/hiphop.txt hiphop audition/hiphop_pop_candidates.json
    python3 export_library.py <groove-dir> audition/hiphop_pop_ratings ../../resources/drummer/pop.txt pop audition/hiphop_pop_candidates.json

<ratings-dir> holds one JSON file per auditioned candidate ({"verdict", "mood"}), as saved from
the audition page's database. Every kept candidate becomes a groove: its own 4-bar phrase, with
each hit annotated so the app can grade it live, exactly as groove.py does offline:

  cxMin   the lowest complexity (0..1) at which the hit is played (thin())
  rel     velocity relative to the drummer's accents, so velocity = rel * (42 + 85 * loudness) (dynamics())
  flags   b = backbeat snare (becomes a rimshot when loud), k = time-keeper on the phrase's first beat
          (replaced by a crash when loud)

Each drummer also gets their own fill bar (find_fill(), or the most tom-heavy bar of their own grooves), whose hits carry the complexity at
which they come in (half a bar from 0.34, the whole bar from 0.67).
"""
import sys, os, json, glob, collections
import numpy as np
from groove import load_bars, slot_prior, find_fill, METRIC, KEEPERS, PHRASE
from analyze_gmd import PIECE
from render import ROLE

PERSONAS = {   # name, one line about how they play, and the shaken percussion they bring
    'drummer1': ('Maya', 'Busy, ghost notes, pushes ahead', 'shaker'),
    'drummer2': ('Jules', 'Lays back on the ride, loves a shuffle', 'shaker'),
    'drummer3': ('Rio', 'Hard hitter, sits on the grid', 'tambourine'),
    'drummer5': ('Nina', 'Loose and human, lots of ghost notes', 'cabasa'),
    'drummer6': ('Sam', 'Bright, plays the ride bell, any tempo', 'tambourine'),
    'drummer7': ('Dex', 'Steady, syncopated kick', 'cabasa'),
    'drummer8': ('Theo', 'Clean and tight, indie and shuffle', 'tambourine'),
    'drummer9': ('Kai', 'Ride-led and swinging', 'shaker'),
}
GRID = [i / 100 for i in range(101)]


def thin_thresholds(run, prior):
    """For every hit of the phrase, the lowest complexity at which thin() keeps it."""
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
            imp = (m + 0.1 * v / 127) if g == 'keeper' else (0.5 * m + 0.3 * v / 127 + prior.get((p, slot), 0.0))
            groups[g].append((3.0 if core else imp, rel, note, v))
        for g, scored in groups.items():
            scored.sort(key=lambda x: -x[0])
            n_core = sum(1 for x in scored if x[0] == 3.0)
            for rank, (_, rel, note, v) in enumerate(scored):
                cx_min = 1.01
                for cx in GRID:
                    keep = max(n_core, int(round(len(scored) * (0.3 + 0.7 * cx))))
                    if g in ('tom', 'crash', 'sidestick') and cx < 0.5:
                        keep = n_core
                    if rank < keep:
                        cx_min = cx
                        break
                out.append((max(0.0, i * 4 + rel), note, v, cx_min))
    return sorted(out)


TOMS = {48, 50, 45, 47, 43, 58}


def fill_from_grooves(bars, bpm):
    """Drummers without recorded fill takes still play fills inside their long grooves: the bar
    with the most tom hits (at least four), preferring takes near their usual tempo."""
    best = None
    for b in bars:
        toms = sum(1 for _, n, _ in b['raw'] if n in TOMS)
        if toms < 4:
            continue
        score = toms - 6 * abs(np.log2(b['bpm'] / bpm))
        if best is None or score > best[0]:
            best = (score, [(max(0.0, p), n, v) for p, n, v in b['raw'] if p < 3.95])
    return best[1] if best else None


def busiest_bar(bars, bpm):
    """A drummer with no tom fill in this style still has a bar where the hands get busy: the one with the most
    snare, tom and kick hits in its last two beats, preferring takes near their usual tempo."""
    best = None
    for b in bars:
        busy = sum(1 for p, n, _ in b['raw'] if p >= 2.0 and (n in TOMS or PIECE.get(n) in ('snare', 'kick')))
        if busy < 1:
            continue
        score = busy - 6 * abs(np.log2(b['bpm'] / bpm))
        if best is None or score > best[0]:
            best = (score, [(max(0.0, p), n, v) for p, n, v in b['raw'] if p < 3.95])
    return best[1] if best else None


def p90_by_piece(events):
    by = collections.defaultdict(list)
    for _, n, v in events:
        by[PIECE[n]].append(v)
    return {p: float(np.percentile(v, 90)) for p, v in by.items()}


TRIM = {'hat_closed': 0.82, 'ride': 0.82, 'hat_pedal': 0.6}   # timekeepers sit under, as in dynamics()


def main(root, ratings_dir, out_path, style='rock', candidates=None):
    ratings = {os.path.basename(f)[:-5]: json.load(open(f)) for f in glob.glob(os.path.join(ratings_dir, '*.json'))}
    cands = json.load(open(candidates or os.path.join(os.path.dirname(__file__), 'audition', 'rock_candidates.json')))
    cands = [c for c in cands if c.get('style', 'rock') == style]
    kept = [c for c in cands if ratings.get(c['id'], {}).get('verdict') == 'keep' and c['drummer'] in PERSONAS]
    lines = [f'# MusicBrew Drummer library: {style}. Generated by tools/drummer/export_library.py. Do not edit by hand.',
             '# Grooves: Groove MIDI Dataset (Google Magenta, CC BY 4.0), chosen and named by Adin Walls.',
             f'style {style}']
    by_drummer = collections.defaultdict(list)
    for c in kept:
        by_drummer[c['drummer']].append(c)
    total = 0
    for d in sorted(by_drummer, key=lambda s: int(s[7:])):
        name, about, percussion = PERSONAS[d]
        bars = load_bars(root, d, style)
        prior = slot_prior(bars)
        index = {(b['file'], b['bar']): b for b in bars}
        median_bpm = float(np.median([c['bpm'] for c in by_drummer[d]]))
        fill = find_fill(root, d, style, median_bpm) or fill_from_grooves(bars, median_bpm) or busiest_bar(bars, median_bpm) or []
        lines += [f'drummer {d} {name}', f'about {about}', f'percussion {percussion}', 'fill']
        fill_p90 = p90_by_piece(fill) if fill else {}
        for p, n, v in fill:
            if n in ROLE:
                rel = v / fill_p90[PIECE[n]] * TRIM.get(PIECE[n], 1.0)
                lines.append(f'h {p:.4f} {ROLE[n]} {rel:.3f} {0.34 if p >= 2.0 else 0.67:.2f} -')
        for c in sorted(by_drummer[d], key=lambda c: (ratings[c['id']]['mood'] or '~', c['bpm'])):
            run = [index[(c['file'], c['start_bar'] + k)] for k in range(PHRASE)]
            ev = thin_thresholds(run, prior)
            p90 = p90_by_piece([(p, n, v) for p, n, v, _ in ev])
            lines += [f"groove {c['id']} {c['bpm']:g}", f"mood {ratings[c['id']]['mood'].strip()}"]
            for p, n, v, cx_min in ev:
                if n not in ROLE:
                    continue
                piece = PIECE[n]
                slot = int(round(p * 4)) % 16
                flags = ('b' if n == 38 and slot in (4, 12) else '') + ('k' if p < 0.12 and piece in KEEPERS else '')
                rel = v / p90[piece] * TRIM.get(piece, 1.0)
                lines.append(f'h {p:.4f} {ROLE[n]} {rel:.3f} {cx_min:.2f} {flags or "-"}')
            total += 1
    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    open(out_path, 'w').write('\n'.join(lines) + '\n')
    print(f'{out_path}: {total} grooves from {len(by_drummer)} drummers')


if __name__ == '__main__':
    main(*sys.argv[1:6])
