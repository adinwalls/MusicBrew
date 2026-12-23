# Bass and keys players: audition recipes

Working sketches behind the "Bass and keys players" audition page (2026-12-23), kept so a chosen part can be rebuilt. Not part of the app or its build; the scripts hold the paths of the machine they were written on.

- `choose.py` picks one take for each of the six GuitarSet guitarists in each of five styles (`takes.json`); `fetch.py` downloads those recordings.
- `arrange.py` turns each take into a bass or a keys part. From the guitarist: when notes fall, how hard, and how long. Loudness is measured from the recording, as the annotations carry none. From us: the notes, which follow a chord line. Jazz bass walks in quarters by rule, on the guitarist's timing.
- `pd.py` cuts eight bars from public domain songs, notes as written (bass parts an octave down).
- `play.cpp` plays a part through MusicBrew's own sounds, with drums.

Sources: GuitarSet (Xi, Bittner, Pauwels, Ye, Bello; zenodo.org/records/3371780), CC BY 4.0: credit needed in the app if used. github.com/m-malandro/CC0-midis, CC0.
Left out for their licence or unclear origin: FiloBass, Pop1K7, EMOPIA+, PiJAMA, IDMT-SMT-Bass, Basement Protocol.
