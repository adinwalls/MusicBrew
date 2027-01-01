# MusicBrew — Design Plan

Status: draft v0.3. Target OS: Pop!_OS 24.04 LTS (PipeWire; GNOME on Xorg today, Wayland-first by design). Goal: an easy-to-use, GarageBand-style DAW with Luna/Mixbus-grade analog sound, a warm wood-and-glow interface, a great auto-drummer, and a UI that works on desktop and touch screens alike.

Changes from v0.1: renamed to MusicBrew; **stack changed from JUCE to Qt 6 + custom C++ engine** (see §5.1); added analog/saturation engine (§6), touch mode (§4.4), licensing plan (§10); roadmap re-ordered so the **Drummer ships first** (§9).

---

## 1. Vision & principles

1. **Instantly makes music.** Open app → pick a track type → press record. No device or routing screens on the happy path.
2. **One window, no modal mazes.** Track list, timeline, bottom editor drawer, right-hand browser/inspector.
3. **Show, don't configure.** Sounds are presets with a few big knobs; depth is behind an "Edit" disclosure.
4. **Warm, tactile, premium look.** Wood, brushed metal and felt (GarageBand) with the dark, glowing, hardware-realistic polish of Universal Audio's LUNA.
5. **Analog character built in.** Every channel and bus carries console/tape saturation by default, tuned to sound good without tweaking.
6. **Never lose work, never glitch.** Autosave, crash recovery, an RT audio thread never blocked by UI or disk.
7. **Desktop first, touch friendly.** Touch never degrades the desktop experience; it adapts it (§4.4).
8. **Open formats.** WAV/FLAC/MIDI, LV2/CLAP plugins, plain-folder projects.

