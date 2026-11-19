// MusicBrew - the analog signal path: an Airwindows Console8 channel and tape on every track, a
// Console8 bus and tape on the master, and SpaceBrew as the shared reverb ("Space") that every
// track can send to. All Airwindows code is MIT (Chris Johnson) and compiled unmodified.
//
// The pieces are created off the audio thread (they allocate) and then only processed on it.
#pragma once

#include "../../engines/space-brew/src/core/SpaceBrew.hpp"
#include <memory>

namespace musicbrew
{

// ToTape8 parameter numbers.
enum { kTapeInput = 0, kTapeTilt, kTapeShape, kTapeFlutter, kTapeFlutterSpeed, kTapeBias, kTapeHeadBump, kTapeHeadFreq, kTapeOutput };

struct ChannelStrip
{
    std::unique_ptr<spacebrew::Stage> in, tape, out;   // Console8 Channel In, ToTape8, Console8 Channel Out
    float tapeSet = -1.0f;                             // the tape amount the stage is set for (audio thread)
};

struct MasterStrip
{
    std::unique_ptr<spacebrew::Stage> busIn, tape, busOut;   // Console8 Buss In, ToTape8, Console8 Buss Out
    spacebrew::Engine space;                                 // the reverb every track sends to
    int presetSet = -1;
    float tapeSet = -1.0f;
};

std::unique_ptr<ChannelStrip> makeChannelStrip(double sampleRate);
std::unique_ptr<MasterStrip> makeMasterStrip(double sampleRate, int maxBlock);

// Sets a tape stage for an amount 0..1: more level into the tape, and the output pulled back to match.
void setTapeAmount(spacebrew::Stage& tape, float amount, bool master) noexcept;

} // namespace musicbrew
