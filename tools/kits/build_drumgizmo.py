#!/usr/bin/env python3
"""Packs a DrumGizmo kit (drumgizmo.org) into a compact MusicBrew kit.

    python3 build_drumgizmo.py muldjord "<MuldjordKit3 folder>" resources/kits/muldjord
    python3 build_drumgizmo.py drs      "<DRSKit folder>"       resources/kits/drs

MuldjordKit (Lars Muldjord) and DRSKit are licensed CC BY 4.0. Music made with them must credit
"Drum samples provided by DrumGizmo.org" wherever the release gives credits.

A DrumGizmo instrument is a folder with an .xml that lists its hits from soft to loud (each with a
"power") and one many-channel WAV per hit holding every microphone. This mixes each hit's own close
microphone with the overheads and a little room to one mono file, keeps a spread of loudness
layers (neighbouring hits serve as round robins), trims long tails, and writes

    <out>/<piece>_v<layer>_r<round robin>.flac     (44.1 kHz, 16 bit, mono)
    <out>/kit.txt
"""
import os, re, subprocess, sys
import numpy as np

SR = 44100
OVER = {'OHL': 0.35, 'OHR': 0.35, 'AmbL': 0.1, 'AmbR': 0.1}         # every piece gets the overheads and a little room

# piece -> (instrument folder, its close microphones, layers, round robins, longest tail in seconds, pan,
#           part of the loudness range to use (0..1), gain against the rest of the kit)
# The gains bring each kit's balance close to Big Rusty's on the same grooves (the balance already checked by ear).
KITS = {
    'muldjord': {
        'name': 'Muldjord', 'source': 'Lars Muldjord, MuldjordKit 3.0 (drumgizmo.org)', 'gain': 0.63,
        'pieces': {
            'kick':       ('KdrumR', {'KdrumR': 1.0}, 5, 3, 1.4, 0.0, (0.1, 1.0), 1.0),
            'snare':      ('Snare', {'Snare_top': 1.0, 'Snare_bottom': 0.5}, 6, 3, 1.4, 0.0, (0.05, 0.85), 0.64),
            'rimshot':    ('Snare', {'Snare_top': 1.0, 'Snare_bottom': 0.5}, 3, 3, 1.4, 0.0, (0.88, 1.0), 0.64),     # no rimshot was sampled: the hardest snare hits stand in
            'sidestick':  ('SnareRest', {'Snare_top': 1.0}, 3, 2, 1.0, 0.0, (0.1, 1.0), 0.64),
            'hat_closed': ('HihatClosed', {'Hihat': 1.0}, 5, 3, 0.8, -0.35, (0.25, 0.8), 0.72),
            'hat_hard':   ('HihatClosed', {'Hihat': 1.0}, 3, 3, 1.2, -0.35, (0.82, 1.0), 0.72),                    # the hardest closed hits are the accents
            'hat_open':   ('HihatOpen', {'Hihat': 1.0}, 4, 2, 3.0, -0.35, (0.1, 1.0), 0.72),
            'hat_pedal':  ('HihatClosed', {'Hihat': 1.0}, 3, 2, 0.6, -0.35, (0.0, 0.22), 0.72),                    # no pedal was sampled: the softest closed hits stand in
            'tom_hi':     ('Tom1', {'Tom1': 1.0}, 4, 2, 2.0, -0.25, (0.1, 1.0), 0.54),
            'tom_mid':    ('Tom2', {'Tom2': 1.0}, 4, 2, 2.2, 0.15, (0.1, 1.0), 0.54),
            'tom_lo':     ('Tom4', {'Tom4': 1.0}, 4, 2, 2.6, 0.4, (0.1, 1.0), 0.54),
            'crash':      ('CrashL', {}, 3, 2, 4.5, -0.45, (0.2, 1.0), 0.88),
            'crash2':     ('CrashR', {}, 3, 2, 4.5, 0.45, (0.2, 1.0), 0.88),
            'ride':       ('RideR', {'RideR': 0.8}, 4, 2, 3.5, 0.4, (0.1, 1.0), 0.88),
            'ride_bell':  ('RideRBell', {'RideR': 0.8}, 3, 2, 3.5, 0.4, (0.1, 1.0), 0.88),
        },
    },
    'drs': {
        'name': 'DRS', 'source': 'DRSKit 2.1 (drumgizmo.org)', 'gain': 0.78,
        'pieces': {
            'kick':       ('Kdrum_without_contact', {'Kdrum_back': 1.0, 'Kdrum_front': 0.6}, 5, 3, 1.4, 0.0, (0.1, 1.0), 1.0),
            'snare':      ('Snare', {'Snare_top': 1.0, 'Snare_bottom': 0.5}, 6, 3, 1.4, 0.0, (0.05, 1.0), 0.78),
            'rimshot':    ('Snare_rim', {'Snare_top': 1.0, 'Snare_bottom': 0.5}, 3, 3, 1.4, 0.0, (0.3, 1.0), 0.78),
            'sidestick':  ('Snare_rest', {'Snare_top': 1.0}, 3, 2, 1.0, 0.0, (0.1, 1.0), 0.78),
            'hat_closed': ('Hihat_closed', {'Hihat': 1.0}, 5, 3, 0.8, -0.35, (0.1, 1.0), 0.65),
            'hat_hard':   ('Hihat_closed_shank', {'Hihat': 1.0}, 3, 3, 1.2, -0.35, (0.2, 1.0), 0.65),
            'hat_open':   ('Hihat_open', {'Hihat': 1.0}, 4, 2, 3.0, -0.35, (0.1, 1.0), 0.65),
            'hat_pedal':  ('Hihat_foot', {'Hihat': 1.0}, 3, 2, 0.8, -0.35, (0.0, 1.0), 0.65),
            'tom_hi':     ('Tom1', {'Tom1': 1.0}, 4, 2, 2.0, -0.25, (0.1, 1.0), 0.45),
            'tom_mid':    ('Tom2', {'Tom2': 1.0}, 4, 2, 2.2, 0.15, (0.1, 1.0), 0.45),
            'tom_lo':     ('Tom3', {'Tom3': 1.0}, 4, 2, 2.6, 0.4, (0.1, 1.0), 0.45),
            'crash':      ('Crash_left_shank', {}, 3, 2, 4.5, -0.45, (0.2, 1.0), 1.17),
            'crash2':     ('Crash_right_shank', {}, 3, 2, 4.5, 0.45, (0.2, 1.0), 1.17),
            'ride':       ('Ride_tip', {'Ride': 0.8}, 4, 2, 3.5, 0.4, (0.1, 1.0), 1.17),
            'ride_bell':  ('Ride_tip_bell', {'Ride': 0.8}, 3, 2, 3.5, 0.4, (0.1, 1.0), 1.17),
        },
    },
}


