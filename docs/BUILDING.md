# Building and running MusicBrew

**Just want to use MusicBrew?** Install the `.deb` from the Releases page: see the [README](../README.md).
This page is for building it from source. Making a release is in [RELEASING.md](RELEASING.md).

Tested on Ubuntu 24.04, the base of Pop!_OS 24.04 (Qt 6.4, PipeWire 1.0). Sections 1 to 3 are for Pop!_OS and
Ubuntu; for the Ayaneo or any other Bazzite machine, go to [Bazzite](#bazzite-ayaneo-and-other-handhelds).

## 1. Install what it needs (once)

```bash
sudo apt install build-essential cmake ninja-build pkg-config \
  qt6-base-dev qt6-declarative-dev qt6-wayland libpipewire-0.3-dev \
  libsndfile1-dev libsamplerate0-dev liblilv-dev lv2-dev libx11-dev libasound2-dev \
  qml6-module-qtquick qml6-module-qtquick-window qml6-module-qtquick-shapes qml6-module-qtqml-workerscript
```

`ffmpeg` is optional: with it, M4A files can be imported.

## 2. Get the code and build

First time:

```bash
git clone --recursive https://github.com/adinwalls/MusicBrew.git
cd MusicBrew
cmake -S . -B build -G Ninja
cmake --build build
```

**Every time you update** (three commands, in this order):

```bash
git pull
git submodule update --init --recursive
cmake --build build
```

The middle command fetches SpaceBrew, VoxBrew, LevelBrew and TuneBrew, which live in their own repositories and are
linked into this one.
If you forget it, the build stops and prints the command to run.

## 3. Run

```bash
build/musicbrew --demo              # a Drummer track: Dex on Big Rusty Drums, with the Drummer editor open
build/musicbrew --demo-stems        # four recorded drum stems as plain audio tracks (fixed at 110 BPM)
build/musicbrew song.wav take.flac  # or open your own audio files, one track each
```

You can also drag audio files (WAV, FLAC, OGG, AIFF, MP3) from the file manager onto the window,
or press **Add a Drummer** on the empty screen (the kit takes a few seconds to load the first time).

Keys: **Space** play / stop, **Return** back to the start, **M** metronome, **R** record, **X** mixer.

Other options: `--theme light` or `--theme dark`, `--touch`, `--no-audio`, `--play`,
`--screenshot file.png`, `--quit-after 5000`.

To force a display type: `QT_QPA_PLATFORM=wayland build/musicbrew` or `QT_QPA_PLATFORM=xcb build/musicbrew`.
On Pop!_OS 24.04 (Qt 6.4) MusicBrew starts through X11 by itself, because Wayland on COSMIC gives an empty,
flickering window with that Qt. On 26.04 it uses Wayland.

## Bazzite (Ayaneo and other handhelds)

*Paused (22 December 2026): releases no longer carry the AppImage for Bazzite and the Ayaneo. It will be picked up
again later; the script that made it is still in `tools/packaging/make_appimage.sh`. Until then the only way onto
Bazzite is to build it yourself, below.*

### Build it yourself

Bazzite's system is read-only, so nothing is installed onto it. MusicBrew is built and run inside a **Distrobox**: a
small Fedora container that shares your home folder, screen and sound with the system. Distrobox comes with Bazzite.
Do all of this in **Desktop Mode**, in a terminal (Ptyxis or Konsole).

*Not yet tested on a Bazzite machine: these steps were written from Bazzite's and Fedora's documentation. Tell me
the exact message if any step fails.*

### Build (once)

1. Make the container and step inside it. The first time takes a few minutes while it downloads Fedora.

   ```bash
   distrobox create --name musicbrew --image registry.fedoraproject.org/fedora:latest --yes
   distrobox enter musicbrew
   ```

   The prompt changes to show `musicbrew`. Everything in steps 2 to 4 is typed inside it.

2. Install what the build needs (inside the container; this does not touch Bazzite itself):

   ```bash
   sudo dnf install -y git gcc-c++ cmake ninja-build pkgconf-pkg-config \
     qt6-qtbase-devel qt6-qtdeclarative-devel qt6-qtwayland \
     pipewire-devel libsndfile-devel libsamplerate-devel alsa-lib-devel
   ```

3. Sign in to GitHub (the repository is private). Still inside the container:

   ```bash
   sudo dnf install -y gh
   gh auth login
   ```

   Choose **GitHub.com**, **HTTPS**, **Yes** (authenticate Git), **Login with a web browser**. It shows a code:
   open `github.com/login/device` on any device where you are signed in to GitHub, type the code and approve.
   You only do this once. (If `git clone` ever asks for a username, press Ctrl+C and do this step.)

4. Get the code and build it. It lands in `MusicBrew` in your home folder.

   ```bash
   cd ~
   git clone --recursive https://github.com/adinwalls/MusicBrew.git
   cd MusicBrew
   cmake -S . -B build -G Ninja
   cmake --build build
   ```

5. Leave the container with `exit`.

### Load (run it)

From a normal terminal (outside the container):

```bash
distrobox enter musicbrew -- ~/MusicBrew/build/musicbrew --touch
```

`--touch` starts in the Touch profile; leave it off for mouse and keyboard. Add `--demo` to start with a Drummer.

To get an icon in the application menu instead of typing that, run this once (outside the container):

```bash
mkdir -p ~/.local/share/applications
cat > ~/.local/share/applications/musicbrew.desktop <<EOF
[Desktop Entry]
Type=Application
Name=MusicBrew
Comment=Make a song
Exec=distrobox enter musicbrew -- $HOME/MusicBrew/build/musicbrew --touch
Terminal=false
Categories=AudioVideo;Audio;
EOF
```

MusicBrew then appears in the menu under Multimedia. To start it from **Game Mode**, find MusicBrew in the menu in
Desktop Mode, right-click it and choose **Add to Steam**; it then shows under Non-Steam games.

### Update

```bash
distrobox enter musicbrew
cd ~/MusicBrew
git pull
git submodule update --init --recursive
cmake --build build
exit
```

The same three commands as on Pop!_OS, run inside the container. Then load it as above.

### If something goes wrong on Bazzite

- **No sound, or "Audio off" in the corner:** MusicBrew uses the system's PipeWire through the container. Check that
  sound works in another app, then start MusicBrew again. Choose the output and input in the system's sound settings.
- **The window does not appear:** try `distrobox enter musicbrew -- env QT_QPA_PLATFORM=xcb ~/MusicBrew/build/musicbrew`.
- **`dnf` cannot find a package:** Fedora may have renamed it. Send me the line and I will correct this page.
- **Start again from scratch:** `distrobox rm musicbrew --force` removes the container (your `MusicBrew` folder and
  your songs in `~/Music/MusicBrew` stay), then repeat *Build*.
- **Songs** are saved in `~/Music/MusicBrew`, the same place as on Pop!_OS, so a song folder copied between machines opens on either.

## What to check (milestone M3: the Drummer)

1. `build/musicbrew --demo` (or **Add a Drummer** on the empty screen): Dex starts on drums with a "Steady on" groove
   at the song's tempo. To change the tempo, drag the BPM in the display up or down (or scroll over it; double-click for 120). Press Space.
2. The Drummer editor sits under the timeline while the Drummer track is selected (click the track to bring it back):
   - **Drummer**: eight drummer cards, each with a line about how they play (scroll for more). Clicking one keeps
     the same mood if they have it.
   - **Feel**: the pad. Left to right is simple to busy, bottom to top is soft to loud; changes are heard straight away.
   - **Time**: Half, Normal or Double time. **Swing** pushes the "and" of each beat late, from the groove as it was
     played up to a full shuffle. **Fills**: none, short (last two beats), a full bar, or a fill every 4 bars instead of 8.
   - **Kit pieces**: Kick, Snare, Hi-hat, Toms, Cymbals and the drummer's own percussion (Shaker, Tambourine or
     Cabasa), each a button to switch it on or off with its level slider above (double-click resets).
     The ◀ ▶ chooser beside the heading swaps the kit: **Big Rusty** (big 1980s rock kit), **Virtuosity** (natural jazz kit, sticks), **Swirly** (small kit played with brushes), **Unruly** (rough and
     lo-fi), **Muldjord** (rock and metal), **DRS** (handmade kit, jazz to rock) or **808** (electronic). All are
     matched in loudness. *Muldjord and DRS come from DrumGizmo.org under a licence that asks for a credit: if you
     release music made with either, include "Drum samples provided by DrumGizmo.org" in its credits.* The
     groove stays the same, and the choice is saved with the song.
   - **Now playing** shows the drummer and groove; ◀ ▶ step through the grooves.
   - **Mood** (top right): your audition names as a filter across all drummers; ◀ ▶ then step only through that mood.
   The song sets the tempo; adding a Drummer does not change it.
