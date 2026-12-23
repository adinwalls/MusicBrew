// The Android app's own AudioClip::load: Ogg Vorbis at the engine's rate, which is what the instruments are stored as.
// (The Pop!_OS app reads more kinds of file, in src/engine/AudioClip.cpp, with libraries Android does not have.)
#include "AudioClip.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>

#define STB_VORBIS_HEADER_ONLY
#include "../vendor/stb/stb_vorbis.c"

namespace musicbrew
{

std::vector<float> AudioClip::peaks(int count) const { return std::vector<float>((size_t) std::max(0, count), 0.0f); }

std::shared_ptr<const AudioClip> AudioClip::load(const std::string& path, double engineRate, std::string& error, bool mono)
{
    int problem = 0;
    stb_vorbis* f = stb_vorbis_open_filename(path.c_str(), &problem, nullptr);
    if (!f) { error = "Could not read " + path; return nullptr; }
    const stb_vorbis_info info = stb_vorbis_get_info(f);
    const int frames = (int) stb_vorbis_stream_length_in_samples(f);
    if (frames <= 0 || std::fabs((double) info.sample_rate - engineRate) > 0.5) { stb_vorbis_close(f); error = "Not at the engine's rate: " + path; return nullptr; }
    auto clip = std::make_shared<AudioClip>();
    clip->left.resize((size_t) frames);
    clip->right.resize(mono ? 0 : (size_t) frames);
    std::vector<float> spare(mono || info.channels < 2 ? 4096 : 0);
    int at = 0;
    while (at < frames)
    {
        // With one channel asked for from a stereo file the decoder still hands them out separately.
        float* to[2] = { clip->left.data() + at, !spare.empty() ? spare.data() : clip->right.data() + at };
        const int got = stb_vorbis_get_samples_float(f, 2, to, spare.empty() ? frames - at : std::min(frames - at, (int) spare.size()));
        if (got <= 0) break;
        at += got;
    }
    stb_vorbis_close(f);
    if (at <= 0) { error = "Could not decode " + path; return nullptr; }
    if (!mono && info.channels < 2) clip->right = clip->left;
    clip->sampleRate = engineRate;
    clip->path = path;
    return clip;
}

} // namespace musicbrew
