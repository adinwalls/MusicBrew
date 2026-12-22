// MusicBrew - SynthBrew, the built-in synth: a row of ready-made sounds on the synthesis engines in vendor/mutable
// (Emilie Gillet, MIT), three knobs, and an arpeggiator that turns held keys into a pattern in time with the song.
// It is a PluginInstrument like a hosted plugin, so the engine hands it the notes as MIDI.
#pragma once

#include "Instrument.hpp"
#include <memory>

namespace musicbrew
{

class SynthBrew : public PluginInstrument
{
public:
    struct Sound
    {
        const char* id;           // for saving: never changes
        const char* name;
        const char* about;
        const char* knobNames[3];
        float knobs[3];           // where they start: the sound as chosen by ear
    };
    static int soundCount() noexcept;          // six basses first, then the ones that play chords
    static constexpr int kBasses = 6;
    static const Sound& sound(int index) noexcept;
    static int find(const std::string& id) noexcept;       // -1: not one of ours
    static const char* const kPatterns[];                  // "Off", "Up", ...
    static const char* const kSpeeds[];                    // "1/8", ...
    static constexpr int kPatternCount = 6, kSpeedCount = 4;

    SynthBrew(int sound, double sampleRate);               // allocates: never on the audio thread
    ~SynthBrew() override;
    int which() const noexcept { return soundIndex; }

    void where(const Place& place) noexcept override;
    void play(const Event* events, int count, float* left, float* right, int n) noexcept override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
    int soundIndex = 0;
};

} // namespace musicbrew