3. Listen for: hats and ride thinning out on the simple side; fills (toms) at the end of bars 8 and 16, set by the Fills knob; rimshots on the backbeat and a crash on bars 1 and 9 near the top.
4. The metronome, your own audio files and the dropout counter all work as before.
5. Both themes, Touch mode, Xorg and Wayland.

   - **Sections**: press **+ Sections** in the Drummer editor, then, with the playhead where a new part starts,
     **Split here**. Each section has its own name on a strip above the timeline (◀ ▶ beside the name step through
     Intro, Verse, Chorus, Bridge...) and its own Feel pad position, and the drummer plays a fill into each new
     section. **Join** joins the section at the playhead back to the one before.
   - On the **Swirly** kit the percussion button becomes **Brush stir**: the circular brush sweep on the snare.

   - **Edit notes** (beside Sections, or double-click the drummer's region): the strokes themselves, two bars at a time.
     Click a step to add or remove one, drag one up or down for harder or softer, click a drum's name to hear it. That
     section is then yours and the Feel pad leaves it alone; **Back to the drummer** hands it back.
   - **Random** (beside Sections): picks a player, one of their grooves and a kit at random. Press it again for
     another; Ctrl+Z goes back one press. With a Mood chosen, the groove comes from that mood.
   - **Styles**: rock, plus 35 hip-hop and 15 pop grooves. They are in the **Mood** filter as *Hip-hop slow jam*,
     *Hip-hop head nod*, *Hip-hop bounce*, *Hip-hop double time*, *Pop ballad* and *Pop upbeat*. The hip-hop ones
     were chosen for the **808** kit. (These 50 were picked without an audition and are open to change.)

Known limits for now: audio files do not follow the tempo.

## If the sound crackles

**Settings** > **Audio** > **Buffer**. MusicBrew asks the system for a small buffer (256 frames, about 5 ms) so that
hearing yourself through a track and playing the keys feel immediate. Some computers, laptops above all, cannot
keep that up and crackle. Medium, Large and Largest (512, 1024, 2048 frames) give them more room, at the price of
that much more delay when you monitor or play. The status bar shows what the system actually gave.

## Automation (a control that changes during the song)

1. Press **A** on a track's header. A list opens: **Volume**, **Pan**, **Space**, and the knobs of the effects on the
   track that can be automated (EQ: Low cut, Low, Mid, High, De-ess; Compressor: Squeeze; AmpBrew: Drive, Blend,
   Tone; SpaceBrew: Reverb, Echo, Repeats; TuneBrew: Amount, Retune). A dot marks the ones that already have a line.
2. Pick one. Its line is drawn across the track (dashed, at where the control stands now, until it has a point) and
   the clips step back.
3. Click anywhere on the track to add a point and drag it: up and down sets the value (shown beside it), left and
   right moves it in time. It snaps to the grid (Shift: freely) and cannot pass its neighbours.
4. Double-click or right-click a point to remove it. **A** again: **Hide the line** puts the clips back in reach (the
   line keeps working), **Clear the line** removes all its points.

Between two points the control moves in a straight line; before the first and after the last it stays put. A control
with a line follows it whether the song is playing or stopped, so it cannot be set by hand: the status line says so.
Points are kept in beats, so they follow the tempo. One line is shown per track at a time; a track can have several.
The middle mouse button still moves the view while a line is shown.

## Doubles (a second take kept in time with the lead)

1. Select the vocal track and press **+ Double** (beside the track's name above the effect rack). A sub-track appears
   under it, marked ↳. If the lead has TuneBrew, the double gets the same tuning.
2. Record the second take onto the double (select it, **R**), or drag or paste a clip onto it.
3. It lines itself up: each syllable is moved onto the lead's timing without changing its pitch. The clip is marked
   "in sync" and the status line says how far out it was and how much of it matched.
4. **Off / Loose / Tight / Locked** sets how closely it follows: as sung, halfway, most of the way (the default), or
   fully. The take itself is kept, so you can change this at any time.
5. **+ Double** again adds another double of the same lead.

It is the starts of sounds that are lined up (syllables, consonants, changes of note); how long a note is held or
rings on decides nothing. So the lead may be a different voice from the double, wet with reverb, or much quieter
(a vocal taken from another recording, for instance). Where the double sings something the lead does not (an ad-lib,
a missed line), that part is left where it was, and a take that on the whole is not the same performance (under 40%
matched) is not moved at all. It
lines up again by itself when you move or trim either clip, re-record the lead, or reopen the song (a long take
takes a few seconds; the pointer shows it is busy). There is no pitch matching to the lead: use TuneBrew on the double.

## Effects: the rack

Select an audio track and the **Effects** rack appears under the timeline. It has seven slots, and the sound passes
through them from top to bottom: **LevelBrew** (vocal rider), **TuneBrew** (pitch correction), **VoxBrew**
(harmonizer), **AmpBrew** (guitar amp), **EQ**, **Compressor**, **SpaceBrew** (reverb and echo). Click a
**+** slot to add that effect; click a slot to show its controls; the lamp switches it off and on; × removes it.
After pulling this version, run `git submodule update --init --recursive` once (LevelBrew and TuneBrew are linked repositories).

**LevelBrew** reads the whole take before the song plays and rides its level like a hand on the fader: quiet lines
come up, loud ones come down. The picture shows the take in grey and the ride as a line (above the middle: turned
up). *Strength* is how much of the unevenness it takes out, *Range* the most it will ever move, *Speed* how quickly
it follows the singer, *Output* a level trim. NOW shows what it is doing at the playhead. It re-reads the take by
itself when you record, move or trim a clip. It rides the recorded audio only, not the live input.

**TuneBrew** pulls each sung note to the nearest note of the song's key (the KEY in the display; with no key yet it
tunes to the nearest semitone). One knob does it: **Tune**, from *Gentle* through *Natural* (half way, where it
starts) and *Firm* to *Hard*. As you turn it, the other knobs turn with it, so you can see what it is doing:

- first more of the correction is applied (*Amount*) and it gets quicker (*Retune*);
- then it stops sparing notes sung far off (*Flex*), long held notes (*Humanize*) and the start of each note (*Slides*);
- past about 60 it starts to flatten the singer's own vibrato (*Vibrato*);
- past 70 **Pull** comes in: TuneBrew's phrase pull over the whole track. At 100 every note snaps fully.

Every knob can still be set by hand afterwards; Tune stays where it was. On the four *Keep it human* knobs, 0 is
the hardest tuning and the least natural. The **Robot** lamp (off by default) is TuneBrew's Classic mode: the
voice follows the raw pitch and steps from note to note on slides and wide vibrato, the stair-step sound; the
*Keep it human* knobs are bypassed while it is on. The display shows the note it is pulling to and how far off it was sung. Its delay (about 49 ms) is made
up automatically. The start of each note is not corrected: the engine needs a moment to find the pitch. Not in
MusicBrew yet: marking single phrases for Pull.

**AmpBrew** (first version, to be tuned by ear) is two small valve amps played at once, in a tweed cabinet: a
small guitar amp on the left and a small bass amp on the right, the bass amp trailing the guitar amp so the two
pull against each other. Plug the guitar straight into the interface, add AmpBrew to the track and press **IN**
on the track to play through it.

- *Drive*: how hard both amps are pushed, from just breaking up to flat out. The loudness is held roughly level,
  so it adds grit, not volume. Beside the knobs sit the two amps, seen from the front: the tweed guitar amp and the black bass amp. The light bar under each is as long as Blend lets that amp through, burns from ember red to white hot as Drive goes up, and glows with the playing.
- *Blend*: 0 is the guitar amp alone, 100 the bass amp alone, 50 both in full.
- *Tension*: how far the bass amp trails, 0 to 150 ms (it starts at 60, a slapback).
- *Tone*: darker or brighter speakers. *Width*: 100 puts one amp on each side, 0 both in the middle.
- *Level*: output trim.

Both amps are MusicBrew's own code (no captured or sampled amplifiers). It comes before the EQ and compressor.

**EQ** (Airwindows EQ): *Low cut* rolls off everything below the frequency shown (Off at the bottom of its
travel; for a voice try 80 to 100 Hz). *Low* is below about 200 Hz, *Mid* the body of the sound, *High* above about
4 kHz, each up to 12 dB either way. *Output* is a level trim. With everything centred it changes nothing.
**De-ess** turns down harsh "s" and "t" sounds only while they happen (above about 4.5 kHz); the lamp beside it
flickers when it is working. Off at zero. Turn it up until the esses stop poking out, then stop: too much gives a lisp.

**Compressor** (Airwindows Pressure4): *Squeeze* is how hard, *Speed* how fast it lets go, *Output* a level trim.
The loudness is matched before and after, so more Squeeze makes the track denser, not louder. The meter shows the
gain reduction; a few dB on the loud lines is plenty for a vocal.

**SpaceBrew** in the rack gives one track a reverb and echo of its own. ◀ ▶ step through the same 27 spaces as the
mixer's Space display, with your note about each; *Reverb* is how much. **Echo** switches on the delay: *Time*,
*Repeats*, *Echo* (its level) and **Ping-pong**. **Sync** sets the echo to a beat of the song
(Free, 1/16, 1/8, dotted 1/8, 1/4, dotted 1/4 or 1/2) and it then follows the tempo. This is separate from the *Space* knob in the mixer, which sends
the track to the one reverb every track shares; use either or both. Each SpaceBrew in the rack uses about 16 MB.

**VoxBrew**, the harmonizer:

- **Song key** first: set the key and scale of the song. **Sound** steps through VoxBrew's presets (they keep your key).
- **Harmony voices**: up to four, each a number of scale steps from what is sung (3rd up, 5th up, octave down...).
  Click a number to switch voices on or off. **Tonic drone** holds the root of the key.
- **Mix** (Dry, Lead, Harmony, Spread, Output), **Character**, **Mangle** and **Echo** are VoxBrew's own controls.
- The display at the top right shows the note being sung and the notes the voices are singing.
- The lamp on the rack slot switches the effect off and on; × removes it.
- VoxBrew's delay (about 35 ms) is made up automatically, so the track stays in time.
- Kept simple on purpose: automatic harmonies only (no MIDI-played voices or written-notes mode in MusicBrew).
- **IN** on the track lets you hear it live while you sing.

## Naming tracks

Double-click a track's name in the track list, type the new name and press Enter (Esc leaves it as it was).
The name is saved with the song.

## Other people's plugins (LV2)

Any LV2 effect plugin on the computer (in `~/.lv2` or `/usr/lib/lv2`) can go on a track or on the whole mix, four on each.

1. Select a track and press **+ Plugin** at the top right of the panel under the timeline. For the whole mix, press
   **+ Plugin** under PLUGINS in the mixer's master section. Type to find the plugin, then click it.
2. A plugin with a window of its own (Plugsalot, for one) opens it beside MusicBrew. One without a window shows its
   controls as knobs.
3. On the plugin's chip: the lamp switches it on and off, the name opens it again, and **×** takes it off.

- A track's plugins come after its own effects; the master's come after the console and tape, before the master fader.
- What a plugin was set to is saved with the song. If the plugin is not installed when the song is opened, MusicBrew
  says so and opens the rest.
- Effects only for now: instruments need notes, which MusicBrew does not have yet. VST3 is not hosted yet.

## Instruments

1. Press **+ Keys** above the track names. A **Piano** track is added and a keyboard appears above its effects.
2. The button with the sound's name (**Piano ▴**) opens the list of 72 sounds, in two halves: **Recorded** (pianos, electric
   keys, organs, pads, strings, mallets, basses and winds) and **Synths** (basses, keys and plucks, pads, strum plates, leads). Click one and play it at once; the list stays open until you click beside it
   or press Esc. Most bring their own reverb, which shows up as SpaceBrew in the track's effects: change it or take it off
   there. The recorded ones are built from public recordings by `tools/instruments/build_sampled.py`,
   the synths by `synth_sounds.py` beside it. The synth basses and leads play one note at a time; Glide lead, Soft lead, Fold growl
   and Reese slide when the next key goes down before the last is let go. **Chords and strum** strums by itself while a chord is held.
   MIDI from Suno Studio is placed exactly under the song's audio. If it was written in another key than the song, a
   button beside the message moves it into the song's key. *Semitone ▼ ▲* above the notes moves a clip by hand.
