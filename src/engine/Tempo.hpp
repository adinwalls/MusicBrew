// MusicBrew - finds the tempo of a recording and where its beats fall.
#pragma once

#include <vector>

namespace musicbrew
{

struct TempoEstimate
{
    double bpm = 0.0;          // 0: no steady beat found
    double firstBeat = 0.0;    // seconds from the start of the audio to a beat
    int downbeat = 0;          // which beat (0..3, counted from firstBeat) is most likely the "one"
    double confidence = 0.0;   // how much the beat stands out; below about 1.5 the answer is a guess
};

// Mono or stereo audio at `sampleRate`. Looks at up to ten minutes. Not for the audio thread.
TempoEstimate findTempo(const float* left, const float* right, long frames, double sampleRate);

struct KeyEstimate
{
    struct Candidate { int root = 0; bool minor = false; double score = 0.0; };   // root: 0 = C .. 11 = B
    std::vector<Candidate> candidates;    // most likely first; empty: nothing pitched to go on
    double confidence = 0.0;              // how far the first is ahead of the second (0..1); under 0.03 is a toss-up
};

// The key of a recording, with the runners-up. Mono or stereo at `sampleRate`; looks at up to ten minutes.
KeyEstimate findKey(const float* left, const float* right, long frames, double sampleRate);

} // namespace musicbrew
