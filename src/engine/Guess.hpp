// MusicBrew - a guess at what is on a track (a voice, a guitar, a bass, a synth, drums), made from the
// sound alone. It listens to up to twenty seconds, measures a few plain things (how low it is, whether the
// notes ring out or hold, whether the pitch wanders the way a voice does, how noisy it is) and only names
// an instrument when those agree. Runs in a fraction of a second; never call it on the audio thread.
#pragma once

#include <string>
#include <vector>

namespace musicbrew
{

struct GuessFeatures
{
    double seconds = 0.0;        // how much sound (not silence) was listened to
    double voiced = 0.0;         // share of the sound that has one clear pitch, 0 to 1
    double clarity = 0.0;        // how pitched the sound is on average, 0 (noise) to 1 (a pure note)
    double pitch = 0.0;          // the middle pitch of the clear parts, in Hz (0: none)
    double wander = 0.0;         // how far the pitch moves inside held notes, in cents per 20 ms
    double decay = 0.0;          // how fast held notes fade, in dB per second (negative: they ring out)
    double hits = 0.0;           // sudden starts per second
    double low = 0.0;            // share of the energy below 200 Hz
    double centre = 0.0;         // the middle of the spectrum, in Hz
    double deep = 0.0;           // share of the energy below 110 Hz, where only a bass (or a kick drum) lives
    double fall = 0.0;           // how the loudness moves from one moment to the next, in dB per second (the middle value)
    double falling = 0.0;        // share of the time the loudness is dropping
    double colour = 0.0;         // how much the tone colour changes while notes are held (a voice changes vowels)
};

struct Guess
{
    std::string name;            // "Vocal", "Guitar", "Bass", "Synth", "Drums", or empty when it is not sure
    double confidence = 0.0;     // 0 to 1
    GuessFeatures features;
};

// `left` and `right` are the sound at `sampleRate`; `right` may be empty.
Guess guessInstrument(const std::vector<float>& left, const std::vector<float>& right, double sampleRate);

} // namespace musicbrew