3. **Play it.** A MIDI keyboard is listened to as soon as it is plugged in: there is nothing to set up, and the line
   above the keys names the keyboard it hears. Without one, click or slide along the keys on the screen (lower
   down on a key plays it harder; **Lower** and **Higher** move the keyboard by an octave). The keyboard always
   plays the selected instrument track, and the sustain pedal works.
4. **Record it.** With the instrument track selected press **R**: one bar of clicks, then play. Stop with Space.
   What you played becomes a clip that shows its notes. Notes played with the pedal down are written at the
   length they rang for. Recording again over the same bars adds to what is there.
5. **Edit the clip** like an audio clip: drag it in time or onto another instrument track, drag an edge to trim it
   (the notes outside are kept and come back if you drag the edge out again), **S** splits at the playhead,
   Delete removes, Ctrl+C / Ctrl+V copy and paste. Changing the tempo keeps the notes on their beats.
6. The track has the same fader, effects, Space and plugins as an audio track; try AmpBrew on the bass.

### The arpeggiator

**Arp ▴** beside the keyboard turns held keys into a pattern: up, down, up and down, octaves, random, or a strum like a
hand across strings. Pick the speed (eighths or sixteenths, straight or triplets) and one to three octaves. It follows the
song's tempo and bars, plays along with the keyboard also while the song is stopped, and works on every built-in sound (not
on instrument plugins). It is kept in the song and Undo takes it back. The clip keeps the chords you played, not the pattern: draw one long
chord per bar and change the pattern as often as you like.

