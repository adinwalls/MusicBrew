// MusicBrew - lining a vocal double up with its lead.
// 1. alignTakes() compares the two takes and works out, for every moment of the lead, which moment
//    of the double belongs there (a time map).
// 2. stretchToMap() re-times the double along that map without changing its pitch.
// Both run off the audio thread, on whole takes.
#pragma once

#include <vector>

namespace musicbrew
{

struct TimeMap
{
    double hop = 0.01;              // seconds between entries
    std::vector<double> source;     // source[i]: the time in the double (seconds) that belongs at lead time i * hop
    std::vector<float> trust;       // 1 near a place where the two takes were matched, 0 elsewhere
    double matched = 0.0;           // 0..1: how many of the double's clear onsets (syllables, consonants) found their partner in the lead
    double at(double seconds) const;                 // the double's time for a lead time
    double averageShift() const;                     // mean |source - lead time| where trusted, in seconds
};

// Both takes mono at `sampleRate`, laid on the same timeline (sample 0 of each is the same moment).
// `reach` is how far apart, in seconds, the same syllable may be in the two takes.
TimeMap alignTakes(const float* lead, long leadFrames, const float* dbl, long dblFrames, double sampleRate, double reach = 0.6);

// Re-times stereo audio along the map. tightness 0 leaves the timing alone, 1 follows the lead fully.
// The result has `outFrames` samples and starts at the same moment as the input.
void stretchToMap(const float* inL, const float* inR, long inFrames, double sampleRate, const TimeMap& map, double tightness,
                  long outFrames, std::vector<float>& outL, std::vector<float>& outR);

// Re-times stereo audio evenly, without changing its pitch: the result lasts `rate` times as long as the input.
void stretchBy(const float* inL, const float* inR, long inFrames, double sampleRate, double rate, std::vector<float>& outL, std::vector<float>& outR);

} // namespace musicbrew
