// MusicBrew - audio file loading (libsndfile) and sample-rate conversion (libsamplerate).
#include "AudioClip.hpp"

#include <samplerate.h>
#if defined(MB_TABLET)
#include "../../android/ReadAudio.hpp"
#else
#include <sndfile.h>
#endif
#include <algorithm>
#include <cmath>

namespace musicbrew
{

std::vector<float> AudioClip::peaks(int count) const
{
    std::vector<float> out((size_t) std::max(0, count), 0.0f);
    const long n = frames();
    if (n == 0 || count <= 0) return out;
    for (int i = 0; i < count; ++i)
    {
        const long a = n * i / count, b = std::max(a + 1, n * (i + 1) / count);
        float p = 0.0f;
        for (long k = a; k < b && k < n; ++k) p = std::max(p, std::max(std::fabs(left[(size_t) k]), std::fabs(right[(size_t) k])));
        out[(size_t) i] = p;
    }
    return out;
}

std::shared_ptr<const AudioClip> AudioClip::load(const std::string& path, double engineRate, std::string& error, bool mono)
{
#if defined(MB_TABLET)
    AudioData data;
    if (!readAudio(path, data, error)) return nullptr;
    struct { int channels, samplerate; } info { data.channels, data.rate };
    std::vector<float> inter = std::move(data.samples);
    const long got = (long) (inter.size() / (size_t) info.channels);
#else
    SF_INFO info {};
    SNDFILE* f = sf_open(path.c_str(), SFM_READ, &info);
    if (f == nullptr) { error = sf_strerror(nullptr); return nullptr; }
    if (info.frames <= 0 || info.channels <= 0) { sf_close(f); error = "The file has no audio in it."; return nullptr; }
    if (info.frames > (sf_count_t) 48000 * 60 * 30) { sf_close(f); error = "The file is longer than 30 minutes."; return nullptr; }

    std::vector<float> inter((size_t) info.frames * (size_t) info.channels);
    const sf_count_t got = sf_readf_float(f, inter.data(), info.frames);
    sf_close(f);
    if (got <= 0) { error = "The file could not be decoded."; return nullptr; }
#endif

    // To stereo: mono is copied to both sides; extra channels are ignored. (`mono` keeps one channel.)
    const int ch = mono ? 1 : 2;
    std::vector<float> stereo;
    if (info.channels == ch) { stereo = std::move(inter); stereo.resize((size_t) got * (size_t) ch); }      // as it is: no second copy of a long file
    else stereo.resize((size_t) got * (size_t) ch);
    for (long i = 0; info.channels != ch && i < (long) got; ++i)
    {
        const float l = inter[(size_t) i * (size_t) info.channels];
        const float r = info.channels > 1 ? inter[(size_t) i * (size_t) info.channels + 1] : l;
        if (mono) stereo[(size_t) i] = l; else { stereo[(size_t) i * 2] = l; stereo[(size_t) i * 2 + 1] = r; }
    }

    inter = {};

    if (std::fabs((double) info.samplerate - engineRate) > 0.5)
    {
        const double ratio = engineRate / (double) info.samplerate;
        std::vector<float> conv(((size_t) ((double) got * ratio) + 32) * (size_t) ch);
        SRC_DATA d {};
        d.data_in = stereo.data(); d.input_frames = (long) got;
        d.data_out = conv.data(); d.output_frames = (long) (conv.size() / (size_t) ch);
        d.src_ratio = ratio;
        const int rc = src_simple(&d, SRC_SINC_MEDIUM_QUALITY, ch);
        if (rc != 0) { error = src_strerror(rc); return nullptr; }
        conv.resize((size_t) d.output_frames_gen * (size_t) ch);
        stereo.swap(conv);
    }

    auto clip = std::make_shared<AudioClip>();
    if (mono) clip->left.swap(stereo);
    else
    {
        const size_t n = stereo.size() / 2;
        clip->left.resize(n); clip->right.resize(n);
        for (size_t i = 0; i < n; ++i) { clip->left[i] = stereo[2 * i]; clip->right[i] = stereo[2 * i + 1]; }
    }
    clip->sampleRate = engineRate;
    clip->path = path;
    const size_t slash = path.find_last_of('/');
    clip->name = slash == std::string::npos ? path : path.substr(slash + 1);
    const size_t dot = clip->name.find_last_of('.');
    if (dot != std::string::npos && dot > 0) clip->name.resize(dot);
    return clip;
}

} // namespace musicbrew