### Drawing and changing notes (the piano roll)

1. Double-click a clip of notes, or press **✎ Draw notes** beside the keyboard: that opens the clip under the
   playhead, or makes an empty four-bar clip there if the track has none. The notes fill the bottom of the window,
   with the keys down the left (click one to hear it).
2. **Click an empty spot** to add a note. **Drag a note** to move it in time or to another pitch; **drag its right
   end** to make it longer or shorter (new notes then come out that length). Hold Shift to move off the grid.
3. A note you click is selected: the **Soft / Hard** slider sets how hard it is played, and **Delete note**, the
   Delete key or a double-click removes it.
4. **Grid** (quarter, eighth or sixteenth notes) sets what notes snap to. **Fix timing** moves the start of every note in the clip onto the nearest grid line: use it on a take that
   was played a little loosely. Ctrl+Z undoes any of this.
5. The wheel scrolls up and down the keyboard (Shift + wheel: sideways in a long clip). To make room for more
   notes, drag the clip's edge out in the timeline. **Done** brings the keyboard and effects back.

Playing notes from the computer's own keys was left out on purpose.

*What to check by ear:* the piano across its range, soft against hard; the bass, low notes especially; the pad;
whether notes you record land where you played them (if they sound early or late against the click, say by how much).

## Recording

