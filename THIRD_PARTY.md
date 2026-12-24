# Third-party work in MusicBrew

MusicBrew is meant to stay closed-source-capable, so everything here is permissive, public domain, or dynamically linked LGPL.

| What | Where | Author | Licence |
| --- | --- | --- | --- |
| Console8 Channel In / Channel Out / Buss In / Buss Out, ToTape8, the Drive saturator Tube2, the compressor Pressure4, EQ and the master limiter ClipOnly2 (the analog console, tape, drive, compressor, EQ and limiter) | `vendor/airwindows/`, unmodified, from Airwindows commit 143a86df | Chris Johnson (Airwindows) | MIT (`vendor/airwindows/LICENSE`) |
| The reverbs inside SpaceBrew (Verbity, kPlate240 and others) | `engines/space-brew/vendor/airwindows/` | Chris Johnson (Airwindows) | MIT |
| SpaceBrew engine (`engines/space-brew/src/core`) | git submodule | Adin Walls | Adin's own; used here under his own terms |
| VoxBrew engine (`engines/vox-brew/src/dsp`) | git submodule | Adin Walls | Adin's own; used here under his own terms |
| LevelBrew engine (`engines/level-brew/src/LevelEngine.hpp`) | git submodule | Adin Walls | Adin's own; used here under his own terms |
| TuneBrew engine (`engines/tune-brew/src/TuneEngine.hpp` and the headers it includes) | git submodule | Adin Walls | Adin's own; used here under his own terms |
| Signalsmith Stretch and Signalsmith Linear (time-stretching for lining up vocal doubles) | `vendor/signalsmith/`, unmodified, from signalsmith-stretch commit 88061fd and linear 0.6.6 | Geraint Luff / Signalsmith Audio Ltd | MIT (`vendor/signalsmith/LICENSE-stretch.txt`, `LICENSE-linear.txt`) |
| Big Rusty Drums | `resources/kits/big-rusty/` | Karoryfer Samples | CC0 1.0 |
| Swirly Drums, and its brush stir | `resources/kits/swirly/`, `resources/kits/swirly-stir/` (licence files included) | Karoryfer Samples | CC0 1.0 |
| Unruly Drums | `resources/kits/unruly/` (licence file included) | Karoryfer Samples | CC0 1.0 |
| MuldjordKit 3.0 | `resources/kits/muldjord/` (its README included) | Lars Muldjord, drumgizmo.org | CC BY 4.0. Credit required: "Drum samples provided by DrumGizmo.org", also on music released with it |
| DRSKit 2.1 | `resources/kits/drs/` (its README included) | Deva and Lars Muldjord with DRSDrums, drumgizmo.org | CC BY 4.0. Credit required, as above |
| Shaker, cabasa, tambourine (Virtuosity Drums) | `resources/kits/percussion/` | Versilian Studios | CC0 1.0 |
| Virtuosity Drums (the kit) | `resources/kits/virtuosity/` (licence file included) | Versilian Studios | CC0 1.0 |
| Salamander Grand Piano V3 (the Piano) | `resources/instruments/piano/` (its credit and licence note included), cut down and packed by `tools/instruments/build_instruments.py` from github.com/sfzinstruments/SalamanderGrandPiano commit 3382bf9 | Alexander Holm | CC BY 3.0: credit required. Adapted: two of its sixteen loudness layers, every third note, shortened, converted to 48 kHz 16-bit |
| Growlybass (the Bass) | `resources/instruments/bass/`, packed by the same script from github.com/sfzinstruments/karoryfer.growlybass commit 4f48326 | Karoryfer Samples | CC0 1.0 |
| Drum grooves (Groove MIDI Dataset) | `resources/drummer/`, `resources/demo/` | Google LLC (Magenta) | CC BY 4.0: credit required |
| Chord progressions (free-midi-chords) | `src/engine/Progressions.inc`, 99 of them, written by `tools/chords/export_progressions.py` from github.com/ldrolez/free-midi-chords; licence in `tools/chords/LICENSE-free-midi-chords` | Ludovic Drolez | MIT |
| MusicBrew Symbols (arrows and signs) | `resources/fonts/MusicBrewSymbols.ttf`, drawn by `tools/fonts/make_symbols.py` | Made for MusicBrew | ours |
| Red Hat Display, Share Tech Mono | `resources/fonts/` | The Red Hat Project Authors; Carrois Type Design | SIL Open Font License 1.1 |
| jRhodes3d (the electric pianos and Lo-fi keys; a layer in Electric piano cloud, Everything on tape, FM keys and FM electric piano) | `resources/instruments/samples/` tines, worn, tine-cloud, on-tape, fm-keys, fm-epiano, made by `tools/instruments/build_sampled.py` from github.com/sfzinstruments/jlearman.jRhodes3d commit 4508215 | Jeffrey Learman | CC BY 4.0: credit required. Adapted: two loudness layers, every third note, shortened, evened out, Ogg Vorbis |
| Plaits synth voices (rendered notes only: 27 synths) | `resources/instruments/samples/` fm-punch and the other sets of `tools/instruments/synth_sounds.py`; the notes were played with the voices of github.com/pichenettes/eurorack, whose code is not in the app, by `tools/auditions/synth_notes.cpp` | Emilie Gillet | MIT |
| Versilian Community Sample Library (pianos, organs, recorders, reed organ, mallets, bells, glasses, sax) | `resources/instruments/samples/` upright, felt, grand80, organ and every other organ set, reed, recorders, vibes, marimba, kalimba, glock, glasses, sax, and layers in the pads; same script, github.com/sgossner/VCSL commit c1ea7bc | Versilian Studios and contributors | CC0 1.0 |
| VSCO 2 Community Edition (strings, horns, harp, flute) | `resources/instruments/samples/` strings, pizz, horns, harp, flute, and layers in the pads and Organ and strings; same script, github.com/sgossner/VSCO-2-CE commit 4403009 | Versilian Studios | CC0 1.0 |
| Meatbass (the Upright bass) | `resources/instruments/samples/upbass/`; same script, github.com/sfzinstruments/karoryfer.meatbass commit ac9e859 | Karoryfer Samples | CC0 1.0 |
| Ash Veneer (photograph, the Studio White side strips) | `resources/textures/source/`, cut by `tools/textures/make_ash.py` | Poly Haven (polyhaven.com/a/ash_veneer) | CC0 1.0 |
| Metal 058 A (photograph of copper, the Copper Kettle side strips) | `resources/textures/source/`, cut by `tools/textures/make_copper.py` | ambientCG (ambientcg.com/a/Metal058A) | CC0 1.0 |
| stb_vorbis (reads the sounds in the Android app) | `vendor/stb/` (licence at the end of the file), github.com/nothings/stb commit f1c79c0 | Sean Barrett | MIT or public domain |
| dr_wav, dr_flac, dr_mp3 (read audio in the Android app) | `vendor/dr/`, github.com/mackron/dr_libs commit dfbebc3 | David Reid | MIT No Attribution or public domain |
| miniz (opens .zip songs in the Android app) | `vendor/miniz/` 3.0.2 | Rich Geldreich, RAD Game Tools, Valve Software | MIT |
| libsamplerate, in the Android app | `vendor/libsamplerate/` 0.2.2 | Erik de Castro Lopo | BSD 2-Clause |
| OpenSSL, in the Android app | built by KDAB, linked dynamically | The OpenSSL Project | Apache-2.0 |
| Qt 6 | linked dynamically | The Qt Company | LGPL-3.0 |
| PipeWire | linked dynamically | PipeWire authors | MIT |
| libsndfile | linked dynamically | Erik de Castro Lopo and others | LGPL-2.1 |
| ALSA library (MIDI keyboards) | linked dynamically | The ALSA project | LGPL-2.1 |
| libsamplerate | linked dynamically | Erik de Castro Lopo | BSD 2-Clause |
