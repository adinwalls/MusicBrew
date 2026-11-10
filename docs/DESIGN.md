# Linux DAW — Design Plan (working title: "Timber")

Status: draft v0.1. Target OS: Pop!_OS (PipeWire, GNOME/COSMIC). Goal: a GarageBand-6/'09-style DAW that is warm, tactile, and easy enough that a first-time user records something in under two minutes.

---

## 1. Vision & principles

1. **Instantly makes music.** Open app → pick a project type → arm and record. No device or routing setup screens on the happy path.
2. **One window, no modal mazes.** Everything lives in a single window with a track list, a timeline, a bottom editor drawer and a right-hand browser/inspector. (GarageBand's layout is the model.)
3. **Show, don't configure.** Instruments, amps and effects are presented as named presets with a few big knobs; deep parameters hide behind an "Edit" disclosure.
4. **Tactile & warm look.** Real-feeling wood, brushed metal, felt, leather and backlit LED displays. Skeuomorphism is a feature, not decoration.
5. **Never lose work, never glitch.** Autosave, crash recovery, and a real-time audio thread that is never blocked by UI or disk.
6. **Open formats.** Standard WAV/FLAC import-export, MIDI files, LV2/CLAP/VST3 plugins, plain-folder project format.

Non-goals for v1: video scoring, notation/score editor, cloud collaboration, Windows/macOS ports (keep code portable, but don't test there), modular/live-performance mode.

---

## 2. Target users & core use cases

| User | Wants | v1 must-have |
|---|---|---|
| Hobbyist songwriter | Sketch with guitar/vocals/keys | Record audio + MIDI, loops, amp sims, bounce to MP3/WAV |
| Beginner beatmaker | Drag loops, tweak | Loop browser, Drummer-style auto-drums, tempo/key matching |
| Podcaster/voice | Clean recording | Noise gate, EQ, compressor presets, simple trim/split |

---

## 3. Feature scope

### MVP (v0.1 – "Record & play")
- Project create/open/save (folder-based), autosave, undo/redo (unlimited, command pattern).
- Audio device auto-select via PipeWire; input level meter; latency readout.
- Audio tracks: record, play, split, trim, move, fade, loop region, crossfade.
- Software-instrument tracks with MIDI record; piano-roll editor.
- Transport: play/stop/record/cycle/metronome/count-in, tempo + time signature, bar/beat ruler, snap grid.
- Mixer: per-track volume/pan/mute/solo, master meter, track color + icon.
- Built-in effects: EQ, compressor, reverb, delay, gate, limiter.
- Export: WAV/FLAC/MP3/OGG.

### v0.2 – "Sounds"
- Instrument library: sampler (SFZ/SF2 via sfizz/FluidSynth), basic synth, drum kit, electric/acoustic piano.
- Guitar/bass **amp & pedal** chain with skeuomorphic pedalboard UI (Guitarix/NAM-based DSP or in-house).
- Loop browser (Apple-Loops-like): tag/filter by instrument, mood, key, tempo; time-stretch & pitch-shift to project (Rubber Band).
- Virtual keyboard & on-screen drum pads; computer-keyboard-as-piano ("Musical Typing").
- Plugin hosting: LV2 + CLAP first, VST3 second.

### v0.3 – "Polish"
- **Smart Drummer** (pattern generator with intensity/complexity XY pad).
- Tuner, vocal pitch correction (simple, "Enhance Tuning" slider).
- Automation lanes (volume, pan, plugin params), tempo/key-change track.
- Arrangement markers, project templates, MIDI file import/export.
- Lesson/walkthrough overlay for first launch.

### Later
Flex-time audio editing, score view, MIDI controller mapping, sharing/export presets, Flatpak/AppImage/.deb releases.

---

## 4. UX design

### 4.1 Window layout (single window)

```
┌──────────────────────────────────────────────────────────────────────┐
│ [≡] Project name        ◀◀  ▶  ●  ⟳  🎵      001.1.1  120 BPM 4/4 C  │  Transport bar (brushed-metal / LCD)
├──────────┬───────────────────────────────────────────┬───────────────┤
│ Track    │  Ruler  | 1 | 2 | 3 | 4 | 5 | 6 |        │ Right panel   │
│ headers  │  ┌───────┐   ┌─────────────┐             │  • Library    │
│ (leather │  │region │   │ region      │  Timeline   │  • Loops      │
│  tabs)   │  └───────┘   └─────────────┘             │  • Inspector  │
│ + Track  │                                           │  (tabs)       │
├──────────┴───────────────────────────────────────────┴───────────────┤
│ Bottom drawer: Editor (piano roll / waveform) · Smart Controls · Mixer│
└──────────────────────────────────────────────────────────────────────┘
```

### 4.2 Ease-of-use rules
- **"New Track" dialog** = big icon tiles: *Audio (mic/line)*, *Guitar/Bass*, *Keyboard*, *Drums*, *Voice*. Picking one creates the track with sensible input, instrument and effects already set.
- **Smart Controls**: each track gets 4–8 macro knobs (e.g. Gain/Drive/Tone/Reverb for a guitar amp) mapped onto underlying parameters.
- **Direct manipulation**: drag loops from browser onto the timeline; drag region edges to resize; double-click region to open the editor; right-click → contextual menu only for secondary actions.
- **Tooltips + status-bar help** on every control; first-run coach marks.
- **Safe by default**: input monitoring feedback guard, master limiter on, clip warnings in red LED, "Record" never overwrites without a take stack.
- **Take folders / comping** for multiple passes on cycle record.
- **Keyboard shortcuts**: Space play, R record, C cycle, M metronome, ⌘/Ctrl+Z, S split at playhead, Ctrl+B bounce — documented in a built-in cheat sheet.
- Accessibility: scalable UI (HiDPI, 100–200%), colour-blind-safe region palette, full keyboard navigation, screen-reader labels where toolkit allows.

### 4.3 Visual style: "Wood & Felt" skin
- **Palette**: walnut (#4A2E1B) and maple (#C99A62) wood grain panels; brushed aluminium (#B8BBBE) transport and knobs; charcoal felt (#2A2A2C) timeline background; amber/green LCD (#FFB347 on #1B1308); warm white labels.
- **Regions** colour-coded: audio = blue/green, MIDI = yellow/orange, drum = purple; rounded corners, subtle bevel, waveform with soft gradient.
- **Controls**: chunky knobs with lit indicator ring; vertical faders with brass caps; toggle switches and push buttons with real depth; VU meters with needle (switchable to LED bar).
- **Textures**: tileable wood-grain PNG/WebP at 2×, vector bevels/shadows drawn in code so UI scales crisply. Avoid huge bitmaps; use 9-slice for resizable panels.
- **Dark/light**: "Walnut" (dark, default) and "Maple" (light) variants. Both share one asset pipeline.
- Style is isolated in a **Theme** layer (colours, fonts, 9-slice assets, knob filmstrips) so the skin can be refined without touching logic. Reference the old GarageBand layout for *structure*, but create all artwork originally (don't copy Apple assets or trade dress directly).

---

## 5. Technical architecture

### 5.1 Recommended stack

| Concern | Choice | Why |
|---|---|---|
| Language | **C++20** | Industry standard for real-time audio; plugin APIs are C/C++ |
| Framework | **JUCE 8** (GPLv3 for personal/open-source use) | Audio I/O, plugin hosting (VST3/LV2), MIDI, custom `LookAndFeel` for skeuomorphic UI, OpenGL rendering |
| Build | CMake + Ninja, clang/gcc, clang-format, clang-tidy | Standard, works on Pop!_OS |
| Audio backend | **PipeWire** via JACK API (`pipewire-jack`) with ALSA fallback | Pop!_OS ships PipeWire; low latency, easy routing |
| Time-stretch | Rubber Band Library | High quality, LGPL/GPL |
| Sampler | sfizz (SFZ), FluidSynth (SF2) | Open, easy |
| Amp sim | Guitarix DSP / Neural Amp Modeler core / ChowDSP | Free, good tone |
| Plugin formats | LV2, CLAP, VST3 | Linux-native first |
| Project format | Folder: `project.json` (or sqlite) + `Audio/` + `Samples/` | Human-readable, diff-able, recoverable |
| Tests | Catch2/GoogleTest + offline render golden-file tests | Deterministic DSP tests, CI-friendly |
| Packaging | `.deb` + Flatpak | Pop!_OS friendly |

*Alternative considered*: Rust (cpal + egui/iced) — safer, but skeuomorphic UI toolkit and plugin hosting are far less mature. Qt/QML would also work well for the skin but needs separate audio/plugin glue. Decision: JUCE for fastest path to a working, good-looking DAW. **This is revisitable — see Open Questions.**

### 5.2 Process & thread model

```
UI thread (message thread)  ──▶ lock-free command FIFO ──▶ Audio thread (RT)
        ▲                                                        │
        └──────────── lock-free state/meter FIFO ◀───────────────┘
Disk thread(s): streaming reads (playback) / writes (recording ring-buffer)
Worker pool: waveform peak generation, time-stretch, bounce/export, plugin scan
```

Rules for the audio thread: no allocation, no locks, no file I/O, no logging; communicate through SPSC ring buffers and atomics; pre-allocated graph.

### 5.3 Module layout

```
/src
  /core        engine: AudioGraph, Transport, TempoMap, Clock, Mixer, Track, Clip
  /audio       device manager (PipeWire/JACK/ALSA), I/O routing, metering
  /midi        MIDI I/O, event sequencing, quantise, piano-roll model
  /dsp         built-in effects, synth, sampler, drummer, amp sim wrappers
  /plugins     LV2/CLAP/VST3 hosting, scanner (out-of-process), state save/restore
  /project     document model, serialization, undo/redo, autosave, versioning
  /ui          views: Timeline, TrackHeader, Mixer, PianoRoll, Library, Inspector
  /ui/theme    LookAndFeel, wood skin, assets, knob/fader components
  /app         main, preferences, first-run wizard
/tests, /assets, /docs, /packaging
```

**Document model (single source of truth)**: `Project → Tracks → Regions/Clips → Events`, built on observable value-tree style data so the UI, undo manager and serializer all work from one structure. The audio engine consumes immutable snapshots / lock-free edits of that model.

### 5.4 Audio engine details
- Sample-accurate transport; internal float32, 44.1/48/96 kHz selectable; PPQ = 960 for MIDI timing.
- Tempo map supports tempo changes; clips stored in musical time (beats) or absolute time (seconds) per clip type.
- Per-track chain: input → instrument/plugins → inserts → sends → pan/volume → bus → master (+ limiter).
- Plugin delay compensation (PDC), latency-aware recording offset.
- Out-of-process plugin scanning/sandboxing to survive crashy plugins.
- Offline bounce uses the same graph in non-realtime mode (guarantees playback = export).

### 5.5 Pop!_OS specifics
- Ensure user is in `audio` group; use `rtkit`/PipeWire RT scheduling; document `pw-metadata` quantum tuning (e.g. 128/48000 ≈ 2.7 ms).
- Detect default PipeWire sources/sinks and hot-plug USB interfaces.
- Desktop integration: `.desktop` file, MIME types (`application/x-timber-project`), HiDPI, Wayland & X11 (test both; COSMIC when stable).
- Hardware to test on: built-in audio, a USB interface, a USB MIDI keyboard.

---

## 6. Data & file formats
- Project bundle: `MySong.timber/` containing `project.json`, `Audio/*.wav` (recorded takes, 32-bit float), `Samples/`, `Bounces/`, `Autosave/`.
- Schema versioning with migrations; JSON is pretty-printed for easy git diffing.
- Import: WAV, FLAC, MP3, OGG, AIFF, MIDI (.mid). Export: WAV, FLAC, MP3, OGG, MIDI stems.

---

## 7. Quality, testing & performance
- **Unit tests**: tempo math, quantise, region ops, serialization round-trips.
- **Golden audio tests**: render fixtures offline, compare to reference within tolerance.
- **Real-time safety**: sanitizers + custom allocator trap in audio callback in debug builds; xrun counter shown in the UI.
- **Perf targets** (on your actual Pop!_OS machine): 32 tracks + 4 reverbs @ 256-sample buffer with < 50% CPU; cold start < 2 s; 10-min project opens < 3 s.
- **Manual test script**: record → loop → edit → mix → export, run on each release; log latency/xruns.
- **Crash safety**: autosave every 60 s, journal-based recovery on next launch.
- CI: GitHub Actions (build, tests, clang-tidy, packaging smoke test).

---

## 8. Roadmap

| Milestone | Scope | Exit criteria |
|---|---|---|
| **M0 Foundations** (wk 1–2) | CMake + JUCE skeleton, CI, audio device + PipeWire test, theme prototype (wood panel, knob, fader) | App window opens with skinned transport; sine plays with no xruns |
| **M1 Engine core** (wk 3–6) | Transport, tempo map, audio tracks play/record, project save/load | Record a take, loop, save, reopen |
| **M2 Timeline UI** (wk 7–10) | Track headers, regions, ruler, zoom, snap, undo/redo | Edit a 4-track song entirely by mouse |
| **M3 MIDI & instruments** (wk 11–14) | Piano roll, sampler/synth, virtual keyboard | Play and record a piano part |
| **M4 Mixer & FX** (wk 15–18) | Mixer drawer, built-in FX, Smart Controls, export | Mix and export a full song |
| **M5 Loops & drummer** (wk 19–24) | Loop browser, time-stretch, Smart Drummer | Build a beat from scratch in 5 min |
| **M6 Plugins, amps, polish** | LV2/CLAP, amp sim, onboarding, packaging | Public alpha `.deb`/Flatpak |

Solo-developer pacing assumed; adjust as needed.

---

## 9. Risks & mitigations

| Risk | Mitigation |
|---|---|
| Real-time glitches (xruns) | Strict RT rules, early stress tests, xrun UI indicator |
| Skeuomorphic UI is slow/blurry | Vector drawing + cached 2× bitmap textures; OpenGL renderer; profile early (M0) |
| Plugin crashes | Out-of-process scanning, later out-of-process hosting |
| Scope creep | MVP frozen at M4; every other feature gated by roadmap |
| Licensing (JUCE GPL, Rubber Band GPL) | App is GPLv3; document third-party licences; revisit if going commercial |
| Copying Apple's look too closely | Reference layout/feel only; original artwork and name |
| Sample/loop content | Start with CC0/CC-BY packs; track attribution in `assets/LICENSES.md` |

---

## 10. Open questions (need your input)
1. **Stack**: OK with C++/JUCE, or do you prefer Rust or Qt?
2. **Name**: "Timber" is a placeholder — any preference?
3. **License**: open-source (GPLv3) or private/closed for now?
4. **Primary instruments**: guitar/vocals, keyboards, or electronic beats first? This decides whether M3 or the amp sim ships earlier.
5. **Hardware**: what audio interface/MIDI keyboard do you have for testing? Which Pop!_OS version (22.04 vs 24.04/COSMIC)?
6. **Scope pace**: aim for a quick vertical slice (record + play + wood UI) first, or full MVP?

---

## 11. Immediate next steps
1. Confirm stack/name/licence above.
2. Scaffold repo: CMake, JUCE as submodule/FetchContent, `src/` layout, `.clang-format`, CI workflow.
3. Build the **M0 "look & feel" prototype**: wood-panel window, transport bar, one knob, one fader, one meter — validate the aesthetic before building features.
4. Spike: PipeWire/JACK audio device selection and a 2.7 ms-latency monitor passthrough on your machine.