1. Press the red record button (or **R**). If the selected track is not an audio track, a new one is added.
2. You hear one bar of clicks, then the song starts and the take is recorded onto that track, shown growing in red.
3. Press Space or the record button to stop. The take becomes a region. It can go on past the end of the song, which grows with it. **Ctrl+Z** undoes it.

- **Where to start:** click the ruler to move the playhead first; the take starts there.
- **Which input:** the gear (Settings) has **Record from**: step through the system default and every input
  PipeWire offers. While Settings is open, the bar under it shows that input's level without recording, so you
  can set the gain on your interface (aim for peaks around three quarters of the bar).
- **Takes:** record over the same spot again and the new take sits on top of the old one instead of beside it. The
  clip shows "take 2/3" with ◀ ▶ to switch which take plays; the others are kept, silent, until you delete them.
- **Punch in:** drag along the ruler to mark a range (it is labelled PUNCH), then press record. Playback
  starts one bar before the range, recording happens only inside it, and it stops by itself just after. The punch
  becomes a new take over that range. Double-click the ruler to clear it.
- **Hearing yourself:** MusicBrew does not play the input back (that would add delay). Use your interface's direct
  monitoring, or take one headphone off.
- **Timing:** the take is moved earlier by the delays PipeWire reports plus one buffer, so it lines up with what you
  played along to. Tested in a loopback (the click fed straight back in): within one sample. With real hardware, clap
  along to the click, record it, and check it sits on the grid; tell me the offset if it does not.
- **Use headphones**, or the drums will be recorded into the take through the microphone.
- A microphone or guitar on one input is recorded onto both sides. Takes are kept as WAV files and copied into the
  song when you save.

## Singing over a finished track (vocals with VoxBrew)

1. Drop the audio file on the window. The whole file loads and the song becomes as long as the file; the timeline
   always shows the whole song. A file longer than 30 seconds starts with its *Space* (reverb) at zero.
