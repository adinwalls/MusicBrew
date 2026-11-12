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

`--loud` and `--complex` are 0..1.
`groove.py` takes one rich 4-bar phrase of the drummer's real playing as a base; `--complex` thins it
(dropping the hits that drummer plays least in their simple bars) and `--loud` sets absolute dynamics
and articulations. `render.py` is a
listening aid only (needs ffmpeg and a CC0 kit: Big Rusty Drums,
https://github.com/sfzinstruments/karoryfer.big-rusty-drums, or Virtuosity Drums,
https://github.com/sfzinstruments/virtuosity_drums); the app will use sfizz.

## Auditioning moods

    python3 candidates.py groove <kit-dir|808> rock out

Lists candidate base grooves (4 bars from a take, one to three per take) and renders each as
recorded. `audition/rock_candidates.json` is the current rock list (221 grooves); each id is
`<drummer>-<take>-<start bar>` and maps back to the dataset file and bar.