Non-goals for v1: video scoring, notation, cloud collaboration, Windows/macOS ports (keep code portable, don't test there).

---

## 2. Target users

| User | Wants | v1 must-have |
|---|---|---|
| 2027-01-01 | **MIDI from Suno Studio matches the song.** Adin: "My recent import to musicbrew of suno midi didnt seem to be playing the correct key. I want instruments and drum midi to match up correctly with midi from suno studio." Found with Adin's own two files: the drums played on the piano as stray wrong notes (now a drum kit); the notes were placed on a bar line though Suno counts from the first moment of the audio; and the synth file itself is written in B flat major while the Suno vocal of that song is in F sharp major, at the same tempo. So: a file whose parts are called "… MIDI" goes exactly under its audio, second for second, and its tempo is trusted over a guess; the key is read from the notes; when they clash with the song's key, the message says so with a button, *Move it to F♯ major*. It is never moved without asking, since a part can be right and the song's key guessed wrong. *Semitone ▼ ▲* in the note editor moves a whole clip by hand. | 4 |
| 2027-01-01 | **Drums in a MIDI file play on a drum kit.** Adin sent two MIDI files of a song, synth and drums; the drums were written on channel 1 and would have played on the piano. A part on the drum channel, or named as drums with only drum notes in it, becomes a Drummer track that holds the file's own strokes, to edit or hand to the drummer. It is played through once, not repeated, and the song lasts until its end. | 4 |
| Beginner beatmaker / songwriter | Add a band that plays along | Drummer, loops, record audio + MIDI, export |
| Hobbyist guitarist/vocalist | Record, sound polished | Analog channel strip, tape/console sound, amp/FX presets |
| Touch-screen / tablet users | Make music without mouse and keyboard | Touch mode, big controls, on-screen keyboard/pads |

---

## 3. Feature scope

### v0.1 – "Drummer + Record" (first public Patreon build)
- Project create/open/save, autosave, unlimited undo/redo.
- **Drummer track** (§7): choose a drummer/kit, XY pad for simple↔complex and soft↔loud, follow-audio-track, fills and swing, per-kit-piece mix.
- Audio tracks: record, play, split, trim, move, fade, loop.
- Transport, tempo/time signature, metronome, count-in, snap grid.
- Mixer with the **analog channel strip + tape/console bus** (§6).
- Export WAV/FLAC/MP3/OGG.

### v0.2 – "Instruments"
- MIDI tracks, piano roll, sampler (SFZ via sfizz), basic synth, virtual keyboard/pads, computer-keyboard-as-piano.
- Loop browser with tempo/key matching (time-stretch via Signalsmith Stretch).
- LV2 + CLAP hosting.

### v0.3 – "Polish"
- Guitar/bass amp & pedalboard, tuner, pitch correction, automation, tempo/key track, templates, MIDI import/export, first-run tutorial.

### Later
Flex-time, score view, controller mapping, Flatpak/.deb releases, optional VST3 hosting.

---

## 4. UX design

### 4.1 Window layout

```
┌──────────────────────────────────────────────────────────────────────┐
│ ≡  MusicBrew · Song name    ◀◀  ▶  ●  ⟳  🎵   001.1.1  120 BPM 4/4 C │  Transport (LCD + metal)
├──────────┬───────────────────────────────────────────┬───────────────┤
│ Track    │  Ruler  | 1 | 2 | 3 | 4 | 5 | 6 |        │ Right panel   │
│ headers  │  ┌ Drummer region ┐  ┌ audio region ┐     │  • Library    │
│          │  └────────────────┘  └──────────────┘     │  • Loops      │
│ + Track  │                                           │  • Inspector  │
├──────────┴───────────────────────────────────────────┴───────────────┤
│ Bottom drawer: Drummer editor · Waveform/Piano roll · Mixer · Smart  │
└──────────────────────────────────────────────────────────────────────┘
```

### 4.2 Ease-of-use rules
- "New Track" = big icon tiles: Audio, Guitar/Bass, Keyboard, **Drummer**, Voice. Each creates a track pre-wired with input, instrument and sensible channel strip.
- Smart Controls: 4–8 macro knobs per track mapped to deeper parameters.
- Drag loops/regions directly; double-click to edit; right-click only for secondary actions.
- Tooltips, status-bar help, first-run coach marks; built-in shortcut cheat sheet (Space, R, C, M, S, Ctrl+Z, Ctrl+B).
- Safe defaults: master limiter on, clip LED, takes stack instead of overwriting.
- Accessibility: HiDPI scaling 100–300%, colour-blind-safe region palette, full keyboard navigation, Qt accessibility labels.

### 4.3 Visual style: two themes (locked)
Light = **Studio White**, Dark = **Copper Kettle**. The user picks one in Preferences; there is **no Auto mode**, because the two themes deliberately differ (region colours, radius) and should not swap underneath the user. Default: Copper Kettle. Each theme is kept exactly as designed. Demo canvas board: "Locked themes".

| | Light: **Studio White** | Dark: **Copper Kettle** |
|---|---|---|
| Side strips (left and right only, ~30 px, no top/bottom frame) | Blonde ash wood | Riveted copper plate |
| Panels | Pale ceramic / off-white | Bottle-green interior |
| Accent | Orange `#FF6A2B` | Amber `#FFB22E` |
| Transport LCD | Black, orange digits | Dark green sight-glass, amber digits |
| Knob caps | White ceramic, orange pointer | Brass |
| Regions | Drummer orange-red, audio blue | Drummer copper, audio teal |
| Corner radius | 6 px | 10 px |

Not harmonised on purpose: each theme keeps its own region colours and radius. Shared in both: layout, Red Hat Display, control shapes, the translucent plastic record button (glows red when armed, flashes while recording), meter colours.

- **Type:** **Red Hat Display** (SIL OFL 1.1, bundle with licence text) for all UI text; hardware labels are small uppercase Red Hat Display, widely tracked. Transport counter and readouts: **Share Tech Mono** (OFL). Red Hat Display covers Latin, so add a fallback font if we localise.
- **Rendering:** Qt Quick scene graph, vector shapes + shaders for glow/bevel, tileable 2x textures (ash grain, copper plate with rivets), 9-slice panels. Every colour and material comes from the **Theme** layer; no hard-coded colours anywhere. Screenshot tests per theme.
- Other explorations (Walnut & Glow, Graphite, Midnight Phosphor, Copper Daylight) stay on the canvas for reference only. All artwork original; LUNA/GarageBand are references for feel, not sources.

### 4.4 Touch mode
Principle: **one codebase, two interaction profiles**, switched by setting (Preferences → Input: *Auto / Mouse & keyboard / Touch*). Auto switches when touch events dominate or a device is detected as a tablet/convertible; always user-overridable. Desktop density and shortcuts are never reduced.

| Area | Desktop profile | Touch profile |
|---|---|---|
| Hit targets | Compact (≥ 24 px) | ≥ 48 px (≈ 9 mm), larger spacing |
| Knobs | Click-drag vertical, scroll wheel, double-click to type | Vertical/circular touch drag with magnifier readout above the finger; tap-twice to reset |
| Faders / sliders | Thin, precise, scroll/arrow keys | Wide handle, hit area extends beyond visuals, long-press for fine mode |
| Timeline | Mouse drag, modifiers for snap/copy | Pinch-zoom, two-finger pan, long-press → context toolbar, handles on region edges |
| Context menus | Right-click | Long-press → radial/floating toolbar |
| Hover tooltips | Yes | Replaced by tap-and-hold help bubbles |
| Selection | Click, Shift/Ctrl multi-select, marquee | Tap, multi-select mode toggle, two-finger tap |
| Typing | Hardware keyboard | Built-in on-screen keyboard & pad instruments, numeric entry sheets |
| Layout | Multi-pane | Collapsible drawers, single-focus mode on small screens (< 1280 px), landscape + portrait |

Implementation: all interactive components (`Knob`, `Fader`, `Button`, `Region`) read an `InputProfile` singleton for sizes and gesture handlers; Qt's `PointerHandler`s (`TapHandler`, `DragHandler`, `PinchHandler`) and multi-touch work natively on Wayland and X11. Multi-touch lets two faders move at once.

### 4.5 The assistant (decided)
One AI assistant for the whole app, not separate AI panels per feature.

- **Where it lives:** a tab in the right-hand panel beside Library, Loops and Inspector. It never covers the timeline. Touch profile: the same assistant opens as a swipe-up bottom sheet.
- **Ways in:** (1) a small **icon-only button** in the transport bar: a round transport-style button with the chat-bubble icon, no text label, lit with an accent ring while the assistant is open. Desktop profile: hovering shows a tooltip "Assistant · Ctrl+Space". Touch profile: no tooltip; the app menu has a short helper entry ("Using the assistant") explaining the button and the swipe-up sheet; (2) the keyboard shortcut Ctrl+Space; (3) contextual **Ask** buttons on the amp panel, track headers ("Add instruments") and the Drummer editor, which open the same assistant already told what the user was working on.
- **Context-aware:** it leads with what is selected: a guitar track → amp and tone help; the Drummer → drummer changes; the whole song → instrumentation. A context chip at the top of the chat shows what it is looking at and can be cleared.
- **Results as cards in the chat:** e.g. "3 instrument parts added" with Play / Re-roll / Undo; tone suggestions shown as a card under the partner's branding ("Powered by TONE3000", official logo), satisfying their branding rules without a separate panel. Every action the assistant takes is undoable like any edit.
- **Jobs it covers:** instrumentation (Suno API, pending; until then Suno stems come in through downloads, on the first of these cards: see the decisions log, 2026-12-22), amp and tone choice (TONE3000, pending terms), Drummer and mix adjustments, and how-to help.

---

## 5. Technical architecture

### 5.1 Stack (revised)

| Concern | Choice | Why |
|---|---|---|
| Language | **C++20** engine + QML for UI | RT audio needs C++; QML gives fast, GPU-accelerated custom UI |
| UI framework | **Qt 6 (Qt Quick / QML)**, used under **LGPLv3** | Native **Wayland** and X11, first-class multi-touch, HiDPI, shader effects for glow/bevel, animation, accessibility |
| Audio backend | **PipeWire** (JACK API via `pipewire-jack`; native PipeWire later), ALSA fallback | Pop!_OS 24.04 default; low latency; Wayland-independent |
| Engine | In-house graph/transport/mixer, lock-free queues | Full control over RT behaviour and minimal xruns |
| Plugin hosting | LV2 (lilv/suil), CLAP (clap-host) | Linux-native, permissive licences |
| Analog DSP | **Airwindows** (MIT), compiled directly into the engine | See §6 |
| Time-stretch | Signalsmith Stretch (MIT) | Permissive, modern quality (alt: Rubber Band if commercial licence bought) |
| Sampler | sfizz (BSD-2); FluidSynth (LGPL) optional | |
| Build/test | CMake + Ninja; Catch2; clang-tidy/format; GitHub Actions | |
| Packaging | `.deb` + Flatpak | |

**Why not JUCE (my v0.1 recommendation):**
1. **No native Wayland.** Per [JUCE forum discussion](https://forum.juce.com/t/wayland-implementation-for-juce/66840/), JUCE's Linux windowing is X11-based and runs under XWayland; the team has said it has no immediate plans for native Wayland, and only a third-party effort exists. You asked for a Wayland-perfect, future-proof app, and fractional scaling, touch and clipboard/drag-drop are where XWayland is weakest.
2. **Touch** is not a strength of JUCE on Linux; Qt's pointer handlers are mature.
3. **Licensing:** JUCE 8 is AGPLv3 or paid commercial ([JUCE EULA/tiers discussion](https://forum.juce.com/t/amendments-to-the-juce-end-user-licence-agreement-for-juce-8/61265)). Using it commits you to either open source forever or a paid licence the moment you go commercial. Qt under LGPL (dynamic linking) lets you ship closed-source later at no licence cost.
4. JUCE's real advantage (ready-made audio/plugin plumbing) matters less because we only need a small, focused engine and PipeWire/LV2/CLAP libraries are straightforward.

**Cost of the change:** we write more engine glue ourselves (device management, graph, plugin hosting). It's a few thousand lines of well-understood code, and it gives full control over RT behaviour — the part that determines xruns. Qt Quick is also not "freer" for audio widgets out of the box, so we build a small set of custom components (knob, fader, meter, waveform, piano roll) as GPU-rendered QML/C++ items; this is also where the polished look comes from.

*Fallback if Qt Quick proves too heavy for dense views (waveforms, many meters):* those views become custom `QQuickItem`s drawing via the scene graph, so no change of toolkit is needed.

### 5.2 Process & thread model

```
UI thread (Qt) ──▶ lock-free command FIFO ──▶ Audio thread (RT, SCHED_FIFO via rtkit)
      ▲                                              │
      └──────── lock-free state/meter FIFO ◀─────────┘
Disk threads: streaming reads / recording ring buffers
Worker pool: peaks, time-stretch, bounce/export, plugin scan (out-of-process)
```
Audio-thread rules: no allocation, locks, file I/O or logging; SPSC rings + atomics; pre-allocated graph. Meters and playhead are polled by the UI at display refresh rate.

### 5.3 Modules

```
/src
  /engine   AudioGraph, Transport, TempoMap, Mixer, Track, Clip, offline renderer
  /audio    PipeWire/JACK/ALSA device layer, routing, metering
  /midi     MIDI I/O, sequencing, quantise
  /dsp      channel strip, console bus, tape, Airwindows wrappers, synth/sampler
  /drummer  groove engine, kit mapping, pattern library
  /plugins  LV2/CLAP hosts, scanner
  /project  document model, serialization, undo/redo, autosave
  /ui       QML: Timeline, TrackHeader, Mixer, DrummerEditor, Library, Inspector
  /ui/theme Walnut & Glow skin, InputProfile (desktop/touch), components
  /app      main, preferences, first-run
/tests /assets /docs /packaging /third_party
```

Document model (single source of truth): `Project → Tracks → Regions → Events`, exposed to QML via `QAbstractItemModel`s; the audio engine consumes snapshots/lock-free edits. Undo/redo = command pattern over the model.

### 5.4 Engine details
- float32 internal, 44.1/48/96 kHz, sample-accurate transport, 960 PPQ MIDI.
- Per-track chain: input → instrument/plugins → **channel strip** → sends → pan/vol → buses → **mix bus** → master limiter.
- Optional oversampling on saturation stages (2×/4×) to control aliasing; plugin delay compensation; recording latency offset.
- Offline bounce reuses the same graph (playback = export).
- Out-of-process plugin scanning; later out-of-process hosting.

### 5.5 Wayland & Pop!_OS 24.04
- Run Qt with `QT_QPA_PLATFORM=wayland;xcb` fallback; test on **both** your current Xorg session and a Wayland session (and COSMIC when available). Nothing in the app may depend on X11 APIs (no global key grabs, no window-position tricks, no `xdotool`-style hacks).
- Audio is independent of the display server (PipeWire), so audio behaviour is identical on Xorg/Wayland.
- Wayland caveats to design around: no absolute window positioning (use in-window panels instead of floating plugin windows where possible, or use xdg-toplevel hints), fractional scaling (Qt 6 handles it; verify textures stay sharp), clipboard and drag-and-drop via Wayland data devices, file dialogs through `xdg-desktop-portal` (also needed for Flatpak).
- **Test matrix:** desktop = Pop!_OS 24.04, GNOME on Xorg; laptop = GNOME on Wayland; Ayaneo 2S = Bazzite (Fedora, Wayland, Flatpak) for the touch profile. COSMIC later.
- Docs: user must be in `audio`/`pipewire` group, RT scheduling via rtkit, recommended PipeWire quantum (e.g. 128 @ 48 kHz ≈ 2.7 ms).
- Integration: `.desktop` file, MIME type `application/x-musicbrew-project`.

---

## 6. Sound: Luna/Mixbus-style analog engine

Aim: tracks sound "finished" immediately, with warmth and glue like LUNA's console/tape and Harrison Mixbus's channel/bus saturation, but with a one-knob UI.

**Per-channel strip** (on every track, always available, sensible defaults):
Input trim → console-style channel saturation → EQ (4-band, shelves + sweepable mids) → compressor → gate/de-esser (optional) → pan/fader.

**Mix bus & master:** console summing ("Console" buss processing), glue compressor, tape stage, final limiter.

**Airwindows building blocks** (MIT; code is compiled into the engine, not hosted as separate plugins, which avoids plugin-format overhead and keeps the real-time path predictable). Candidates to evaluate by ear and CPU:
- Console family (e.g. Console7/8 Channel & Buss, PurestConsole) for channel/bus console-style summing and saturation.
- ToTape family for tape saturation, head bump and wow/flutter; Tape/Density/Channel for drive and colour.
- Pressure/Pyewacket-type compressors, Capacitor/Mojo/Spiral-type colour units, Galactic/Verbity for reverb, plus others for EQ/dynamics.
- Exact selection comes from an **A/B listening phase** (M2). We keep a table in `docs/dsp-selection.md` of plugin → role → CPU cost → decision.

**Presentation:** "Analog" macro: *Console* (type/drive), *Tape* (amount/age), and per-channel *Warmth* knob. Advanced view reveals underlying parameters. UI visuals mirror hardware (tape reels spinning in a dock, console-style VU).

**Engineering notes:**
- Airwindows processors are compact `processReplacing`-style classes; wrap each in a `DspUnit` with parameter smoothing and double-precision support where available.
- Quality: oversampling option, null tests against the original Airwindows plugins to prove our wrappers are bit-faithful (golden tests).
- Licence compliance: keep the MIT notice and credit Chris Johnson / Airwindows in-app (About) and in `THIRD_PARTY.md`. A [community report](https://forum.hise.audio/user/fotisandstuff/posts) flagged some source headers reading "All rights reserved" despite the MIT statement; before shipping, verify the licence text per file in the Airwindows repo, and consider confirming with the author. Airwindows states [its code is free and open source under MIT](https://www.airwindows.com/everyconsole/), with attribution required.
- Be honest in marketing: "inspired by" analog consoles/tape; don't use UA/Harrison trademarks or claim emulation of their products.

---

## 7. The Drummer (first feature)

Goal: pick a drummer, hit play, hear a band-quality drum part that follows the song, with an interface a beginner understands in 10 seconds.

**UI**
- Drummer region on the timeline (resizable; sections like Intro/Verse/Chorus, per-region settings).
- Editor drawer: **XY pad** (X: simple → complex; Y: soft → loud), **kit piece toggles** (kick, snare, hats, toms, cymbals, percussion), **Swing** slider, **Fills** amount, **Feel** (pushed/pulled/straight), **Follow** (lock kick/snare to a chosen audio/MIDI track), **Style** carousel (Rock, Pop, Funk, Indie, Hip-hop, Latin, Electronic…), and **Drummer** carousel (character presets).
- Touch: XY pad is large, multi-touch friendly (two-finger fine mode), pad and fill buttons sized for fingers.

**Engine**
1. **Pattern library**: hand-authored (by us/CC0) MIDI grooves per style, each with complexity × intensity layers, fill variations and per-bar variation rules.
2. **Groove generator**: picks patterns from the XY position, adds humanisation (velocity curves, micro-timing, ghost notes), tempo-aware, time-signature aware, deterministic seed so playback is repeatable.
3. **Follow mode**: onset detection on the followed track, or MIDI note analysis, to align kicks/snares and adjust density; simple heuristics before anything fancy.
4. **Sound**: multisampled kits (round-robin, velocity layers) through sfizz (SFZ), routed per piece to the channel strip, with per-piece level/pan and bleed-free mixing; free/CC0 or self-recorded kits; kit mix goes through the console/tape engine for glue.
5. **Output**: drummer regions convert to editable MIDI at any time ("Convert to MIDI region") and can be bounced to audio.

**Why first:** it makes a satisfying song in under a minute, exercises the whole stack (transport, sampler, mixer, analog engine, UI polish) and gives the Patreon an immediate "wow" hook.

Content risks: sample licences (use CC0 or record our own; track in `assets/LICENSES.md`), pattern authoring effort (budget real time for musical quality).

### 7.1 Drum content sources (licence-checked for a closed-source commercial app)

**Kits (samples), played through sfizz:**

| Kit | Character | Licence | Use |
|---|---|---|---|
| Virtuosity Drums (Versilian Studios / Karoryfer) | Contemporary jazz, sticks, six mixable mic positions, GM-compatible | CC0 | Yes — primary "natural" kit |
| Big Rusty Drums (Karoryfer) | Oversized 1980s rock kit | CC0 | Yes — rock drummer |
| Swirly Drums (Karoryfer) | Brushes, punk/indie, odd percussion (~4,500 samples) | CC0 | Yes — indie/brush drummer |
| Unruly Drums, Frankensnare (Karoryfer) | Lo-fi / character | CC0 | Yes — colour kits |
| SM Drums | Deeply sampled acoustic kit | Listed as public domain; verify the file in the download | Probably, after checking |
| DRSKit, MuldjordKit (DrumGizmo) | Multi-mic rock / metal | CC BY 4.0 | Yes, with credit in About |
| CrocellKit (DrumGizmo) | Metal | Not confirmed | Check before use |
| AVL Drumkits, Salamander Drumkit | Good general kits | CC BY-SA 3.0 | Avoid: share-alike is a risk for a closed app |

Verify the licence file inside each download before shipping; keep `assets/LICENSES.md`. Electronic kits (808/909 style): synthesize our own or record/commission; don't use sample packs of unclear origin.

**Grooves (the "personality"):**
- **Groove MIDI Dataset** (Google Magenta, CC BY 4.0): 13.6 h, 1,150 MIDI files, 22,000+ bars from 10 drummers (80%+ professional), tagged with style, tempo and an anonymised drummer ID. Real velocity and micro-timing. Use: (a) seed pattern library per style, (b) extract per-drummer "feel" profiles (push/pull per kit piece, velocity curves, ghost-note and fill habits) that become our drummer personalities. Requires attribution.
- Hand-authored patterns on top for arrangement logic (intro/verse/chorus, fills into section changes) and for styles the dataset is thin on.
- Later option: a small learned humanisation model trained on the dataset; start with statistics, not ML.

**Engine reference:** DrumGizmo (LGPL engine) is worth studying for humanisation and multi-mic bleed, but we build our own on sfizz.

### 7.2 Drummer model (validated by ear in the prototype, `tools/drummer/`)
- **One groove, graded.** A drummer's groove is a base phrase of their real playing. *Complexity* thins it: hats and ride lose 16ths then 8ths; kick and snare lose the hits that drummer plays least in their own simple bars. *Loudness* is absolute dynamics (soft taps to full hits) keeping the drummer's accent-to-ghost shape, plus articulation changes at the top (rimshots, crash, looser hats). Picking unrelated performances per slider position did not feel like a scale and was dropped.
- **Moods.** Each drummer gets several base grooves ("moods"); each mood is mapped on the same loudness × complexity scale. More source grooves per drummer = more moods. Base takes are chosen near the song tempo.
- **Kit pieces on and off.** The user can remove any piece (for example no snare) and add pieces the drummer did not play (shaker, tambourine, claps). Removal is a filter on the groove. Added percussion needs its own patterns, generated to follow the groove's subdivision and the same two sliders, and its own samples.
- **Still to build:** fills and section changes, going busier than the base phrase, percussion add-ons, more styles, then the real engine (sfizz) in the app.
- Listening kits: Big Rusty Drums (rock) and Virtuosity Drums (jazz), both CC0.

### 7.3 Amp modelling with TONE3000 (proposed)
Guitar/bass amps use **Neural Amp Modeler (NAM)** captures from **TONE3000** (tone3000.com), played by the NAM core library (MIT) inside our engine, with cabinet IRs. TONE3000 has granted API access (email received); terms summarised here from their published API terms, to be re-checked against the full Design Requirements before building.

- **Licence tier.** Free for independent developers who cross-promote; a **commercial agreement** is required for a company's product, and commercial integrations need TONE3000 **sign-off before public launch or announcement**. MusicBrew is paid (Patreon) and may go commercial, so confirm with TONE3000 which tier applies before announcing.
- **Free tier scope.** Only the OAuth prompt flows (`select_tone`, `load_tone`/`get_tone`) and bounded list endpoints (favorited, downloaded, created, trending, latest). Search and wider endpoints are for commercial integrations or via Device Authorization (to confirm).
- **Branding.** Browsing, search, tone delivery, capture and training must appear to users **as TONE3000, under TONE3000 branding**, with a "Powered by TONE3000" credit; official logo assets only. Not allowed: reselling or sublicensing access, white-labelling, or building a competing tone catalog (so no scraping or caching their catalog for our own search).
- **Auth on Linux desktop.** Start with the publishable key (`client_id`); the player signs in on TONE3000 in the system browser and is redirected back (loopback `http://127.0.0.1:<port>` or a `musicbrew://` URI handler via xdg-open), or use Device Authorization (code shown in-app, typed on a phone). API calls use the player's access token. The secret key never ships in the app.

**What we design in our aesthetic.** Everything that happens *after* a tone is chosen is ours: the amp face (Gain, Bass/Mid/Treble, Presence, Master as brass-capped knobs on a Copper Kettle / Studio White cabinet), the cab and mic picker, pedals, the tuner, and the channel strip. The tone browser itself stays TONE3000-branded: a "Choose a tone on TONE3000" button opening their Select flow, plus a TONE3000-badged shelf of the player's favorited, downloaded and trending tones.

**AI tone assistant (concept).** A chat in the amp panel ("I want a warm, slightly broken-up blues tone like early-70s records"). Within the rules it can: (1) ask a few questions, then open TONE3000's Select flow with that direction, (2) rank and recommend from the player's own favorited/downloaded tones and the trending/latest lists, (3) dial in *our* amp controls, pedals and cab around the chosen capture, and (4) with a commercial agreement, call search directly, shown under TONE3000 branding. It must not imply TONE3000 endorses its picks, must label results as TONE3000 tones, and must not build its own copy of their catalog. The chat model and its costs are a separate decision.

**Before building:** read the full Design Requirements and Cross-Promotional Guidelines; ask TONE3000 (a) which tier MusicBrew falls under, (b) whether an in-app AI that recommends tones from the player's lists, and from search under their branding, is acceptable, and (c) whether amp controls around a NAM capture may use our own visual design.

### 7.4 Drummer kit mixer and percussion (build requirements, confirmed in the preview)
- **Each drummer region plays as separate parts:** kick, snare, hi-hat, toms, cymbals, plus the drummer's percussion. The engine renders each part on its own bus so it can be muted and levelled independently; the parts must sum exactly to the full kit sound when all are at default.
- **Kit piece buttons are real switches:** off mutes that part of the groove (it does not rewrite the pattern). All drum parts default on; percussion defaults off.
- **Per-part volume slider:** a thin, minimalist horizontal slider sits on top of each kit piece button. Desktop profile: it appears on hover or keyboard focus and hides otherwise. Touch profile: always visible. Centre/default = 0 dB, range silent to about +4 dB, double-click (or double-tap) resets to 0 dB. Track uses the theme accent for the filled part; the value shows in dB as accessible text.
- **Levels persist** across Feel pad moves, section changes and drummer changes within a track; they are saved in the project per Drummer track.
- **Each drummer brings their own shaken percussion** (the sixth kit button is named after it): e.g. shaker (alternating down/up strokes on beat and "and"), cabasa (soft and hard rubs, hard on accents), tambourine shake. Recorded, multi-mic, CC0 sources (Virtuosity Drums) to start.
- **Percussion pattern follows the Feel pad:** eighths on the simple side, sixteenths when busier, accent on the off-beat, slight human timing and level variation; each stroke trimmed around its peak and placed with the peak on the grid; softer strokes slightly darker.
- **Percussion level:** sits well under the snare at every loudness level (preview settled on roughly -18 to -11 dB relative to the previous first attempt); tambourine trimmed lower than shaker because it cuts through more.
- **Fills grade with complexity:** each drummer ends a phrase with their own recorded fill (toms included): none on the simple side, a two-beat fill in the middle, a full-bar fill when busy; the fill follows the loudness axis like the groove.
- Reference implementation of the behaviour: `preview/index.html` (Web Audio) and `tools/preview/render_stems.py` (part rendering).


### 7.5 AI plugin chains, built into MusicBrew (decided 2026-11-18, replaces the separate-plugin plan)
MusicBrew has its own version of the Plugsalot concept, inside the app and in MusicBrew's design language: tell the assistant what you're recording and it builds, explains and animates a chain on a console-style rack. It is built only from code MusicBrew may ship under its own licence.

**Taken from Plugsalot (Adin's own code, written only by Adin and AI tools, relicensable):** the catalogue system (raw extraction + human curation that can only narrow upstream ranges), the chain JSON format, the validator (hard limits, one retry with the errors), the AI instructions (guidelines), the AI session and the Gemini/Claude clients (user's own key; hosted Patreon tier later), the input analysis, undoable change lists, and the interaction ideas: the animated "AI kicks in" moment as modules drop into the rack, and the console-like rack itself (ideas and layouts are not copyrightable; artwork is redrawn in MusicBrew's themes). JUCE-based code is ported to Qt. Plugsalot itself stays a separate GPL project; no GPL code is copied in.

**Modules available to the chain engine:**
| Role | Source | Licence |
|---|---|---|
| Console and tape on every channel and bus (always there) | Airwindows Console8 In/Hype/Out, ToTape family | MIT |
| Compression, de-essing, saturation, air, chorus, width | Airwindows ButterComp2, Pressure, DeBess, Tube2, Density, Channel9, Air2, ChorusEnsemble, Srsly2, SweetWide | MIT |
| EQ | Airwindows EQ family (e.g. Baxandall/Pear/Mack EQ); LSP Parametric (LGPL, dynamically linked) as an option | MIT / LGPL |
| Limiting / clipping | Airwindows ADClip, ClipOnly, Pressure | MIT |
| Reverb | Airwindows reverbs chosen by ear (`docs/reverb-selection.md`): core Room, Studio Room, Plate, Big Plate, Hall; character Thick, Messy, Grainy, Cathedral, Galaxy, Bright Plate; situational Chamber, Spacey, Slap. They live in the Brew delay/reverb plugin under friendly names, with Airwindows credited | MIT / ours |
| Delay | Brew delay/reverb plugin (from Plugsalot's Clean Delay); Airwindows TapeDelay2, PurestEcho, Doublelay | ours / MIT |
| Vocals | Adin's Brew plugins: TuneBrew Autotune (`adinwalls/tune-brew`), LevelBrew Vocal Rider (`adinwalls/level-brew`), VoxBrew Harmonizer (`adinwalls/vocal-synth`). Checked 2026-11-18: GPL-3.0 today, written by Adin and AI tools, self-contained DSP engines (TuneEngine/KeyDetect/PhrasePull, LevelEngine, Harmonizer/PitchTracker/PSOLA) with no third-party DSP; only DPF (ISC) and cairo (LGPL) around them. The engines port straight into MusicBrew; the DPF/cairo UI is redrawn in Qt | Adin's, relicensable for MusicBrew |
| Amps | TONE3000/NAM captures (watch CPU) and Airwindows amps/cabs (LeadAmp, GrindAmp, BassAmp, Cabs2); later a Brew amp | MIT / ours |
| Drums | sfizz (BSD) for kits | BSD |

**Brew suite, to develop (our own replacements for the GPL modules we lose):**
- **SpaceBrew** (github.com/adinwalls/space-brew), the delay/reverb plugin: Clean Delay plus 14 Airwindows reverb spaces under friendly names, and 27 factory presets picked by ear in two rounds of auditions, each with Adin's note on what it is for (`presets/factory.json`); the AI chooses a preset by role from those notes and tags. Status 2026-11-19: alpha plug-in (LV2, VST3, CLAP, VST2) working with host controls; its framework-free engine (`src/core/`) is what MusicBrew builds in. Since 2026-11-19 it has its own interface in both themes, and the SpaceBrew repo is linked into this one at `engines/space-brew` (git submodule), ready for the app to compile in once M0 starts; nothing in MusicBrew uses it yet because the app itself has not been started.
- **Tape** to rival Dusk Audio TapeMachine 2 (Airwindows ToTape9 and IronOxide are the starting point).
- **Reverb character:** covered by the chosen Airwindows set (room, studio room, two plates, hall, plus character reverbs), so no separate Brew reverb engine is planned.
- **Amps** to replace Guitarix, light on CPU (NAM can be heavy): Airwindows amps/cabs first, a Brew amp later.
- x42 limiter: not needed (Airwindows clippers/limiters cover it).

**Plugsalot itself** continues as Adin's separate GPL plugin for other DAWs. Whether MusicBrew also offers a bridge to it is no longer needed for the core experience.

---

## 8. Data, testing & performance
- Project bundle `MySong.musicbrew/`: `project.json` + `Audio/` + `Samples/` + `Autosave/`; schema versioned with migrations.
- Import: WAV, FLAC, MP3, OGG, AIFF, MIDI. Export: WAV, FLAC, MP3, OGG, MIDI.
- Tests: unit (tempo math, region ops, serialization), golden audio (offline render vs reference; Airwindows null tests), drummer determinism tests.
- RT safety: sanitizers and an allocator trap in debug audio callback; xrun counter in the UI; stress test harness (32 tracks, strips on all, 256-sample buffer).
- Targets on your machine: 32 tracks with full strips + drummer < 50% CPU @ 256 samples, 0 xruns in a 10-minute soak; cold start < 2 s; UI at 60 fps on both Xorg and Wayland.
- CI: GitHub Actions build + tests + packaging smoke test. Autosave every 60 s, journal recovery.

---

## 9. Roadmap (Drummer first)

| Milestone | Scope | Exit criteria |
|---|---|---|
| **M0 Foundations** | CMake + Qt6 skeleton, CI, PipeWire test, `Walnut & Glow` theme prototype (wood panel, knob, fader, meter, transport), `InputProfile` desktop/touch switch | Window runs on Xorg **and** Wayland; sine plays with no xruns; knob works with mouse and touch |
| **M1 Engine core** | Transport, tempo map, audio tracks, project save/load | Record, loop, save, reopen |
| **M2 Mixer & analog** | Channel strip, bus, Airwindows integration, A/B listening phase | Same recording sounds noticeably better with strip on; null tests pass |
| **M3 Drummer MVP** | Sampler (sfizz), kit, 3 styles, XY pad, fills, region UI | Make a 3-minute drum arrangement in 2 min |
| **M4 Drummer complete** | More styles/drummers, follow mode, convert-to-MIDI, kit mixer | Drummer follows a recorded guitar |
| **M5 Timeline polish & export** | Editing, undo/redo, fades, export, templates | Full song end-to-end |
| **M6 First Patreon build** | Packaging, onboarding, crash reporting, docs | .deb/Flatpak installs on clean Pop!_OS 24.04 |
| **Next** | MIDI/piano roll, loops, LV2/CLAP, amps, touch refinement, automation | |

---

## 10. Licensing & distribution

**Short answer (not legal advice; get a lawyer before the first paid release):**
- *Selling/Patreon-gating GPLv3 software is allowed.* GPL lets you charge for copies and access. The catch: anyone who receives the app also receives GPLv3 rights to the source and may legally redistribute it, so a paywall is a convenience/support/early-access model, not a technical or legal lock. Many projects do this successfully (early builds, support, extras, community).
- *Going closed-source later:* **As sole copyright holder of your own code you can relicense it later** (e.g. release v2 proprietary or dual-license). Limits: (1) versions already released under GPL stay GPL for those who have them; (2) any **outside contributions** must come with a CLA or copyright assignment, or you cannot relicense them; (3) **GPL/AGPL dependencies** force the whole combined work to remain GPL — this is where JUCE (AGPLv3 or paid), Rubber Band (GPL or paid) and Guitarix (GPL) bite.
- *Plan:* keep the dependency tree **permissive or LGPL** (Qt LGPL via dynamic linking, MIT Airwindows, BSD sfizz, MIT Signalsmith Stretch, ISC/MIT LV2/CLAP). Then you can choose GPLv3 now and still have clean options later: closed-source commercial, or dual-license, without paying for JUCE or rewriting.
- **Decision:** private repo, proprietary/closed-source path kept open. No GPL/AGPL or share-alike dependencies or content; permissive, LGPL (dynamically linked), CC0 and CC BY only. CLA for any outside contributions. Keep `THIRD_PARTY.md` (code, fonts) and `assets/LICENSES.md` (samples, grooves).
- Qt LGPL obligations: dynamically link, ship licence text, allow users to relink/replace Qt (easy with Flatpak/.deb), avoid GPL-only Qt modules.
- JUCE, if you ever choose it after all: paid tiers depend on revenue; check current terms on juce.com.

---

## 11. Risks & mitigations

| Risk | Mitigation |
|---|---|
| xruns | Strict RT rules, early soak tests, quantum tuning docs, UI xrun indicator |
| Qt Quick perf in dense views | Custom scene-graph items; profile at M0; avoid heavy QML bindings per frame |
| Wayland quirks (windows, DnD, scaling) | Test both sessions from M0; portals for dialogs; in-window panels |
| Airwindows licence header ambiguity | Verify per-file, credit, consider asking the author |
| Drummer sounds robotic | Real musician-authored patterns, humanisation, A/B review, user feedback loop |
| Sample/kit licensing | CC0 or self-recorded only |
| Scope creep | Roadmap gates; Drummer + record + mix before MIDI/loops |
| Resemblance to UA/Harrison/Apple | Original artwork and names; "inspired by" only |

---

## 12. Next steps
1. Approve revised stack (Qt 6 + custom engine) — see message.
2. Scaffold repo: CMake, Qt6, engine skeleton, CI.
3. M0 prototype: skinned window with transport, knob, fader, meter, touch/desktop profile toggle; PipeWire sine/passthrough test; run on Xorg and Wayland.
4. Start collecting drummer pattern/sample sources and write `docs/dsp-selection.md`.

---

## Decisions log
Notes made while reviewing the preview are design decisions for the real app. They are recorded here (and in the relevant section) so they carry into the build.

| Date | Decision | Section |
|---|---|---|
| 2027-01-01 | **The drummer's notes can be edited.** Adin: "Please keep my musicbrew build going. Through all the steps that it suggested recently." (and earlier: "I also want to edit to drunners midi tracks"). *Edit notes* in the Drummer editor, or a double tap on the drummer's region, opens a grid: a row for each drum of the kit, two bars at a time. Tap to add or take away a stroke, drag it up or down for harder or softer; strokes are drawn where they are really played, a hair off the step. The first change makes that section the person's own: Feel, groove, swing, time and fills then leave it alone (and say so), kit pieces still switch on and off. *Back to the drummer* hands the section back. Splitting and joining sections keeps every stroke. Saved with the song as `ownNotes`; older versions ignore it and let the drummer play. | 4 |
| 2027-01-01 | **MIDI keyboards on the tablet.** Adin: "Please keep my musicbrew build going. Through all the steps that it suggested recently." USB, or Bluetooth once joined in Android's settings; picked up when plugged in, several at once, with the sustain pedal. It plays the selected track; while the big keyboard is open it goes through that, which answers sooner and has Hold and the arpeggiator. | 4 |
| 2027-01-01 | **A take can go on past the end of the song.** Adin: "Please keep my musicbrew build going. Through all the steps that it suggested recently." The song grows ahead of the playhead while something is recorded, and the drummer and the click carry on; afterwards it is as long as what is in it. At most about half an hour at a time. A recording between punch marks is unchanged. | 4 |
| 2027-01-01 | **Share on the tablet.** Adin: "Please keep my musicbrew build going. Through all the steps that it suggested recently." After an export a *Share* button stands beside the message (and in the song menu): a small M4A file, the full-quality WAV, or all the tracks, handed to Android's own list of apps. Nothing but MusicBrew's exports can be read through it. | 4 |
| 2026-12-27 | An **Import** button on both (Adin: "Are we able to import audio and midi files into the mobile app? Also are we able to import midi files into the desktop app?", then "yes go ahead and build the import button for both"). It takes the place of **MIDI** on the desktop and is new on the tablet. It opens the system's own file chooser (the freedesktop portal, with a list of recent files where there is none; Android's chooser on the tablet), several files at once, audio as audio tracks from bar 1 and MIDI as instrument tracks from the playhead's bar. Files are read off the screen's thread. M4A and other kinds are made into a WAV on the way in (Android's decoders; the ffmpeg program on a computer, a recommended package), so the song opens on both. What cannot be read is named, with the reason. Saving now compares files of the same name and size, so a newer export of a part is never mistaken for the old one. | 4 |
| 2026-12-24 | Buttons beside a clip. Adin: "is there a way to copy & paste a midi clip in a track yet", then "yes go ahead and build the clip buttons and repeat". On the tablet a tap on a clip shows Copy, Cut, Paste (at the playhead), Repeat, Split and Delete beside it; with something copied, a tap on an empty stretch offers Paste here, at the nearest bar. On the desktop the same row comes with a right click, and Ctrl+D repeats. Repeat puts a copy straight after the clip and selects it, so asking again loops the part; with snap on it stays in time. It does not cover a clip that is in the way, and a clip is not pasted on top of itself. | 4 |
| 2026-12-24 | Tablet: wider keys on the big keyboard. Adin: "I think the keys should be a bit wider by default." 17 white keys instead of 22 on an 8-inch tablet, and Narrower and Wider buttons (four sizes), remembered. | 4 |
| 2026-12-24 | Tablet: the big keyboard belongs to the song. Adin: "The play instrument window is nice but the top buttons don't match the rest of the UI, also there seems to be no chord system on the Android app. Also if you choose an instrument it doesn't automatically open up in the pay instrument window. Please explain the reason for the songs and play instrument buttons at the top, if it's not necessary I'd rather remove them, and have play instrument become a button next the the instrument selection button next the the smaller keyboard for the track." It had its own sound, tempo and bar, from before the tablet had songs. Now it lies between the bar and the status line, plays the selected track with that track's sound and arpeggiator, and opens by itself when an instrument track is added. Its own Record, Play song, Songs and tempo are gone. Songs is the song's name, now drawn as a button. Several sounds tried in a row are one step of Undo. | 4 |
| 2026-12-24 | Tablet: Chords is a button in the bar; it was a small one over the clips, not seen. Turning the row on in a long song zooms in until a bar can be tapped (both versions). Chords are spelt as their key is written (G♯m in B). | 4 |
| 2026-12-24 | Arrows and signs. Adin: "arrows on the drummer". Android showed blocks for eleven signs that our two fonts lack, so MusicBrew has a small font of its own for them (`tools/fonts/make_symbols.py`). The check on simulated tablets now reports any sign that is not drawn. | 4 |
| 2026-12-24 | The chord row can be turned into notes. Adin: "yes go ahead and build the put on a track button". Four ways: long chords, on the beat, one note at a time, bass notes. On a new Piano (or Bass) track, or, only when asked, in place of the selected instrument track's notes. The right hand takes the nearest position of each chord. One clip for each stretch without a gap, cut at sections. They are ordinary notes from then on and do not follow later changes to the row. | 4 |
| 2026-12-23 | The players made from GuitarSet are dropped. Adin, after the audition page: "I dont think those midi library options are worth it. I chose vet few", "Very few". Nothing from GuitarSet goes in the app; `tools/players/` stays as a record. What plays the chord row, if anything, is open. | 4 |
| 2026-12-23 | The chord row, on the desktop and the tablet. Adin: "Can you show me what the chord row will look like first", "Once the chords are made will they be editable independently?", "yes go ahead and build the chord row". A row between the ruler and the tracks, off until the Chords button (by the zoom buttons) turns it on. Every chord is its own block, half a bar to four bars; a longer one covers what follows, a shorter one leaves a gap, and nothing else moves. Tapping a chord plays it on the piano, past the tracks and never in an export. The seven that fit come from the song's key, or from the chords already there. 99 ready-made progressions; each one tried replaces the last. Copy from the chord's window or by dragging along the row. Undo and saving cover all of it. The chords do not play in the song by themselves. | 4 |
| 2026-12-23 | The buttons that add a track share one "+" and the track list is 26 pixels wider: Suno and most of MIDI had been cut off. | 4 |
| 2026-12-23 | Players for instruments, for both releases. Adin: "find free midi libraries for us to use so we can "play" the instruments. categorising them as we did for drums and have the user choose their player for that instrument and each player has some moods or styles." Bass and keys: no safe human-played library found, so parts are built from the timing and touch of the six GuitarSet guitarists (CC BY 4.0), plus a few public domain songs. Adin picks by ear and names the moods (`tools/players`). Proposed, not yet decided: a chord row above the timeline that every player follows. | 4 |
| 2026-12-23 | Adin: "find free midi libraries for us to use so we can "play" the instruments. categorising them as we did for drums and have the user choose their player for that instrument and each player has some moods or styles." For both the desktop and the tablet. Only libraries with permissive, CC0 or CC BY terms, and with a clear origin (nothing transcribed or scraped from other people's songs). In progress. | 4 |
| 2026-12-23 | Adin, on the Drummer: "the drummer is the first selection, then mood (so moods that aren't available for that drummer do not appear ...), kit remains independently selectable and then the now playing block is filtered to whatever is available after the users selection." No drummer is greyed out any more; the Mood button sits under the drummers and lists only that drummer's moods; choosing one plays its first groove. "a tap on the drum kit name to result in a window opening up for the user to see all available kits with a short description ... the same for now playing": both open a window over the song (`PickList.qml`) that stays open so several can be tried. | 4 |
| 2026-12-23 | Adin: "make the exports go to the synced Dropbox folder if it is set up. Leave the export buttons as they are for now." Exports are copied to Exports inside the synced folder, on the tablet and the desktop; one made without a connection is sent later. Without MusicBrew's own sync, the desktop still copies to the Dropbox app's folder as before. | 4 |
| 2026-12-23 | Adin: "a review of every process and how we can reduce unnecessary processing will help us a lot with the Android build and in general. Although we don't want to lock it down as much as they did with iOS GarageBand." So the rule is to do less needless work, never to take features or track counts away. The screen now unpacks the song's tracks and the effects rack once per change (`Song.qml`, `EffectRack.qml`) instead of once per knob and label; a turned knob announces only its value; clips are drawn again only when they are different ones, and once a zoom comes to rest; the mixer does not follow the song while it is out of sight; the VU dials are drawn once and only the needles move. New screens follow the same rule: read lists through one unpacked copy, and announce the smallest thing that changed. | 4 |
| 2026-12-23 | Adin, on the drummer: "trying to change the "feel" slider causes a brief freeze or it just won't move smoothly." The Feel pad, Swing and Fills now move with the finger at once; what the drummer plays follows ten times a second, and the timeline when the finger rests. Tempo works the same way. | 4 |
| 2026-12-23 | Adin, on tablet recording: "there is a slight delay between the two" (metronome and take). Measured on the take: 11 ms late, steadily; Android does not report that part. Settings, Microphone, "Line up recordings" plays clicks, listens to them, and moves every take after that to the beat. | 4 |
| 2026-12-23 | Songs on the tablet (Adin: "a loaded project struggles to play though, lots of crackle and delay"): the console, tape and reverb code used "long double", which ARM works out in software for every sample; the Android build now makes copies with ordinary doubles (`android/Airwindows.cmake`), same sound to the last bit. Tracks are made side by side on up to four cores (`Crew.hpp`), a song is made 100 ms ahead (50 ms while recording, about 10 ms when the keys or the microphone sound through it), and silent tracks and instruments rest. | 4 |
| 2026-12-23 | Straight after signing in to Dropbox the folders were never listed, whatever the key (Adin: "It still asks me to make a folder with no access to my files"): the request came while the sign-in was still finishing and was dropped. It now waits its turn; the test signs in the way a person does. | 4 |
| 2026-12-23 | If Android remakes the app's window while MusicBrew is still starting, MusicBrew begins again in a fresh process (`MusicBrewApplication.java`). It used to freeze: seen once in nine simulated starts. The Android check now forces it at several moments. | 4 |
| 2026-12-23 | Dropbox setup recommends **Full Dropbox** access, not App folder (Adin: "I want to sync to an existing folder on my Dropbox"): with App folder none of the person's own folders can be seen. An empty top level now explains this. | 4 |
| 2026-12-23 | The settings cog is off-white (Adin: "The settings cog's colour isn't working. How about an off-white?"). It was blue on the tablet because Android swaps some characters for its own coloured emoji. The cog is drawn now, and the arrows use characters that have no emoji. No emoji-capable characters in the interface from here on. | 4 |
| 2026-12-23 | Recording on the tablet (Adin: "go ahead and build recording on the tablet"). The red button records the microphone, or an interface plugged in, onto an audio track; on the instrument screen **Record** keeps what is played as notes, on a track with that sound and arpeggiator, heard through the song while it is recorded. A take is placed by Android's own clock for the speaker and the microphone, not by a guess; `record-test` checks that a recorded click lands on the beat. Android asks for the microphone only when something is first recorded. Hearing yourself through a track needs headphones, or it would howl. Leaving the app or unplugging the input ends a take and keeps it. | 4 |
| 2026-12-23 | The tablet is quick enough to play on: Adin measured about 30 ms on the Alldocube 80E with 0.0.4 ("The keys work better than expected with about an average of 30ms delay"). The AAudio output stays as it is. | 4 |
| 2026-12-23 | Two faults found while comparing the tablet with Pop!_OS, in both: "Export tracks" left out instrument tracks, and the tempo a take was recorded at was forgotten when its song was opened again. Fixed, and `song-test` checks both. The tablet and Pop!_OS now export the same song the same to about -145 dB. | 4 |
| 2026-12-23 | Songs on the tablet (Adin: "go ahead and build opening and playing songs on the tablet"). The Android app is now the studio itself: the same `AppController` and the same screens as on Pop!_OS, in touch mode, so songs, mixer, saving, versions and undo cannot drift apart. Only what Android does differently has its own code: sound output, reading audio files, sounds unpacked from the .apk. Songs come through Dropbox sign-in, or as a .zip or folder brought in by hand; bringing one in never replaces a song. Recording, plugins and Suno are hidden until they work there. All sounds, kits and drummers are included so every song opens as it was made. | 4 |
| 2026-12-23 | Opening a song loses nothing it cannot use. A plugin that is not installed, or audio that cannot be read, used to be dropped from the song at the next save, on Pop!_OS too. It is now kept and written back. | 4 |
| 2026-12-23 | Songs open in the background with a count of what is loaded, instead of freezing the window. | 4 |
| 2026-12-23 | An update download that goes quiet is taken up again where it stopped (Adin: "The update keeps hanging at this point. Must I just be patient. Its been about 6 minutes"). It used to wait for ever. | 4 |
| 2026-12-23 | Android, first real part: a playable instrument (Adin: "yes go ahead and build the playable instrument"). It comes before songs because Android needs its own sound output (AAudio) and everything else depends on how quickly the tablet answers a finger, so the delay is shown on the screen. Twelve sounds to keep the download small, the arpeggiator, Hold, a multi-touch keyboard. Then: opening and playing songs with the mixer and Dropbox; drummers and drawing notes; recording last. | 4 |
| 2026-12-23 | The sound engine clears the processor's AVX registers before each block (`src/engine/AudioThread.hpp`). Other code in the program could leave them in a state that made every sine and exponential up to thirteen times slower on Intel and AMD: an export went from 36 seconds to 5, with the same file as the result. | 4 |
| 2026-12-22 | 27 synths are in the app, chosen by Adin on the old/new page ("Way better"): 24 in the developed version; Strum plate classic, Strum plate worn tape and Soft lead as they were; Warm analog bass 2 and 808 slide dropped. Each note is a synth note with its real instrument baked under it (`tools/instruments/synth_sounds.py`); phaser, ensemble, small amp, tape warmth and width are live stages in `Finish.hpp`. Basses and leads play one note at a time and some slide. The sound list has two halves, Recorded and Synths. | 4 |
| 2026-12-22 | Arpeggiator on every built-in sound, with the patterns Adin approved (up, up and down, octaves, random, two octaves in triplets) plus down and strum; speed and octaves are free. It works from the chord that is held or written, so the clip keeps the chord, and it always plays the same way for the same song. | 4 |
| 2026-12-22 | A click on a panel that lies over the song belongs to that panel only: choosing in the sound list could also select the track hidden behind it. | 4 |
| 2026-12-22 | Adin: "Now let's look into how we can improve these other sounds with additional processing." Taken as the 29 approved synths not yet in the app. Each was developed with what the favourite sounds had: a real recording from the app layered under it, small amp and speaker, tape, phaser, turning speaker, wooden body, breath, slowly moving filter. Recipes in `tools/auditions/develop.py` and `develop_list.py`; an old/new listening page decides which version is built. | 4 |
| 2026-12-22 | 42 new instruments, all chosen by ear by Adin from the auditions (20 sampled instruments, then all 22 organs and layered pads: "These sounds are amazing"). They are made from recordings, note by note, by `tools/instruments/build_sampled.py`; `sounds.txt` is the list the app shows. Notes that hold are looped without a click. Each sound passes a live finishing chain (`src/engine/Finish.hpp`: tone, drive, chorus, compressor, and where it needs them tremolo, tape, a turning speaker, a slowly opening filter), so nothing sounds like raw samples. Its reverb and echo go on the track as a normal SpaceBrew effect, so they can be seen and changed; choosing another sound changes them only if they were left alone. All sounds are levelled to the Piano. The three-way switch became a list, grouped, that stays open while trying sounds. | 4 |
| 2026-12-22 | Sound auditions, what Adin chose. **Sampled instruments**, the ones he likes best ("These sampled sounds sound the best for me", "These vintage samples are my favourite. Love them"): Upright, Felt piano, Bright 80s grand, Electric piano, Electric piano wide, Lo-fi keys, Chapel organ, String section, Slow strings, Plucked strings, Soft horns, Harp, Vibraphone, Marimba, Kalimba, Glockenspiel, Wine glasses, Upright bass, Tenor sax, Flute. No: Studio grand, Vintage FM piano (both), Brass section, the three guitars. **Synths**, round 1: all but Glass keys; round 2 (vintage): Strum plate classic and worn tape, Chords and strum, Big brass pad, Ensemble strings, FM electric piano, FM slap bass, FM brass, FM glass pad, Home keyboard organ, Warm analog bass 2, Wave pad 2, Vintage strings 2; maybe: Strum plate dreamy; no: both Whole machines, Film lead, FM bells, Home keyboard mallet, FM keys 2, Soft lead 2. Round 3 asked for: more like the Chapel organ, and "layered, granular, warm pad sounds". | 4 |
| 2026-12-22 | Built-in synths are developed by audition before any goes into the app (Adin: "I would like to develop the synth sounds further before committing to them"). Bare engine sounds were turned down ("These sounds sound like raw midi sounds"); layered, filtered, driven and spacious versions were liked (19 of 20). Direction: "I really like the vintage Yamaha and omnichord sounds". Sampled instruments are auditioned the same way. | 4 |
| 2026-12-22 | SpaceBrew on a track no longer pushes the signal off centre: the Big warm hall (and slightly Small hall, Concert hall and two others) built up a constant offset that used up headroom. It is taken out of the reverb only; the dry sound is untouched. Found while making the synth audition clips. | 4 |
| 2026-12-22 | A track a computer cannot load stays in the song (Adin: "noticing drummer tracks dont sync over dropbox between computers"): before, a drummer or instrument track whose groove, kit or instrument was unknown on that computer was left out on opening, and the next save, the one on closing included, removed it from the song for every computer. Now it is kept as it was and saved back, and the message says so. Whether this is what happened to his songs is not yet known. | 4 |
| 2026-12-22 | The audio buffer can be chosen in Settings: Small (256 frames, as before), Medium, Large, Largest (Adin, on his Gigabyte Aero 15 laptop: "its crackling but it is very soft"; no dropouts counted, a browser plays cleanly at the system's 1024). It restarts the audio and is remembered. Whether it cures his crackle is not yet known. | 6 |
| 2026-12-22 | Instrument plugins (Adin: "are we able to load external instruments yet? if not lets implement that now. perhaps replace the keys button with the "instruments button. use the same keyboard interface except include the ability to add an instrument"). **+ Keys** is now **+ Instruments**: it still adds a Piano track with the same keyboard strip, which now has **+ Add instrument** beside Piano, Bass and Pad. It lists the LV2 instruments on the computer (no audio input, one or two outputs, a MIDI input); picking one makes it play the track: its window opens (or its knobs, if it has none), its name on the strip opens it again, **Change** picks another, and Piano, Bass or Pad go back to our own. The track's notes, the keyboard on the screen, a MIDI keyboard with its pedal, recording and the piano roll all work the same; the engine hands the plugin each block's notes as MIDI on their samples, and lets go of held notes on stop, a jump or a mute. What it is set to is saved with the song; a song opened where the plugin is missing plays those notes on the piano and says so. One undo step. Not yet: VST3 and CLAP, the song's tempo and position for arpeggiators, messages from the plugin back to its window, more than one instrument on a track. Tested with a small test synth in CI; not yet heard with a real instrument plugin. | 3, 5.1 |
| 2026-12-22 | MIDI files come in as instrument tracks (Adin: "i also need the ability to import external midi tracks if they arent available yet"). **+ MIDI** lists the MIDI files in Downloads, Music, Desktop and Documents, newest first, with a box to find one by name; dropping a `.mid` on the window, or naming it when starting MusicBrew, does the same. Each part (a track of the file, split by channel when one track holds several) becomes an instrument track with one clip of notes, named after the part, coloured as one file, and played by the closest of our sounds (bass programs on the Bass, organ, strings and pads on the Pad, the rest on the Piano; then + Add instrument for anything else). The sustain pedal is written into the notes. An empty song takes the file's first tempo; otherwise the notes keep their beats and start on the bar the playhead is in. One undo step. Not yet: tempo changes inside a file (the song has one tempo), the drum channel on a drum kit, the MIDI file in Suno's zip, exporting MIDI. | 3 |
| 2026-12-22 | Suno stems come in through the files, not Suno's servers (Adin: "we already had a suno integration planned so lets use that interface idea and build the stems importer now. let's make it in a way that makes it easy for me"). Suno has no public API (a partner waitlist since July 2026) and its terms rule out its private endpoints, so MusicBrew never talks to Suno or uses the person's login. It watches one folder (Downloads unless changed in Settings > Suno). A file Chrome downloaded from suno.com (Chrome keeps the address with the file) or names in the form of Suno's stems zip ("0 Song", "5 Drums", "7 Vocals") are offered on a card in the planned assistant's style (4.5): "“Over Again” is ready to add", with the parts listed, **Add to song** and **Not now**; then Play, Undo and Close. The zip is unpacked into a folder beside itself (Python's zipfile, which Pop!_OS always has; unzip if not). One track per stem, vocals first, named after the part and tagged with its instrument, all in one colour; the whole song in the zip is left out but used to hear the key. On an empty song the stems set the tempo, bar lines and key; otherwise they are stretched to the song's tempo (the nearest of the tempo heard, its double and its half) and their first downbeat lands on the bar the playhead is in. They follow later tempo changes and start dry. One step to undo. Dropping a Suno zip or Suno stems on the window adds them at once; **+ Suno** looks for the newest Suno download of the last day. Not yet: the MIDI file in Suno's zip, a folder picker, generating in Suno (waits for its partner API; meanwhile Claude can fetch stems in Adin's Chrome). Not heard by anyone yet. | 4.5, 8 |
| 2026-12-22 | Exports also go to Dropbox (Adin: "Exports on Music Brew also need to go to the Music Brew Dropbox folder."): Export mix and Export tracks still write to `~/Music/MusicBrew/Exports`, and a copy goes to `Dropbox/MusicBrew/Exports` in the Dropbox folder on the computer (the one the song menu's Dropbox choice keeps songs in), or to an `Exports` folder beside the songs when they are kept elsewhere in Dropbox. The Dropbox app does the syncing, as for songs. On by default; Settings > Dropbox turns it off. Nothing happens on a computer without a Dropbox folder | 8 |
| 2026-12-22 | MusicBrew updates itself (Adin: "we need to install OTA on MusicBrew", then "go ahead with option 1"): at start a copy installed from a .deb asks GitHub for the newest release; a newer one with a package for this Pop!_OS is offered in a line above the status bar; Update downloads it, checks size and SHA-256, and installs through pkexec and apt; Restart now starts the new version. A Settings switch turns the check off. Only that one request to GitHub is made. The apt-repository route made ready in 0.1.6 stays dormant. | 12 |
| 2026-12-22 | The Bazzite/Ayaneo build is dropped for now (Adin: "please drop the ayaneo/bazzite build for now, we will pick that up again another time"): releases no longer make or carry the AppImage; the script is kept. | 12 |
| 2026-12-22 | Automation (Adin: "a button on the playhead that opens up a selection of useable parameters to automate. and we can use the usual horizontal line through the track where we add nodes and move them up and down to change the parameter"). Read as: an A button on each track's header opens the list; the chosen control's line is drawn over the track's clips. Volume, Pan, Space, and the effect knobs that are safe to turn from the audio thread (not LevelBrew, VoxBrew, switches or choices). Points in beats and 0..1 of the control's travel, straight lines between, applied once per audio block, playing or stopped; an automated control cannot be set by hand. Not yet: automating the master, the drum kit's mixer or plugins; curves; recording a fader ride. | 8 |
| 2026-12-21 | A double must line up with a lead that is a different voice (Adin: "my goal here is to pull my sung vocal in line with an AI vocal from suno - so it's not my vocal i am tracking with"; on his takes Tight pulled phrases up to 0.4 s early). Found on his files: single moments of two voices compare poorly, and the lead rang on with reverb where his dry take stopped, which dragged the next phrase early. Now: sound is described against the take itself (own loudness, own average colour), the comparison is averaged over 0.2 s either side, staying put is slightly preferred, and only clear onsets paired between the two takes move anything, the shift gliding between pairs. A pair over 100 ms from its neighbours is dropped; a stretch where under 45% of onsets pair is left alone; under 40% overall nothing moves. On his takes: onsets within 20 ms of the lead went from 56% (untouched; old Tight 54%) to 75%. Same-voice test double: 0.6 ms average. Not heard by anyone yet. | 8 |
| 2026-12-21 | Where songs are kept is the user's choice of an ordinary folder (Adin: "I want Dropbox to be a synced folder on the computer so I can sync the project folders etc between computers... It needs to be simple. The folder system used by the saving section of the app needs to be seamless, simply using a Dropbox folder or another folder on the computer, chosen by the user at the start and something that can be changed during the creation of a project."). The song menu shows the folder with **Choose a folder / Change folder**: one click for Dropbox (or another synced folder found in the home folder) or Music, or browse to any folder and make new ones. Songs are saved in and listed from that folder; syncing is left to the Dropbox app. The built-in Dropbox sign-in stays only for computers without the Dropbox app. | 8 |
| 2026-12-21 | Moving the view without moving clips (Adin: "dragging with a mouse over a track drags the track rather than the area and so i am regularly moving tracks by accident. for the mouse we can implement a centre mouse button press to enable the overview drag capability but i dont know how to fix this in touch mode"). Mouse: dragging with the middle button moves the whole timeline, also over a clip, and it glides on when let go. Touch mode (our proposal, for Adin to try): a drag over a clip moves the view like anywhere else; a clip moves, trims or fades only after it has been tapped. Also: every wheel control (tempo, knobs, faders, the track list) now answers a wheel that the desktop reports as a touchpad, which is what Adin's does. | 4.2, 4.4 |
| 2026-12-21 | Notes go in two ways, a MIDI keyboard and drawing with the mouse, and not from the computer's keys (Adin: "We're not going to use a computer keyboard. I don't know anyone that actually uses a computer keyboard... So for number two, it's option A and option C. Drawing notes on with the mouse."); and "a basic piano roll is fine". Built: double-click a clip of notes (or **Draw notes**, which makes an empty clip if needed) and the bottom editor becomes a piano roll: click to add a note, drag to move, drag its end to stretch, a Soft/Hard slider and Delete for the selected note, a 1/4, 1/8, 1/16 grid, and **Fix timing** to pull a loose take onto the grid. | 3 |
| 2026-12-21 | Instrument tracks, first version (Adin: "I do have a MIDI keyboard." and "Yes, piano, bass, and pad is a good start."). **+ Keys** adds a track that plays notes: a sampled Piano (Salamander Grand Piano, CC BY 3.0, credit to Alexander Holm in About and THIRD_PARTY.md), a sampled Bass (Growlybass, Karoryfer, CC0) and a Pad from our own synth. Any MIDI keyboard plugged in is listened to through the ALSA sequencer with nothing to set up, pedal included; a keyboard on the screen plays with the mouse or a finger. R records what is played as a clip of notes (placed where it was heard: the output delay is taken off), and the clip moves, trims, splits, copies and saves like an audio clip. Notes are kept in beats, so they follow the tempo. (Answered the same day: see the row above.) | 3 |
| 2026-12-12 | Time-stretching, first version (one of the two "big ones"; Adin: "go ahead with all of it"): audio can follow the tempo. Takes recorded in a song follow by default; imported files do not (a reference song must not be altered) unless **Follow tempo** is switched on for the track in the Effects bar. On a tempo change the audio first stays where it is in time, and 0.45 s after the tempo settles the following clips are re-timed with Signalsmith Stretch (pitch unchanged) and return to their bars. The original take is kept and every re-timing starts from it; the song file stores the take and the rate. Measured: length exact, pitch unchanged, beat spacing within 0.5 ms, 3 minutes of stereo in about 2.3 s. Not heard by me. Not yet: stretching by hand, a tempo that changes within the song | 4, 9 |
| 2026-12-12 | Bazzite and the Ayaneo get an AppImage: one file with Qt and everything else inside, PipeWire taken from the system. Built from the Pop!_OS 24.04 release build and attached to each release. Chosen over Flatpak because it can be built and started in the release build with no store or runtime to download. Not yet run on Bazzite | 9 |
| 2026-12-12 | Fills follow the style: in a hip-hop or pop groove the drummer now plays their own fill from that style instead of their rock one. Where the dataset has no recorded fill for a drummer in a style, the fill is the busiest bar of their own grooves in that style (most snare, tom and kick hits in the last two beats). Rock is unchanged. Not heard by me | 5 |
| 2026-12-12 | Versions can be named: a Name button on each row of the VERSIONS list takes a short note ("before the bridge rewrite"), shown in place of the time. Notes live in the song's version-names.json | 6 |
| 2026-12-12 | Adin: "please add a 'don't save' option for closing an existing project". Changed: closing a named song with unsaved changes no longer saves silently; it asks Save and close (one click, saved under its name), Don't save, or Cancel, the same as a new song. This replaces the 2026-12-11 save-on-close without asking | 6 |
| 2026-12-12 | Adin (screen recording): dragging a clip's edge squeezes the whole wave picture into the new width, so you cannot see where the crop lands. Fixed: while an edge is dragged the wave keeps its place and scale and the region's edge crops it, so what you see is what the trim keeps | 4 |
| 2026-12-11 | Adin, on auto-save at close: "perhaps we need to build a way to revert to older saves. the daw i used to use had unlimited memory of previous versions - like snapshots". Built: every save of a song (Save, Ctrl+S, the save on close) also keeps a copy of the song file in the song's Versions folder, named by its time; none is ever removed. The song menu has a VERSIONS list beside OPEN, newest first; two clicks go back to one. Unsaved work is saved as a version first, and going back never deletes later versions. Audio is not copied again: the song's Audio folder only grows, so every version finds its takes | 6 |
| 2026-12-11 | Adin: "have an auto save on close for existing songs". Built: closing the window saves a song that already has a name, without asking, and closes. Only a new, unnamed song with work in it still asks (Save and close, Don't save, Cancel); a named song asks too if the save fails | 6 |
| 2026-12-11 | Adin: "add the option to NOT save a project… make sure we save existing projects but have the option to close empty projects without saving". Built: closing the window with unsaved work opens the song menu with three buttons: Save and close (a song that already has a name is saved under it in one click; a new one asks for a name), Don't save, and Cancel. A song with no tracks, or with nothing changed since it was saved or opened, closes without asking | 6 |
| 2026-12-11 | Adin: "we need two amps… just the front of the cabs side by side with light bars beneath each to depict how hard they are being pushed when the user toggles the blend knob. And then the bars burn hotter as the user turns the drive knob." Built: AmpBrew shows two cab fronts beside the knobs (tweed guitar amp with striped cloth, black bass amp with silver cloth), drawn as our own with no maker's name. The light bar under each is as long as that amp's share of Blend, its colour burns hotter as Drive rises, and it glows with the playing | 6 |
| 2026-12-11 | Adin: scrolling with the mouse wheel does not work when hovering over the track area. Fixed: the wheel over the track names scrolls the tracks, as it already did over the timeline; the TRACKS bar with + Drummer and + Audio now stays on top while tracks scroll under it | 4 |
| 2026-12-10 | Adin: "we need a randomiser button for the drum machine - it picks a player, drum kit and groove at random". Built: a Random button beside Sections in the Drummer editor. It picks the player first, then one of their grooves, then a kit other than the current one; it keeps to the Mood filter when one is set; one press is one undo step | 6 |
| 2026-12-09 | Adin: no time to audition hip-hop and pop; "reduce it at your discretion to 50 grooves and implement it - I will comment and make changes as I use MusicBrew". Done: 35 hip-hop and 15 pop from the 62 candidates (dropped near-copies from the same take, one tom groove, one all-ghost-note take, one that rushes), filed under six moods named by tempo (Hip-hop slow jam / head nod / bounce / double time, Pop ballad / upbeat); same eight drummers, no new cards; picking a hip-hop groove suggests the 808 kit. Choices and reasons are in tools/drummer/audition/hiphop_pop_ratings | 6 |
| 2026-12-09 | Adin: set up a .deb release process on GitHub and move away from the terminal testing phase; MusicBrew is Pop!_OS exclusive for now "so that we can keep the user experience tight and testing focussed"; a very user-friendly README with a simple setup guide. Done: install rules and a .deb (CPack) with launcher entry and icon; the program finds its kits beside itself when installed; GitHub Actions workflow builds, tests and attaches the .deb when a version tag (v0.1.0) is published; docs/RELEASING.md; README rewritten for users. Needs Adin once: the ENGINES_TOKEN secret, because three engine repositories are private | 10 |
| 2026-12-01 | Adin: the amp sound to aim for is the heavily saturated, bassy vintage overdrive of Lizzy McAlpine's "Pushing It Down and Praying": by his research, two small valve amps panned in stereo (a vintage Japanese bass amp and a small guitar amp) with a slight slapback delay on one side so they pull against each other. Decided: build our own amp (AmpBrew) and not NAM captures or TONE3000 (their catalogue cannot be redistributed and paid products need an agreement); NAM stays an option if a real rig is ever captured. Built, first version, unheard: AmpBrew in a seventh rack slot before the EQ, two voices (guitar amp, bass amp) at four times the sample rate, knobs Drive (level-matched), Blend, Tension (0 to 150 ms), Tone, Width, Level. Adin: "add a tweed amp frame around the knobs for a nice vintage amp vibe": tweed cabinet and brown grille cloth drawn procedurally. Adin: "create an AmpBrew logo in the old Fender style in its place": a chromed 1950s-style nameplate reading AMPBREW in our own lettering, top centre of the cabinet (the period badge shape only; Fender's name, script and wording are not used) | 7.3 |
| 2026-11-27 | Adin: "Do everything except the big ones" (time-stretching, instrument tracks and amps stay for later). Built: full undo and redo of nearly every action (100 steps, one drag is one step); autosave every 30 s to a recovery copy that opens by itself after a crash; De-ess knob in the EQ (our own split-band de-esser; Airwindows DeBess was tried and dropped as unpredictable); Loud knob on the master (ClipOnly2 clipper after the fader, with a lamp); SpaceBrew echo Sync to the song's beats; takes stacked on one clip with a switcher; punch in over a range drawn on the ruler with one bar of pre-roll; Record from (input choice) with a level bar in Settings; song sections for the Drummer, each with its own Feel and a fill into the next; Brush stir on the Swirly kit. Hip-hop and pop grooves are waiting on Adin's audition (62 candidates, same Keep / Maybe / Skip page as rock) | 5, 6, 7, 9 |
| 2026-11-26 | Five slices in one day (Adin: go): split a clip at the playhead (S); fades by dragging a clip's top corner, with an automatic 3 ms fade on any cut edge; timeline zoom with sideways scrolling that follows the playhead (the song is never drawn wider than 12000 pixels); an EQ in the rack between VoxBrew and the compressor (Airwindows EQ: Low cut, Low, Mid, High, Output; band positions measured, not taken from its labels); Export tracks, every track as its own file from the song's start | 4, 7.5 |
| 2026-11-22 | Adin: keep the two DrumGizmo kits; the credit goes in an About screen. Built: Settings > About and credits, with the user's own obligation (crediting DrumGizmo.org on music released with Muldjord or DRS) highlighted at the top, then every credit a licence requires (DrumGizmo, the Groove MIDI Dataset, Airwindows, Signalsmith, the fonts, Qt and the other libraries) and thanks for the public-domain sources. Keep it in step with THIRD_PARTY.md | 10 |
| 2026-11-22 | Three more kits (Adin): Unruly Drums (Karoryfer, CC0, lo-fi), MuldjordKit 3.0 and DRSKit 2.1 (drumgizmo.org, CC BY 4.0). All seven kits are now matched to -27.5 dB on the drummers' grooves with each part within about 2 dB of Big Rusty's balance. **The two DrumGizmo kits carry a credit requirement that passes to MusicBrew's users:** music released with them must credit "Drum samples provided by DrumGizmo.org" wherever credits are given. The app says so when either kit is chosen; it must also go in the About screen and the lawyer's review. Stand-ins in Muldjord: hardest snare hits for the rimshot, softest closed hats for the pedal | 7.1, 10 |
| 2026-11-22 | Fourth kit: Swirly Drums (Karoryfer Samples, CC0; licence re-read in the download and shipped beside the kit), a small kit played with brushes. Dry close microphones only. Loudness matched to Big Rusty (-27.5 dB); per-drum gains bring each part within about 2 dB of Big Rusty's balance, a large correction (the dug-in snare stroke came down about 12 dB, toms up about 11 dB, cymbals up about 8 dB), so this kit most needs Adin's ears. Stand-ins: the brush dug in for the rimshot, the snare's edge for the side-stick, the splash for the second crash, the ride's hardest strokes for its bell. Not used yet: the brush stirs (swirls), which the drummers' grooves have no notes for | 7.1 |
| 2026-11-22 | Third kit: Virtuosity Drums (Versilian Studios, CC0; licence file re-read in the download and shipped beside the kit). Mixed from its kick, snare, overhead, mid and room microphones. Loudness matched to Big Rusty on the drummers' grooves (both -27.5 dB); hi-hat and cymbals raised about 5 dB so its balance sits within 2 dB of Big Rusty's, the balance Adin approved by ear. It has two toms and one crash: the low tom struck off-centre is the middle tom, the flat ride crashed is the second crash. Next in line: Swirly Drums (brushes) | 7.1 |
| 2026-11-22 | Settings menu and Dropbox (Adin's choices): a gear opens one Settings panel (look, profile, snap, Dropbox). Dropbox is built-in sign-in (OAuth with PKCE, the code pasted from Dropbox's page; needs MusicBrew's own app key), a folder chosen inside the user's Dropbox, and automatic sync: up on save, down when changed elsewhere, and both versions kept when a song changed in two places. Nothing is deleted in Dropbox. Tested against a stand-in server; Adin tests the real service first on a throwaway song. Sign-in is stored in a user-only file, not the keyring (to revisit) | 4, 8 |
| 2026-11-22 | Faders, knobs and sliders must move with the first pixel of a mouse drag (Adin: the mixer fader felt like it had resistance). Cause: the toolkit's default 10-pixel drag threshold. Now 0 for the mouse profile, 4 pixels in Touch so a resting finger does not nudge a control | 4 |
| 2026-11-22 | **Guiding line (Adin):** simplicity of use without giving up too much of the professional features. MusicBrew should be the tool beginners gravitate to and professionals love, because it is a fun way to do what a complicated DAW like Ardour or Bitwig does. Use this to settle every "how much control do we show" question | 1 |
| 2026-11-22 | TuneBrew: the Natural / Classic pair is replaced by one **Robot** lamp, off by default (on = Classic, the stair-step effect). Checked: on a held note Classic and Natural-with-knobs-at-zero tune identically; they differ only in that Classic follows the raw pitch and so steps between notes | 7.5 |
| 2026-11-22 | TuneBrew in MusicBrew must be easy (Adin): one **Tune** knob that moves all the others along their own curves, harder as it goes up, with the other knobs visibly turning so the user learns what they do; a **Pull** knob (phrase pull over the whole track) that the Tune knob also raises towards the top. The human knobs keep their direction (0 = hardest tuning, least natural): Adin confirmed that reads correctly. Half way on Tune is TuneBrew's own defaults | 7.5 |
| 2026-11-22 | Vocal doubles (Adin, in place of Waves Sync Vx): a feature of a track, not a plugin. A vocal track gets a **+ Double** button; a sub-track appears under it that stays in time with the lead, and more can be added. No pitch system beyond TuneBrew on each double. The UI must stay simple: one four-way choice (Off, Loose, Tight, Locked). Built: our own comparison (spectral shape and onsets, time warping within 0.6 s, a trust measure so differing lines are left alone) and re-timing with Signalsmith Stretch (MIT). To be tuned over several rounds with Adin's own lead and double recordings | 4, 7.5 |
| 2026-11-21 | SpaceBrew as a built-in track effect (Adin): fifth rack slot, last in the chain, with its own space (the 27 presets), Reverb amount, and the Clean Delay as Echo (Time, Repeats, level, Ping-pong). The shared Space send in the mixer stays as it is | 7.5 |
| 2026-11-21 | TuneBrew built in (Adin): fourth rack slot, order LevelBrew → TuneBrew → VoxBrew → Compressor. Its own engine (linked repository); controls shown: Retune, Amount, Flex, Humanize, Vibrato, Slides, Natural/Classic. Its key follows the song's key (chromatic until one is known). Left out for now: phrase pull, transpose, reference pitch, its own key learning | 7.5 |
| 2026-11-21 | Copy and paste of clips (Adin): Ctrl+C / Ctrl+X on the clicked clip, Ctrl+V pastes at the playhead onto the selected audio track (or the clip's own track if a Drummer is selected). Covered by undo | 4 |
| 2026-11-21 | Compression and LevelBrew built in (Adin). The rack has three fixed slots in signal order: LevelBrew (rider) → VoxBrew → Compressor; no reordering. LevelBrew uses its own engine (linked repository) and reads the track's clips offline, re-reading when they change. The compressor is Airwindows Pressure4 with three knobs (Squeeze, Speed, Output), loudness matched like Drive, and a gain-reduction meter | 6, 7.5 |
| 2026-11-21 | Playhead default (Adin): stopping (Space) puts the playhead back where playback or the take started. Clicking the ruler while playing moves that return point; Return still goes to the start of the song | 4 |
| 2026-11-21 | Key detection (Adin): the first long file dropped also sets the song's key, shown in the display; every VoxBrew follows the song's key. Because the answer is often ambiguous, the four most likely keys are kept and K (or a click on KEY) steps through them by ear; Shift+K listens again; setting the key on VoxBrew by hand sets the song's key | 5, 7 |
| 2026-11-21 | Adin: keep the gap before bar 1 (the file stays at the song's start so exports line up with the collaborator's file) and fix snapping instead: a moved clip goes in whole grid steps from where it was, not edge-to-line. Ctrl+Z is now a general undo for recordings, moves, trims, deletes and tempo matches. Saved songs can be deleted from the song menu (second click confirms; goes to the wastebasket; not the open song) | 4, 9 |
| 2026-11-21 | Tempo from file and snap (Adin): the first long file dropped on an empty song sets the tempo (to 0.01 BPM) and the bar lines from its beat; [ ] move the bar lines by a beat, { } by 5 ms, T re-runs it on the selected track. The click, count-in, ruler, bar counter and Drummer follow the moved bar lines. Clips, trims and the playhead snap to the grid, Shift places freely, G toggles. A tempo change keeps audio clips where they are in time (no stretching yet) | 4, 5 |
| 2026-11-21 | Clip editing, first step (Adin: needed for the vocal test): audio clips can be dragged in time and onto another audio track, trimmed at both edges without losing audio, and removed with Delete. No snapping, splitting or undo yet | 4, 9 |
| 2026-11-20 | Vocal session over a finished track (Adin, urgent, for a collaboration): a dropped file loads whole and the song is as long as its longest track (16 bars minimum), the timeline always fits the whole song; live monitoring of the input through a track and its effect (IN button, one track at a time, off by default); Export mix writes what you hear to a WAV (solo tracks to export stems); Ctrl+Z removes the last take; long imported files start with no reverb send | 5, 9 |
| 2026-11-20 | Drive is Tube only (Airwindows Tube2); Channel9 and Density2 dropped and removed from the source. Adin: "tube gives a realistic warmth and air to the mix". No Drive type selector | 6 |
| 2026-11-20 | Electronic drums, step 1: an 808-style kit synthesised by our own script (no third-party samples), level-matched to Big Rusty, and a kit chooser in the Drummer editor; the kit is saved with the song. Step 2 (hip-hop and pop groove auditions) still to come | 8 |
| 2026-11-20 | Knobs, faders and sliders must glide in one continuous drag. Cause of the stepping: the track lists were rebuilt on every value change, which cancelled the drag. Lists now keep their controls alive | 4 |
| 2026-11-10 | Name: MusicBrew. Closed-source path kept open; private repo; permissive/LGPL/CC0/CC BY dependencies only | 10 |
| 2026-11-10 | Qt 6 + own C++ engine; Wayland and X11; desktop and touch profiles | 5, 4.4 |
| 2026-11-10 | Wood side strips on left and right only, wider; no top/bottom frame | 4.3 |
| 2026-11-10 | Record button: translucent plastic, glows red when armed, flashes while recording | 4.3 |
| 2026-11-12 | Themes locked: Studio White (light) and Copper Kettle (dark), each kept as designed; no Auto mode | 4.3 |
| 2026-11-11 | Drummer: one groove per mood, graded by loudness and complexity; moods per drummer | 7.2 |
| 2026-11-18 | Font: Red Hat Display for UI; Share Tech Mono for the counter and readouts | 4.3 |
| 2026-11-18 | Drum parts mixable: per-part buses, kit switches mute, hover volume slider on each kit button | 7.4 |
| 2026-11-18 | Phrase-end fills graded by complexity (toms showcased) | 7.4 |
| 2026-11-18 | Percussion per drummer (shaker, cabasa, tambourine), quieter in the mix, follows the Feel pad | 7.4 |
| 2026-11-18 | One assistant: right-panel tab, transport button, shortcut and contextual Ask buttons; results as cards | 4.5 |
| 2026-11-18 | Assistant button is icon-only (chat bubble); shortcut shown as hover tooltip; touch users get a helper entry in the menu | 4.5 |
| 2026-11-18 | MusicBrew stays closed-source-capable; Airwindows console and tape built into every channel | 6, 7.5 |
| 2026-11-18 | AI plugin chains built into MusicBrew (Plugsalot concept, Adin's own Plugsalot code + Airwindows + Brew plugins, MusicBrew design); replaces the separate-plugin plan | 7.5 |
| 2026-11-18 | Reverb set chosen from Airwindows auditions (5 core, 6 character, 3 situational); no separate Brew reverb engine | 7.5 |
| 2026-11-19 | SpaceBrew alpha: 27 factory presets from round 2 auditions; engine shared with MusicBrew | 7.5 |
| 2026-11-19 | M0 app skeleton built: Qt 6.4 window in both themes, engine transport + metronome on PipeWire (256 frames), touch profile switch; awaiting Adin's test on Xorg and Wayland | 9 |
| 2026-11-20 | VoxBrew in MusicBrew stays simple: automatic harmonies only. No external MIDI for its voices for now (Adin); the MIDI and written-notes modes are not planned here | 7.5 |
| 2026-11-20 | How effects appear: a track's effects live in a rack in the bottom editor (the Drummer's place, for audio tracks): slots on the left, the open effect's controls on the right as a faceplate of modules; the mixer strip shows a small lit tag. Built-in Brew engines get a native panel; a hosted external plugin would take the same slot with generated controls and a button for its own window. Drive, Tape and Space are part of the console, not rack effects. First effect: VoxBrew, built in from its own engine (Auto harmonies; MIDI and Notes modes wait for MIDI tracks), with its latency compensated by reading the track early | 7.5 |
| 2026-11-20 | Drive (saturator) added alongside tape, which stays: a small knob beside a smaller Tape knob on each channel with a light (green clean, yellow starting to saturate, orange audible, red strong), and on the master a knob beside a glowing valve in an old panel-meter bezel following the same colours. Level is matched automatically. Master defaults: Drive off, Tape 30%. The saturator is still being auditioned (Tube2, Channel9 Neve/API/SSL, Density2), switchable from the master section | 6 |
| 2026-11-20 | The mixer's master fader is the only overall level control (confirmed by Adin; none in the bottom bar). Level ladders end level with the bottom of the fader slot, clear of the name labels | 4 |
| 2026-11-20 | Recording: one-bar count-in, take starts at the playhead (click the ruler to place it), ends at stop or the end of the 16-bar cycle; input opened only while recording; no software monitoring; latency compensated from PipeWire's delays plus one buffer | 9 |
| 2026-11-20 | Analog path built: Airwindows Console8 channel on every track and Console8 bus on the mix, ToTape8 per channel (off by default) and on the master (30%), SpaceBrew as the one shared reverb with a send per track; a single Analog switch bypasses console and tape for comparison. About 2% of a core per track with tape | 6 |
| 2026-11-20 | Mixer screen ("Model 8 console"): channel strips with Space, Tape, Pan, fader, ladder meter and masking-tape names; master with needle VU meters, tape reels that turn, the Space display and a master fader (the master level lives here, not in the bottom bar) | 4 |
| 2026-11-20 | Side strips are cut from CC0 photographs: real ash veneer (Poly Haven) graded to Studio White's cream, and real smudged copper (ambientCG) graded to Copper Kettle's copper with the sheet's highlight added. Scripts in tools/textures/ | 4.3 |
| 2026-11-19 | Saving and opening songs: a song is a folder `<name>.musicbrew` (project.json, version 1, plus Audio/ with copies of its audio files) in ~/Music/MusicBrew. No file dialogs: a song menu under the song's name saves by name and lists saved songs; risky actions ask for a second click. Grooves are stored by their stable id | 8 |
| 2026-11-19 | Tempo and Volume knobs removed from the bottom bar, which is now a slim status line. Tempo is set on the BPM in the display (drag, scroll, double-click for 120); levels are set on the tracks, with the master fixed at unity until a master control is designed | 4 |
| 2026-11-19 | Adin preferred the earlier editor (drummer cards, Feel pad, Kit Pieces with sliders, Now Playing with groove stepper, Mood dropdown), so it is restored with a narrower Feel pad. Added beside it: Half / Normal / Double time, a Swing knob (the groove's own feel up to a full shuffle) and a Fills knob (none, short, full bar, every 4 bars); fills no longer depend on complexity. Tempo stays with the project | 7.4 |
| 2026-11-19 | No tempo or volume in the Drummer editor: the project sets the tempo (a new Drummer no longer changes it) and the track's fader sets the level; Kit Pieces are on/off buttons only | 7.4 |
| 2026-11-19 | Drummer editor revised with Adin: the drummer is a dropdown in the editor's header showing just the one playing; moods and grooves are single-column scrolling lists; Kit Pieces keeps a button and a volume slider for each part, as in the first design | 7.4 |
| 2026-11-19 | Drummer editor back to the first design Adin liked (drummer cards, Feel pad, Kit Pieces with a volume slider above each, Now Playing). To fit, the moods became a dropdown filter in the editor's header and the groove list became a ◀ ▶ stepper in the Now Playing display; the kit mixer moved from the bottom bar into Kit Pieces | 7.4 |
| 2026-11-19 | Percussion per drummer in the app: shaker (Maya, Jules, Kai), tambourine (Rio, Sam, Theo), cabasa (Nina, Dex), from Virtuosity Drums (CC0). Off until switched on in the Drummer editor; eighths when simple, sixteenths when busy, triplets in a shuffle; follows the groove's own swing and the loudness; each stroke stops the one before; about 14 dB under the kit, with its own kit-mixer channel | 7.4 |
| 2026-11-19 | Rock auditions finished (219 of 221 kept). Drummers stay grouped by the dataset's drummers, named Maya, Jules, Rio, Nina, Sam, Dex, Theo and Kai (drummer 4 had one keeper and is left out). Adin's mood names are life-and-fun labels, so they work as a filter across all drummers and as the grooves' names, not as a per-drummer setting. M3: the Drummer in the app (drummer, mood filter, groove list, loud/busy pad, own fills; grading matches the prototype hit for hit) | 7.2 |
| 2026-11-19 | M2 drum sampler built: Big Rusty Drums packed to a 7 MB kit (close + overhead mics premixed per hit, 3 to 6 velocity layers, 2 to 3 round robins); sample-accurate hits that follow the tempo; hi-hat choke; tails ring out after stop; kit mixer with five channels (Kick, Snare, Hi-hat, Toms, Cymbals) in the bottom panel. Separate microphone faders (close / overhead / room) are left for later since the mics are premixed | 7.4 |
| 2026-11-19 | M1 engine core built: audio tracks with regions, per-track fader (unity at 0.8, cubic law) / mute / solo / meter, file loading via libsndfile + libsamplerate (both permissive), drag-and-drop import, drum demo. Song state is an immutable snapshot swapped lock-free into the audio thread. Audio does not time-stretch yet | 9 |
| 2026-11-19 | Feedback on M0: UI too flat versus the mockups (depth pass started: shadows, recessed LCD, domed buttons, procedural wood and copper); side strips must look like real wood (photographic or better procedural texture, still to do); bottom panel height is fine since it will fill up | 4.3 |
| 2026-11-18 | Develop a Brew suite to replace GPL modules: delay/reverb (own repo), tape, amps; explore Airwindows reverbs | 7.5 |
| 2026-11-18 | Moved the project to github.com/adinwalls/MusicBrew | — |
| 2026-11-18 | Amp modelling via TONE3000 (NAM) with our own amp face and an AI tone assistant, pending their terms | 7.3 |