2. **Tempo and grid:** the first long file dropped on an empty song sets the song's tempo and bar lines from its
   beat (the status line says what it found). Turn the click on with **M** and play to check it. If the high
   click is on the wrong beat, **[** and **]** move the bar lines by a beat; **{** and **}** move them by 5 ms.
   **T** does the same from the selected track later.
   **Key:** the same drop also works out the song's key and shows it in the display (KEY). Every VoxBrew
   follows it. Key finding is a best guess, often a close call between a major key and its relative minor: if the
   harmonies sound off, press **K** (or click KEY) to step through the four most likely keys while it plays.
   **Shift+K** listens again from the selected track. Setting the key by hand on VoxBrew also sets the song's key. Changing the tempo never moves audio: clips stay where
   they are in time.
3. Press **+ Audio**, then **+ VoxBrew** in the rack at the bottom and set the song key and sound.
4. Press **IN** on that track to hear your voice through VoxBrew while you sing. Use headphones: through speakers
   it feeds back. What you hear is a little late (the effect needs time to find the pitch), which is normal; the
   recorded take is put back in time. Only one track is monitored at a time. The take itself is recorded dry, so
   you can change VoxBrew afterwards.
5. Click the ruler where you want to start, press **R**, sing, press **Space**. Stopping puts the playhead back
   where you started, ready for another pass; **Return** goes to the start of the song. Add another **+ Audio** track
   for each new layer.
   *Moving the view:* drag an empty part of the timeline, or drag with the **middle mouse button** anywhere, also
   over a clip; it glides on when you let go. In Touch mode a drag over a clip moves the view too: tap a clip
   first, then drag it.
6. **Edit the clips:** drag a clip to move it in time, or up and down onto another audio track. Drag its left or
   right edge to trim it (drag back out to get the audio back; nothing is deleted). Click a clip and press
   **Delete** to remove it. Clips, trims and the playhead snap to the grid (beats, or finer when the song is
   short enough to show them); hold **Shift** to place freely, **G** turns snap on and off.
   **S** (or Ctrl+T) splits the clip under the playhead in two. Drag the small square at a clip's top corner
   inwards for a **fade** in or out (double-click it to remove the fade); a trimmed or split edge always gets a
   tiny fade of its own so it cannot click. **+** and **-** (keys, or the buttons at the bottom right of the
   timeline) **zoom** in on the playhead, and Ctrl+wheel zooms about the pointer; **0** shows the whole song again; the view follows the playhead as it plays.
   **Ctrl+C** copies the clicked clip, **Ctrl+X** cuts it, **Ctrl+V** pastes at the playhead onto the selected
   audio track (click the ruler to set where; a trimmed clip pastes trimmed).
   A moved clip goes in whole grid steps from where it was, so it stays in time even if it has silence at its
   front. **Ctrl+Z** undoes the last recording, move, trim, delete or tempo match (up to 50 steps).
7. **Export:** song menu (the song name) > *Export mix*, or **Ctrl+E**. *Export tracks* (**Ctrl+Shift+E**) writes
   every track as its own file in one folder, all starting at the song's start: the way to hand a session to
   someone else. Muted and empty tracks are left out. It writes what you hear as a 24-bit WAV in
   `~/Music/MusicBrew/Exports`. Solo the vocal tracks first to export only the vocals, starting at the song's
   start so they line up with the file your collaborator has.
   When this computer has a Dropbox folder (`~/Dropbox`, or wherever `~/.dropbox/info.json` says the Dropbox app
   put it), a copy of every export also goes to `Dropbox/MusicBrew/Exports`, and the Dropbox app carries it to
   your other computers. If your songs are kept in another folder inside Dropbox, the copy goes to an `Exports`
   folder beside them instead. Settings > Dropbox > *Put a copy of exports in Dropbox* turns this off.

## The mixer

Press the mixer button (the three faders beside the metronome) or **X**.

- **Each channel:** *Space* (how much goes to the shared reverb), *Tape* (tape on that channel; off at zero), *Pan*,
  mute and solo, a fader with a level ladder, and the name on a strip of masking tape.
- **Master:** two VU meters (0 VU is about -10 dBFS), the **Analog** switch (console and tape in, or a clean digital
  mix, for comparing), the tape machine with its *Tape* amount, the **Space** display (step through SpaceBrew's 27
  settings with the arrows, with your note about each) and its *Return* level, and the master fader.
- **Drive** (new): a saturator you push the sound into. On each channel it is the small knob beside *Tape*, with a
  light that goes green (clean), yellow (starting to saturate), orange (audible), red (strong). On the master it is
  the knob beside the glowing valve, which follows the same colours. Turning Drive up adds colour, not loudness:
  the level is matched automatically. Off by default everywhere (master Tape stays on at 30%).
  The saturator is a tube stage (Airwindows Tube2), chosen for its warmth and air.
- **What "Analog" is:** every channel runs through an Airwindows Console8 channel and the mix through the Console8
  bus, which is what gives the glue as tracks add up; ToTape8 is the tape. All by Chris Johnson (MIT).
- **Loud** (master): a knob that pushes the finished mix into a clean clipper (Airwindows ClipOnly2) so it comes
  out louder without going over. The lamp beside it lights when peaks are being shaved; if it is lit all the time,
  back it off. At zero it does nothing. Exports go through it too.
- Mixer settings are saved with the song.

