# Drummer analysis

Extracts drumming data points from the Groove MIDI Dataset (Google LLC, CC BY 4.0)
to build MusicBrew's drummer personalities.

    curl -O https://storage.googleapis.com/magentadata/datasets/groove/groove-v1.0.0-midionly.zip
    unzip groove-v1.0.0-midionly.zip
    pip install mido numpy
    python3 analyze_gmd.py groove out

- `out/bars.csv` (not committed, regenerate): one row per bar, 22,714 bars / 446,312 hits.
- `out/profiles.json`: drummer x style x intensity level (1-5) summaries.

Intensity is each bar's energy (sum of velocity/127 per beat) ranked within its own drummer.

## Generate and listen

    python3 groove.py groove --drummer drummer1 --style rock --loud 0.8 --complex 0.3 --bpm 110 --out groove.mid
    python3 render.py groove <virtuosity_drums> --drummer drummer1 --style rock --loud 0.8 --complex 0.3 --out demo.wav

`--loud` and `--complex` are 0..1 positions on that drummer's own range for that style.
`groove.py` picks 4-bar phrases of real playing nearest that point. `render.py` is a
listening aid only (needs ffmpeg and the CC0 Virtuosity Drums kit:
https://github.com/sfzinstruments/virtuosity_drums); the app will use sfizz.
