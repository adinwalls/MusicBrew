# Building and running MusicBrew

Tested on Ubuntu 24.04, the base of Pop!_OS 24.04 (Qt 6.4, PipeWire 1.0).

## 1. Install what it needs (once)

```bash
sudo apt install build-essential cmake ninja-build pkg-config \
  qt6-base-dev qt6-declarative-dev qt6-wayland libpipewire-0.3-dev \
  libsndfile1-dev libsamplerate0-dev \
  qml6-module-qtquick qml6-module-qtquick-window qml6-module-qtquick-shapes qml6-module-qtqml-workerscript
```

## 2. Get the code and build

```bash
git clone --recursive https://github.com/adinwalls/MusicBrew.git
cd MusicBrew
cmake -S . -B build -G Ninja
cmake --build build
```

## 3. Run

```bash
build/musicbrew --demo            # opens with a four-track drum demo (kick, snare, hi-hat, toms)
build/musicbrew song.wav take.flac  # or open your own audio files, one track each
```

You can also drag audio files (WAV, FLAC, OGG, AIFF, MP3) from the file manager onto the window,
or press **Load demo** on the empty screen.

Keys: **Space** play / stop, **Return** back to the start, **M** metronome, **R** arm record (no recording yet).

Other options: `--theme light` or `--theme dark`, `--touch`, `--no-audio`, `--play`,
`--screenshot file.png`, `--quit-after 5000`.

To force a display type: `QT_QPA_PLATFORM=wayland build/musicbrew` or `QT_QPA_PLATFORM=xcb build/musicbrew`.

## What to check (milestone M1: tracks and mixer)

1. `build/musicbrew --demo`, press Space: the drum demo plays and loops, the playhead moves across the waveforms.
2. Each track's fader changes its level smoothly (no clicks or zipper noise). Double-click resets it.
3. **M** mutes a track and **S** solos it, both without a click. Each track has its own small meter.
4. The metronome button (or the M key) adds a click on top; it should sit exactly on the drums at 110 BPM.
5. Drag one of your own audio files onto the window: a new track appears with its waveform and plays from bar 1.
6. The status line (bottom right) reads `PipeWire · streaming · 48 kHz · 256 frames (5.3 ms) · dropouts 0`.
   Leave it playing for ten minutes: **dropouts** should stay at 0.
7. All of the above in both themes, in Touch mode, on Xorg and on Wayland.

Known limits for now: audio does not follow the tempo yet (the demo is recorded at 110 BPM, so changing
the tempo moves the grid and the click but not the drums); nothing is saved; the song loops over 16 bars.

## Tests

```bash
build/engine-test   # timing, sample-accurate regions, loop, faders, mute/solo, file loading, live snapshot swaps
```

## How it fits together

```
src/engine/Engine.hpp        transport, track mixer, metronome; the real-time code (no allocation, locks or I/O)
src/engine/Session.hpp       the song as the interface edits it; turned into an immutable snapshot for the audio thread
src/engine/AudioClip.*       audio file loading (libsndfile) and conversion to the engine rate (libsamplerate)
src/audio/PipeWireOutput.*   stereo output stream on PipeWire's real-time thread
src/app/                     main() and AppController, the bridge between the engine and the interface
src/ui/*.qml                 the interface; Theme.qml holds every colour and size for both themes
engines/space-brew/          SpaceBrew (git submodule), to be built in as the first effect
resources/demo/              the four drum stems used by --demo
tests/engine_test.cpp        headless engine test
```