Listen for: flip **Analog** off and on with a full mix playing; raise the master Tape to hear it thicken; turn a
channel's Space up and step through the spaces. Watch the dropout counter with many tracks and tape on several.

## Saving and opening songs

**Where songs are kept.** The song menu (click the song's name) shows the folder under the name box, with
**Choose a folder** (later **Change folder**). Pick **Dropbox** to keep songs in `Dropbox/MusicBrew`, so the Dropbox
app carries them to your other computers; **Music** keeps them on this computer only; or browse to any folder and
make a new one. From then on songs are saved there and the list shows the songs in that folder. Changing the
folder with a song open does not move it: press Save to put it in the new folder (the old copy stays).
Wait for Dropbox to finish syncing before opening the same song on another computer.

Click the song name under "MusicBrew" (top left), or press Ctrl+S or Ctrl+O:

- Type a name and press Enter (or **Save**). After that, Ctrl+S saves straight away. A dot after the name means there are unsaved changes.
- **Open** lists your saved songs, newest first; click one to open it. **New song** starts again.
- Anything that would lose work (replacing a song of the same name, opening or starting another song with unsaved
  changes) asks for a second click instead of a dialog.
- **Closing the window** with unsaved changes asks: **Save and close** (a song that has a name is saved under it in
  one click; a new one asks for a name), **Don't save**, or **Cancel**. An empty or unchanged song just closes.
- **Versions:** every save also keeps a copy of the song file, and none is ever removed. In the song menu, click
  **VERSIONS** beside OPEN to list them, newest first. Click one, then click it again, to go back to it. Unsaved work
  is saved as a version first, and going back never removes the later ones. **Name** on a row gives that version a
  note, such as "before the bridge rewrite". The copies are small: they live in the song's `Versions/` folder and
  share the song's audio, which is never deleted while the song exists.
- Songs live in `~/Music/MusicBrew/`, each a folder `<name>.musicbrew` holding `project.json` and an `Audio/` folder
  with a copy of every audio file the song uses, so a song still opens after the originals move. To back a song up
  or send it to someone, copy that folder. `build/musicbrew path/to/Song.musicbrew` opens one from anywhere.
- Saved: tempo, metronome, every track's name, level, mute and solo, audio regions, and for a Drummer the drummer and
  groove, Feel pad, Time, Swing, Fills, percussion and kit piece levels.

**Tempo and audio:** recordings made in a song follow its tempo. Change the BPM and, a moment later, they are
re-timed to the new speed at the same pitch and stay on their bars (the status line says so; long songs take a few
seconds). Files you bring in keep their speed, so a finished song you dropped in to work against is never altered.
To make such a track follow too, select it and switch on **Follow tempo** in the Effects bar; switch it off on a
recorded track to leave that track alone. The original take is always kept: every change is worked out from it, so
going from 120 to 100 and back to 120 gives the untouched recording again.

**Undo and redo:** Ctrl+Z undoes and Ctrl+Shift+Z redoes almost everything: moving, trimming, splitting and
deleting clips, fades, knobs and faders (one drag is one step), adding and removing tracks and effects, drummer
changes, tempo and key. 100 steps are kept while the song is open.

**Autosave:** every 30 seconds a recovery copy of unsaved work is written. If MusicBrew or the computer goes down,
the next start opens that copy and says when it was kept; save it to keep it. Saving or closing normally
removes the copy.

To delete a saved song, open the song menu and click the **×** on its row, then click it again to confirm. It goes
to the system wastebasket. The song that is open cannot be deleted.

## Settings and Dropbox

The gear at the top right (or **Ctrl+,**) opens Settings: Light or Dark, Mouse or Touch, snap, and Dropbox.
**About and credits** at the bottom of Settings lists everyone whose work is inside MusicBrew, and the one credit
that is yours to give: music released with the Muldjord or DRS kit must include "Drum samples provided by
DrumGizmo.org" in its credits.

### Dropbox: one-time setup (the app key)

Dropbox only lets an app sign people in if the app is registered with them. That gives an *app key*: not a
password, and not secret. You do this once, for MusicBrew as a whole, not per computer.

1. Go to <https://www.dropbox.com/developers/apps> and press **Create app**.
2. Choose **Scoped access**.
3. Choose the access type:
   - **Full Dropbox** (recommended): you can pick any folder you already have in your Dropbox.
   - **App folder**: MusicBrew only ever sees `Apps/<the app's name>`, which starts empty. It says "No folders in here"
     when you choose a folder, and your own folders never appear. Dropbox does not let you change this later: to
     switch, make a new app, then in MusicBrew choose **Sign out**, **Use a different app key**, and sign in again.
4. Give it a name (Dropbox wants a unique one, and it may not contain the word "Dropbox"), for example `MusicBrew Adin`.
5. On the **Permissions** tab tick `account_info.read`, `files.metadata.read`, `files.content.read` and
   `files.content.write`, then press **Submit** at the bottom.
6. On the **Settings** tab copy the **App key**. Leave the redirect URIs empty; MusicBrew does not use one.
7. Give the key to MusicBrew, either way:
   - paste it into Settings > Dropbox (kept on that computer), or
   - build it in, so every build has it: `cmake -S . -B build -G Ninja -DMB_DROPBOX_APP_KEY=yourkey` then `cmake --build build`.

A new Dropbox app is in "development" status, which limits how many people can sign in with it. Before MusicBrew
is released to other people, apply for production status on the same page.

### Dropbox: signing in and syncing

1. Settings > **Sign in to Dropbox**. Your browser opens Dropbox; approve, and Dropbox shows a code.
2. Paste the code into Settings and press **Connect**.
3. Choose the folder: step through your folders, make a new one if you like, and press **Sync with this folder**.

From then on:

- A song goes up to Dropbox each time you save it, in the background. Songs that were already here go up too.
- A song that was changed on another computer comes down the next time MusicBrew starts or syncs.
- A song that is in Dropbox but not on this computer is listed in the song menu as "In Dropbox"; clicking it
  downloads and opens it.
- If the same song was changed on two computers, neither is overwritten: yours stays, and the other one appears
  beside it as "*name* (from Dropbox *date*)".
- If the song you have open was changed elsewhere and you have no unsaved changes, it is reloaded and the status
  line says so.
- Nothing is ever deleted in Dropbox from MusicBrew. A song you delete here stays in Dropbox and shows as "In Dropbox".
- **Sync now** in Settings does a pass at once; the line under it says what happened, or what went wrong.

Your sign-in is kept in `~/.config/MusicBrew/MusicBrew/dropbox-login.json`, readable only by your user (not in
the system keyring). **Sign out** removes it. Songs still live in `~/Music/MusicBrew`; Dropbox holds a copy.
This sign-in does not carry exports; the copy in `Dropbox/MusicBrew/Exports` (see Export, above) needs the
Dropbox app on the computer.

*Tested against a stand-in for Dropbox (`tests/dropbox_test.sh`), not yet against the real service: try it first
with a throwaway song in a test folder.*

## Tests

```bash
build/engine-test   # timing, regions, loop, faders, mute/solo, drum sampler, the Drummer, file loading, live snapshot swaps
```

## How it fits together

```
src/engine/Engine.hpp        transport, track mixer, metronome; the real-time code (no allocation, locks or I/O)
src/engine/Session.hpp       the song as the interface edits it; turned into an immutable snapshot for the audio thread
src/engine/Align.*           lining a double up with its lead: the comparison and the re-timing (Signalsmith Stretch)
src/engine/Insert.hpp         an effect on a track; VoxInsert.* is VoxBrew built in (engines/vox-brew)
src/engine/Analog.*          the analog path: console and tape per channel, the bus, the Space reverb
src/engine/analog/           the Airwindows effects it is built from (vendor/airwindows/, unmodified)
src/engine/DrumKit.*         drum kits (velocity layers, round robins) and drum patterns
src/engine/Drummer.*         the Drummer: groove library, live loudness / complexity and fills
src/engine/AudioClip.*       audio file loading (libsndfile) and conversion to the engine rate (libsamplerate)
src/audio/PipeWireOutput.*   stereo output on PipeWire's real-time thread, and the input while recording
src/plugins/Lv2Host.*        other people's LV2 plugins as track and master effects (lilv), and their windows (X11)
src/app/                     main() and AppController, the bridge between the engine and the interface
src/ui/*.qml                 the interface; Theme.qml holds every colour and size for both themes
engines/space-brew/          SpaceBrew (git submodule): the Space reverb
engines/vox-brew/            VoxBrew (git submodule): the harmonizer effect
engines/level-brew/          LevelBrew (git submodule): the vocal rider; TrackEffects.* adapts it, TuneBrew and the compressor
engines/tune-brew/           TuneBrew (git submodule): pitch correction
resources/drummer/rock.txt   the Drummer's grooves: Adin's 218 kept auditions (tools/drummer/export_library.py)
resources/kits/percussion/   shaker, cabasa and tambourine from Virtuosity Drums (Versilian Studios, CC0), tools/kits/build_percussion.py
resources/kits/808/          electronic kit, synthesised by tools/kits/build_808.py (MusicBrew's own)
resources/kits/virtuosity/   Virtuosity Drums (Versilian Studios, CC0), packed by tools/kits/build_virtuosity.py
resources/kits/swirly/       Swirly Drums (Karoryfer Samples, CC0), packed by tools/kits/build_swirly.py
resources/kits/unruly/       Unruly Drums (Karoryfer Samples, CC0), packed by tools/kits/build_unruly.py
resources/kits/muldjord/     MuldjordKit and resources/kits/drs/ DRSKit (drumgizmo.org, CC BY 4.0), packed by tools/kits/build_drumgizmo.py
resources/kits/big-rusty/    Big Rusty Drums (Karoryfer Samples, CC0), packed by tools/kits/build_kit.py
resources/instruments/       the Piano (Salamander Grand Piano, Alexander Holm, CC BY 3.0) and the Bass (Growlybass, Karoryfer Samples, CC0), packed by tools/instruments/build_instruments.py
src/engine/Instrument.*      instruments that play notes: the sampled piano and bass, and the pad synth
src/audio/MidiInput.*        MIDI keyboards (the ALSA sequencer)
resources/demo/              the demo groove (from the Groove MIDI Dataset, CC BY 4.0) and the four drum stems
tests/engine_test.cpp        headless engine test
```
