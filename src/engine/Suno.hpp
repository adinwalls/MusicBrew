// MusicBrew - making sense of stems downloaded from Suno: what each file is, which song they come from, and
// where they go on the timeline. Plain C++ with no Qt, so it can be tested on its own (tests/suno_test.cpp).
//
// Suno has no public API, so nothing here talks to Suno. It works on files the person downloaded from suno.com:
// the stems zip ("0 Song Name.wav", "1 FX.wav", "5 Drums.wav", "6 Backing_Vocals.wav", "7 Vocals.wav" and an
// optional "Song Name.mid"), stems downloaded one at a time ("Song Name (Vocals).wav"), or a plain song file.
#pragma once

#include <string>
#include <vector>

namespace musicbrew::suno
{

struct Stem
{
    std::string label;        // the track's name: "Vocals", "Backing Vocals", "Drums"; for an unknown part, the file's own words
    std::string sounds;       // the tag MusicBrew shows beside a track: "Vocal", "Drums", "Bass", "Guitar", "Keys", "Synth" or ""
    int order = 50;           // where the track goes in the list, top to bottom (vocals first, then drums, bass...)
    bool known = false;       // the name matched a part Suno makes
    bool fullMix = false;     // "0 Song Name": the whole song, not a stem
    bool drums = false;       // drums or percussion: the best stems to find the beat in
};

// What a file is, from its name without the folder and extension ("5 Drums", "My Song (Backing Vocals)").
// `title` is the song's name when it is known; a file that is only the title is the full mix.
Stem readName(const std::string& baseName, const std::string& title = {});

// The song's name from a set of stem files: the full mix's name ("0 Song Name"), else the words the names
// share in front of the part ("Song Name (Vocals)", "Song Name (Drums)"), else "Suno song".
std::string songTitle(const std::vector<std::string>& baseNames);

// A tempo written in a name ("... 92 BPM", "92bpm"), or 0.
double tempoInName(const std::string& name);

// True when a set of names looks like stems from Suno: at least two parts it knows, or one in Suno's numbered form.
bool looksLikeStems(const std::vector<std::string>& baseNames);

// True when the names are in the form of Suno's stems zip: two or more numbered ("1 FX", "5 Drums"), one of them
// a part it knows. Stricter than looksLikeStems, for files that come with no other sign of being from Suno.
bool inZipForm(const std::vector<std::string>& baseNames);

// True when a download's address (Chrome records it with the file) is Suno's.
bool fromSuno(const std::string& url);

// Of the tempo heard and its double and half, the one nearest the song's own, so a stem heard at half speed is
// not stretched to twice its length. With no song tempo (0) the tempo heard is kept. Rounded to a whole BPM
// when it is within 0.2 of one, as Suno's songs are.
double tidyTempo(double heard, double songTempo = 0.0);

// Where the stems start, in the song's beats, so that their first downbeat lands on the bar line at `barBeat`.
// `downbeatSeconds` is where that downbeat is in the files; `bpm` the stems' tempo (they are stretched to the
// song's tempo, so their beats and the song's are the same). Never before the song's start: a bar later instead.
double startBeat(double barBeat, double downbeatSeconds, double bpm);

} // namespace musicbrew::suno