def read_instrument(folder):
    """The hits of an instrument, softest first: [(power, wav file, {microphone: channel number})]."""
    name = os.path.basename(folder.rstrip('/'))
    text = open(os.path.join(folder, name + '.xml'), encoding='utf-8', errors='replace').read()
    hits = []
    for m in re.finditer(r'<sample [^>]*power="([0-9.eE+-]+)"[^>]*>(.*?)</sample>', text, re.S):
        chans, wav = {}, None
        for a in re.finditer(r'<audiofile ([^>]*)/>', m.group(2)):
            attr = dict(re.findall(r'(\w+)="([^"]*)"', a.group(1)))
            chans[attr['channel']] = int(attr['filechannel'])
            wav = attr['file']
        if wav:
            hits.append((float(m.group(1)), os.path.join(folder, wav), chans))
    return sorted(hits, key=lambda h: h[0])


def decode(path, mics):
    """One hit mixed to mono from the named microphones (name -> gain)."""
    probe = subprocess.run(['ffprobe', '-v', 'error', '-show_entries', 'stream=channels', '-of', 'csv=p=0', path], capture_output=True, text=True, check=True)
    n = int(probe.stdout.strip().split('\n')[0])
    raw = subprocess.run(['ffmpeg', '-v', 'error', '-i', path, '-ar', str(SR), '-f', 'f32le', '-'], capture_output=True, check=True).stdout
    x = np.frombuffer(raw, np.float32).reshape(-1, n)
    mix = np.zeros(len(x), np.float32)
    for channel, gain in mics:
        mix += x[:, channel - 1] * gain
    return mix


def main(kit_id, src, out):
    kit = KITS[kit_id]
    os.makedirs(out, exist_ok=True)
    for f in os.listdir(out):
        if f.endswith('.flac'):
            os.remove(os.path.join(out, f))
    lines = ['name ' + kit['name'], 'source ' + kit['source'], 'licence CC BY 4.0',
             'credit Drum samples provided by DrumGizmo.org']
    out_hits, peak = {}, 0.0
    for piece, (folder, close, keep, rrs, tail, pan, (lo, hi), gain) in kit['pieces'].items():
        hits = read_instrument(os.path.join(src, folder))
        if not hits:
            sys.exit(f'no hits found for {piece} ({folder})')
        a, b = round(lo * (len(hits) - 1)), round(hi * (len(hits) - 1))
        b = max(b, min(len(hits) - 1, a + rrs - 1))
        starts = sorted({min(b - rrs + 1, a + round(i * (b - rrs + 1 - a) / max(1, keep - 1))) if b - a + 1 >= rrs else a for i in range(keep)})
        for li, s in enumerate(starts, 1):
            for ri in range(1, rrs + 1):
                power, wav, chans = hits[min(len(hits) - 1, s + ri - 1)]
                wanted = {**OVER, **close}
                missing = [m for m in close if m not in chans]
                if missing:
                    sys.exit(f'{folder} has no microphone called {missing}; it has {sorted(chans)}')
                mix = decode(wav, [(chans[m], g) for m, g in wanted.items() if m in chans]) * gain
                n = min(len(mix), int(tail * SR))
                mix = mix[:n].copy()
                fade = min(n, int(0.25 * tail * SR))
                mix[n - fade:] *= np.linspace(1, 0, fade, dtype=np.float32) ** 2
                out_hits[f'{piece}_v{li}_r{ri}'] = mix
                peak = max(peak, float(np.abs(mix).max()))
        lines.append(f'piece {piece} pan {pan:g} layers {len(starts)}')
    scale = 0.9 / peak * kit['gain']
    for name, mix in out_hits.items():
        pcm = (np.clip(mix * scale, -1, 1) * 32767).astype('<i2').tobytes()
        subprocess.run(['ffmpeg', '-v', 'error', '-y', '-f', 's16le', '-ar', str(SR), '-ac', '1', '-i', '-',
                        '-compression_level', '12', os.path.join(out, name + '.flac')], input=pcm, check=True)
    with open(os.path.join(out, 'kit.txt'), 'w') as f:
        f.write('\n'.join(lines) + '\n')
    print(f'{len(out_hits)} hits written to {out}, loudest sample {peak:.3f} before scaling')


if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2], sys.argv[3])
