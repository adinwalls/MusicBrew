// MusicBrew - the analog signal path: an Airwindows Console8 channel and tape on every track, a
// Console8 bus and tape on the master, and SpaceBrew as the shared reverb ("Space") that every
// track can send to. All Airwindows code is MIT (Chris Johnson) and compiled unmodified.
//
// The pieces are created off the audio thread (they allocate) and then only processed on it.
#pragma once

#include "../../engines/space-brew/src/core/SpaceBrew.hpp"
#include <atomic>
#include <memory>

namespace musicbrew
{

// ToTape8 parameter numbers.
enum { kTapeInput = 0, kTapeTilt, kTapeShape, kTapeFlutter, kTapeFlutterSpeed, kTapeBias, kTapeHeadBump, kTapeHeadFreq, kTapeOutput };

// Drive: a saturator you push the signal into. The knob is how hard (up to +18 dB into it); the
// level is brought back automatically, so turning it up adds colour, not loudness. Which saturator
// is a choice (still being auditioned): Airwindows Tube2, Channel9 (three consoles) or Density2.
enum DriveModel { kDriveTube, kDriveNeve, kDriveApi, kDriveSsl, kDriveDensity, kNumDriveModels };
const char* driveModelName(int model);
const char* driveModelId(int model);

struct DriveUnit
{
    std::unique_ptr<spacebrew::Stage> tube, channel, density;
    int modelSet = -1;                  // audio thread
    float pre = 1.0f, makeup = 1.0f;    // smoothed gains
    double eIn = 0.0, eOut = 0.0;       // running energy before and after, for the automatic level match
    std::atomic<float> heat { 0.0f };   // estimated distortion in percent, for the light (peak-hold; the UI takes it)

    // In place, n samples. amount 0..1; at 0 the caller should skip it altogether.
    void process(float* l, float* r, int n, float amount, int model, double sampleRate) noexcept;
    float takeHeat() noexcept { return heat.exchange(0.0f, std::memory_order_relaxed); }
};
std::unique_ptr<DriveUnit> makeDriveUnit(double sampleRate);

struct ChannelStrip
{
    std::unique_ptr<DriveUnit> drive;
    std::unique_ptr<spacebrew::Stage> in, tape, out;   // Console8 Channel In, ToTape8, Console8 Channel Out
    float tapeSet = -1.0f;                             // the tape amount the stage is set for (audio thread)
};

struct MasterStrip
{
    std::unique_ptr<spacebrew::Stage> busIn, tape, busOut;   // Console8 Buss In, ToTape8, Console8 Buss Out
    std::unique_ptr<DriveUnit> drive;
    spacebrew::Engine space;                                 // the reverb every track sends to
    int presetSet = -1;
    float tapeSet = -1.0f;
};

std::unique_ptr<ChannelStrip> makeChannelStrip(double sampleRate);
std::unique_ptr<MasterStrip> makeMasterStrip(double sampleRate, int maxBlock);

// Sets a tape stage for an amount 0..1: more level into the tape, and the output pulled back to match.
void setTapeAmount(spacebrew::Stage& tape, float amount, bool master) noexcept;

} // namespace musicbrew
