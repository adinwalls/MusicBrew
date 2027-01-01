<p align="center"><picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/brand/musicbrew-logo-on-dark.svg">
  <img src="docs/brand/musicbrew-logo-on-light.svg" alt="musicbrew" width="360">
</picture></p>

# MusicBrew

**A recording studio that is fun to use.** Record your voice and instruments, add a drummer who plays like a
real person, tune and harmonise vocals, plug your guitar into a vintage amp, and mix it all on a warm,
analog-style desk. Simple enough to start a song in a minute; deep enough to finish it.

![MusicBrew with a Drummer track](docs/screenshots/drummer.png)

> **MusicBrew is for Pop!_OS only (26.04 and 24.04), for now.** We are keeping it to one system on purpose, so every
> tester has the same experience and every problem gets found and fixed quickly. Other systems will come later.
>
> **It is an early test version.** Things will change, and some things will break. Save often, and tell us what you find.

## Install

You need a computer running **Pop!_OS 26.04 or 24.04**. Not sure which? Open **Settings** > **System** > **About**.

1. **Download** the file for your version of Pop!_OS (the other one will refuse to install):
   - [**MusicBrew for Pop!_OS 26.04**](https://github.com/adinwalls/MusicBrew/releases/latest/download/musicbrew_pop-os-26.04_amd64.deb)
   - [**MusicBrew for Pop!_OS 24.04**](https://github.com/adinwalls/MusicBrew/releases/latest/download/musicbrew_pop-os-24.04_amd64.deb)
2. **Install.** Open your Downloads folder and double-click the file, then press **Install**.
3. **Open.** Press the Super key, type **MusicBrew**, and press Enter.

That's it.

<details>
<summary>Double-clicking did nothing?</summary>

Open the **Terminal** app, paste this line, and press Enter. It asks for your password.

```bash
sudo apt install ~/Downloads/musicbrew_*.deb
```
</details>

**To update:** from 0.5.1 on, MusicBrew tells you when a newer version is out: press **Update**, type your password, then **Restart now**. (Before 0.5.1, or if that ever fails: download again from the same two links above and install it the same way.)
Your songs are not touched.

**To remove:** open Terminal and run `sudo apt remove musicbrew`. Your songs stay in your Music folder.

## Your first song in five minutes

1. Open MusicBrew and press **Add a Drummer**. Press **Space** to play. Drag the dot on the **Feel** pad:
   up is louder, right is busier.
2. Plug in a microphone or guitar. Press the red **Record** button, wait for the count-in, and play.
   Press **Space** to stop.
3. Click your new track. The **Effects** rack appears underneath: click a **+** to add tuning, harmonies,
   a guitar amp, EQ, compression or reverb.
4. Press **X** for the mixer. Set the levels, add some **Space**.
5. Click the song name (top left) to **save**, or **Export mix** to make a file you can share.

**Use headphones** while recording, so the drums are not picked up by your microphone.

## What's inside

| | |
|---|---|
| **Drummer** | Eight drummers and more than 260 grooves played by real people, in rock, hip-hop and pop. One pad sets how loud and how busy. A **Random** button picks a player, groove and kit for you. **Edit notes** lets you change any stroke yourself, and hand it back to the drummer. Seven kits, from big rock drums to brushes to an 808. Song sections, each with its own feel and a fill into the next. |
| **Chords** | The **Chords** button by the zoom buttons opens a row for the song's chords. Click a bar to choose a chord, and hear it, from the ones that fit the song or any other; set how long it lasts; drag along the row to copy a verse. **Ready-made…** offers 99 progressions by mood. **Put on a track** turns them into notes you can edit, on any instrument: long chords, on the beat, one note at a time, or bass notes. |
| **Instruments** | **+ Instruments** adds a track with 72 sounds to choose from (pianos, electric keys, organs, warm layered pads, strings, mallets, basses, winds, and 27 synths with real instruments layered inside) you play from a MIDI keyboard (just plug it in) or from keys on the screen, record as notes, and draw or fix in a piano roll. An **arpeggiator** turns a held chord into a pattern in time with the song. **+ Add instrument** lets any LV2 instrument plugin on your computer play the track instead. A MIDI file comes in through **+ Import**, one track per part. |
| **Importing** | **+ Import** opens your computer's or tablet's own file chooser for audio (WAV, AIFF, FLAC, MP3, OGG, M4A) and MIDI files. Choose one or several; each goes on its own new track. On a computer you can also drop files on the window. |
| **Automation** | Press A on a track, pick volume, pan, reverb or an effect knob, and draw how it changes through the song as a line with points you drag. |
| **Recording** | Count-in, takes stacked on one clip, punch in over a mistake, and a choice of input with a level bar. |
| **Editing** | Move, trim, split, copy, repeat and fade clips: right-click a clip (on a tablet, tap it) for the buttons. Snap to the beat. Undo and redo for nearly everything. |
| **Vocals** | **TuneBrew** tunes a voice with one knob, from gentle to robot. **VoxBrew** adds harmonies in key. **LevelBrew** evens out a take. **Doubles** line a second take up with the lead. |
| **Guitar** | **AmpBrew**: two small valve amps side by side, a guitar amp and a bass amp, in a tweed cabinet. |
| **Mixing** | EQ with a de-esser, a compressor, **SpaceBrew** reverb and echo, and an analog-style desk with tape, a tube Drive and a Loud knob on the master. |
| **Suno** | Download a song's stems from suno.com and a card offers them as soon as they land in Downloads: **Add to song** puts each stem on its own track, named, coloured as one song and tempo-matched to yours. **+ Suno** finds the newest download. MusicBrew never connects to Suno or uses your Suno account. |
| **Songs** | Finds the tempo and key of a track you drop in. Autosave, with recovery after a crash. Every save is kept as a version you can go back to. Export the mix or every track. Optional Dropbox sync. |

![AmpBrew in the effects rack](docs/screenshots/ampbrew.png)

## Handy keys

| Key | What it does |
|---|---|
| **Space** | Play and stop |
| **R** | Record |
| **X** | Mixer |
| **M** | Metronome |
| **S** | Split the clip at the playhead |
| **Ctrl+Z** / **Ctrl+Shift+Z** | Undo / redo |
| **Ctrl+C** / **Ctrl+X** / **Ctrl+V** | Copy / cut the selected clip / paste it at the playhead |
| **Ctrl+D** | Repeat the selected clip straight after itself |
| **Ctrl+S** | Save |
| **Ctrl+E** | Export the mix |
| **+** / **−** | Zoom in and out |

## Where things are kept

- **Your songs:** the `MusicBrew` folder inside your **Music** folder. Each song is one folder ending in
  `.musicbrew`, with all its audio inside. To back a song up or send it to someone, copy that folder.
- **Deleted songs** go to the wastebasket, not away for good.

## Found a problem?

Please tell us. The most useful report says: what you did, what you expected, what happened instead, and the
version number (gear icon, then **About and credits**). Open an [issue](../../issues) or message Adin directly.

## Credits

MusicBrew stands on the generous work of others, listed in full under the gear icon, **About and credits**,
and in [THIRD_PARTY.md](THIRD_PARTY.md).

If you release music made with the **Muldjord** or **DRS** drum kits, their licence asks you to include this
line in your credits: *Drum samples provided by DrumGizmo.org*.

---

<sub>For developers: [building from source](docs/BUILDING.md) · [making a release](docs/RELEASING.md) · [design notes](docs/DESIGN.md)</sub>
