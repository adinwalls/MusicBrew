// MusicBrew - an audio clip held in memory: stereo, at the engine's sample rate, never changed
// once created, so the audio thread can read it without locks.
#pragma once

#include <memory>
#include <string>
#include <vector>

namespace musicbrew
{

struct AudioClip
{
    std::vector<float> left, right;
    double sampleRate = 48000.0;
    std::string name;
    std::string path;          // the file it was loaded from (empty if made in memory)

    long frames() const { return (long) left.size(); }

    // Loudest sample in each of `count` equal slices, for drawing the waveform.
    std::vector<float> peaks(int count) const;

    // Reads WAV, FLAC, OGG or MP3 and converts it to stereo at `engineRate`.
    // Returns nullptr and fills `error` if the file cannot be read. Never call on the audio thread.
    // With `mono` only the first channel is kept, in `left`, and `right` stays empty (drum samples).
    static std::shared_ptr<const AudioClip> load(const std::string& path, double engineRate, std::string& error, bool mono = false);
};

} // namespace musicbrew
