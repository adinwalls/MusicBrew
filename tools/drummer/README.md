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
