# Audition recipes

The settings behind the sound audition pages, kept so a chosen sound can be rebuilt exactly. These are working sketches, not part of the app or its build.

- `finished.cpp` + `patches.inc`: the first finished synth sounds (layers, filter, drive, chorus, compression, echo and reverb). `opened()` in `finished.cpp` adjusts the recipes and is what was heard. Chosen: all but `k2`.
- `make_vintage.py` turns `finished.cpp` into the vintage version, which plays `vin.inc`; `mix.py` puts the strummed chord machine together.
- `sampled.py` + `sampled_bus.txt`: the sampled instruments. The samples come from github.com/sgossner/VCSL, sgossner/VSCO-2-CE and three sfzinstruments/karoryfer sets (all CC0), and sfzinstruments/jlearman.jRhodes3d (CC BY 4.0: credit needed).
- `pads.py` + `pads_bus.txt`: organs and granular pads, from the same libraries.

`finished.cpp` needs the synth engines (`src/engine/SynthBrew.cpp` and `vendor/mutable`), which are not in the repository yet, and the scripts still hold the paths of the machine they were written on.

`develop.py` and `develop_list.py`: the approved synths with further processing and layers, compared old against new (2026-12-22). They read dry renders of the synths, and use `tools/instruments/level_sampled.cpp` to play the layers.

`synth_notes.cpp`: `finished.cpp` once more, playing one note at a time for the sounds in the app (`NOTES=1 OUT=synth2`); `tools/instruments/synth_sounds.py` reads what it writes.
