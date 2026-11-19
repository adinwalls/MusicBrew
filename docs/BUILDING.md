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
build/musicbrew --demo              # a Drummer track: Big Rusty Drums playing an 8-bar rock groove
build/musicbrew --demo-stems        # four recorded drum stems as plain audio tracks (fixed at 110 BPM)
build/musicbrew song.wav take.flac  # or open your own audio files, one track each
```

You can also drag audio files (WAV, FLAC, OGG, AIFF, MP3) from the file manager onto the window,
or press **Load demo drums** on the empty screen (the kit takes a few seconds to load).

Keys: **Space** play / stop, **Return** back to the start, **M** metronome, **R** arm record (no recording yet).

Other options: `--theme light` or `--theme dark`, `--touch`, `--no-audio`, `--play`,
`--screenshot file.png`, `--quit-after 5000`.

To force a display type: `QT_QPA_PLATFORM=wayland build/musicbrew` or `QT_QPA_PLATFORM=xcb build/musicbrew`.

## What to check (milestone M2: drum sampler)

1. `build/musicbrew --demo`, press Space: the kit plays a rock groove with a fill at the end of bar 8, and loops.
   Listen for: does it sound like a real kit in a room? Do repeated hi-hats sound natural rather than like a machine gun?
2. Turn the **Tempo** knob while it plays: the drums follow (unlike the audio stems).
3. Turn the metronome on (M): the click and the kick on beat 1 should land together.
4. The **KIT** panel at the bottom (shown while the Drummer track is selected): each of Kick, Snare, Hi-hat,
   Toms and Cymbals has a volume knob, a mute button and a signal light. Changes should be smooth, with no clicks.
5. Press Space to stop just after a crash: the cymbal should ring out naturally instead of cutting dead.
6. Drag one of your own audio files onto the window: it plays alongside the drums as a new track.
7. The status line reads `PipeWire · streaming · 48 kHz · 256 frames (5.3 ms) · dropouts 0`, and stays at 0.
8. All of the above in both themes, in Touch mode, on Xorg and on Wayland.

Known limits for now: the groove is a fixed demo pattern (the Drummer with its loudness / complexity pad is the
next step); audio files do not follow the tempo yet; nothing is saved; the song loops over 16 bars.

## Tests

```bash
build/engine-test   # timing, regions, loop, faders, mute/solo, drum sampler, file loading, live snapshot swaps
```

## How it fits together

```
src/engine/Engine.hpp        transport, track mixer, metronome; the real-time code (no allocation, locks or I/O)
src/engine/Session.hpp       the song as the interface edits it; turned into an immutable snapshot for the audio thread
src/engine/DrumKit.*         drum kits (velocity layers, round robins) and drum patterns
src/engine/AudioClip.*       audio file loading (libsndfile) and conversion to the engine rate (libsamplerate)
src/audio/PipeWireOutput.*   stereo output stream on PipeWire's real-time thread
src/app/                     main() and AppController, the bridge between the engine and the interface
src/ui/*.qml                 the interface; Theme.qml holds every colour and size for both themes
engines/space-brew/          SpaceBrew (git submodule), to be built in as the first effect
resources/kits/big-rusty/    Big Rusty Drums (Karoryfer Samples, CC0), packed by tools/kits/build_kit.py
resources/demo/              the demo groove (from the Groove MIDI Dataset, CC BY 4.0) and the four drum stems
tests/engine_test.cpp        headless engine test
```
