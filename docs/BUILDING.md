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
build/musicbrew --demo              # a Drummer track: Dex on Big Rusty Drums, with the Drummer editor open
build/musicbrew --demo-stems        # four recorded drum stems as plain audio tracks (fixed at 110 BPM)
build/musicbrew song.wav take.flac  # or open your own audio files, one track each
```

You can also drag audio files (WAV, FLAC, OGG, AIFF, MP3) from the file manager onto the window,
or press **Add a Drummer** on the empty screen (the kit takes a few seconds to load the first time).

Keys: **Space** play / stop, **Return** back to the start, **M** metronome, **R** arm record (no recording yet).

Other options: `--theme light` or `--theme dark`, `--touch`, `--no-audio`, `--play`,
`--screenshot file.png`, `--quit-after 5000`.

To force a display type: `QT_QPA_PLATFORM=wayland build/musicbrew` or `QT_QPA_PLATFORM=xcb build/musicbrew`.

## What to check (milestone M3: the Drummer)

1. `build/musicbrew --demo` (or **Add a Drummer** on the empty screen): Dex starts on drums with a "Steady on" groove,
   and the song takes the tempo it was played at. Press Space.
2. The Drummer editor sits under the timeline while the Drummer track is selected (click the track to bring it back):
   - **Drummer** (dropdown in the editor's header): shows the one playing; open it to pick another. With a mood
     chosen, it shows how many grooves each drummer has in that mood, and fades those with none.
   - **Mood**: your audition names in a scrolling list, filtering across all drummers. The number is how many
     grooves the chosen drummer has in it. **All moods** clears it.
   - **Groove**: the chosen drummer's grooves in that mood, with the tempo each was played at.
   - **Feel**: the pad. Left to right is simple to busy, bottom to top is soft to loud; changes are heard straight
     away. Arrow keys move it too.
   - **Kit pieces**: a button for each part of the kit with its volume slider above it, as in the first design:
     Kick, Snare, Hi-hat, Toms, Cymbals and the drummer's own percussion (Shaker, Tambourine or Cabasa). Click a
     piece to switch it on or off; double-click a slider to reset it. Maya, Jules and Kai bring a shaker, Rio, Sam
     and Theo a tambourine, Nina and Dex a cabasa. It plays eighths when simple and sixteenths when busy (triplets
     in a shuffle), strongest on the "and", and follows the loudness.
   - **Now playing** shows the drummer and groove; "use it" sets the song to the tempo the groove was played at.
3. Listen for: hats and ride thinning out on the simple side; fills (toms) at the end of bars 8 and 16 from the
   middle of the pad rightwards; rimshots on the backbeat and a crash on bars 1 and 9 near the top.
4. The metronome, your own audio files and the dropout counter all work as before.
5. Both themes, Touch mode, Xorg and Wayland.

Known limits for now: one style (rock); one Drummer region covering the 16-bar cycle;
audio files do not follow the tempo; nothing is saved.

## Tests

```bash
build/engine-test   # timing, regions, loop, faders, mute/solo, drum sampler, the Drummer, file loading, live snapshot swaps
```

## How it fits together

```
src/engine/Engine.hpp        transport, track mixer, metronome; the real-time code (no allocation, locks or I/O)
src/engine/Session.hpp       the song as the interface edits it; turned into an immutable snapshot for the audio thread
src/engine/DrumKit.*         drum kits (velocity layers, round robins) and drum patterns
src/engine/Drummer.*         the Drummer: groove library, live loudness / complexity and fills
src/engine/AudioClip.*       audio file loading (libsndfile) and conversion to the engine rate (libsamplerate)
src/audio/PipeWireOutput.*   stereo output stream on PipeWire's real-time thread
src/app/                     main() and AppController, the bridge between the engine and the interface
src/ui/*.qml                 the interface; Theme.qml holds every colour and size for both themes
engines/space-brew/          SpaceBrew (git submodule), to be built in as the first effect
resources/drummer/rock.txt   the Drummer's grooves: Adin's 218 kept auditions (tools/drummer/export_library.py)
resources/kits/percussion/   shaker, cabasa and tambourine from Virtuosity Drums (Versilian Studios, CC0), tools/kits/build_percussion.py
resources/kits/big-rusty/    Big Rusty Drums (Karoryfer Samples, CC0), packed by tools/kits/build_kit.py
resources/demo/              the demo groove (from the Groove MIDI Dataset, CC BY 4.0) and the four drum stems
tests/engine_test.cpp        headless engine test
```
