// MusicBrew - reading a Standard MIDI File (.mid) into parts of notes, one for each instrument in it.
//
// A part is one channel of one track of the file (a format 0 file keeps every channel in one track, so it is
// split by channel). Notes are in beats from the file's start, so they follow whatever tempo the song has; the
// file's first tempo is kept for an empty song to take. The sustain pedal is written into the notes, the same as
// for a take played on a keyboard. No Qt here; never call on the audio thread.
#pragma once

#include "Session.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace musicbrew
{

struct MidiPart
{
    std::string name;            // the track's name in the file, or what its program says it is ("Bass")
    int channel = 0;             // 0..15; 9 is the drums in General MIDI
    int program = -1;            // the General MIDI program it asks for (0..127), or -1
    std::vector<Note> notes;     // in order of beat
    double lengthBeats = 4.0;    // to the end of the bar its last note ends in

    bool drums() const;          // on the drum channel, or named as drums with only drum notes in it (Suno writes them on channel 1)
    // The closest of MusicBrew's own sounds: "bass", "pad" or "piano".
    const char* sound() const;
};

// The drum of our kits that a General MIDI drum note is closest to (-1: there is nothing like it).
int drumOfMidi(int pitch);

struct MidiSong
{
    double tempo = 0.0;          // the first tempo in the file (BPM); 0: it gives none
    bool tempoChanges = false;   // it changes tempo later on (the notes keep their beats; the song keeps one tempo)
    std::vector<MidiPart> parts; // in the order of the file, empty parts left out
};

// A file that Suno Studio made from one of its stems: every part is called after the stem and "MIDI" ("Synth MIDI 2").
// Its beats count from the first moment of the stem's audio, not from a bar line.
bool fromSuno(const MidiSong& song);

// The key the notes of the parts are in (drums aside), by how long each note of the scale sounds. root -1: too little to tell.
struct NotesKey { int root = -1; bool minor = false; };
NotesKey keyOfNotes(const std::vector<MidiPart>& parts);
// How much of the playing (0..1) is on the notes of a key.
double fitsKey(const std::vector<MidiPart>& parts, NotesKey key);
// How many semitones to move the parts so that they fit `song` (-6..6), when they plainly do not fit now and then would; 0: leave them.
int shiftToKey(const std::vector<MidiPart>& parts, NotesKey song);

// Fills `song` and returns true, or fills `error` with a sentence for the person.
bool readMidi(const uint8_t* data, size_t size, MidiSong& song, std::string& error);
bool readMidiFile(const std::string& path, MidiSong& song, std::string& error);

} // namespace musicbrew
