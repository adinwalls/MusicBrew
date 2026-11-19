# Building and running MusicBrew

Tested on Ubuntu 24.04, the base of Pop!_OS 24.04 (Qt 6.4, PipeWire 1.0).

## 1. Install what it needs (once)

```bash
sudo apt install build-essential cmake ninja-build pkg-config \
  qt6-base-dev qt6-declarative-dev qt6-wayland libpipewire-0.3-dev \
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
build/musicbrew
```

Press **Space** (or the play button): you should hear a metronome click, with a higher click on each bar line.

Useful options: `--theme light` or `--theme dark`, `--touch`, `--no-audio`, `--play`,
`--screenshot file.png`, `--quit-after 5000`.

To force a display type: `QT_QPA_PLATFORM=wayland build/musicbrew` or `QT_QPA_PLATFORM=xcb build/musicbrew`.

## What to check (milestone M0)

1. The window opens in both themes (Light / Dark switch, top right) and the choice is remembered next time.
2. Play gives a steady click; the counter and playhead move; the meters flash on each click.
3. The status line (bottom right) reads `PipeWire · streaming · 48 kHz · 256 frames (5.3 ms) · dropouts 0`.
   Leave it playing for ten minutes: **dropouts** should stay at 0.
4. The Tempo and Volume knobs: drag up and down, scroll, double-click to reset. With a touch screen, drag with a finger.
5. The Mouse / Touch switch makes the controls larger.
6. All of the above on Xorg and on Wayland.

## Tests

```bash
build/engine-test        # the transport keeps time and the click lands on the beat
```

## How it fits together

```
src/engine/Engine.hpp        transport + metronome; the real-time code (no allocation, locks or I/O)
src/audio/PipeWireOutput.*   stereo output stream on PipeWire's real-time thread
src/app/                     main() and AppController, the bridge between the engine and the interface
src/ui/*.qml                 the interface; Theme.qml holds every colour and size for both themes
engines/space-brew/          SpaceBrew (git submodule), to be built in as the first effect
tests/engine_test.cpp        headless engine test
```
