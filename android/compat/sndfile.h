// The few libsndfile calls AppController writes with (exports), for Android, where libsndfile is not used:
// a stereo or mono WAV of 24-bit or float samples. Reading is in ../ReadAudio.cpp.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

using sf_count_t = int64_t;
struct SF_INFO { sf_count_t frames; int samplerate, channels, format, sections, seekable; };
enum { SF_FORMAT_WAV = 0x010000, SF_FORMAT_PCM_24 = 0x0003, SF_FORMAT_FLOAT = 0x0006, SFM_WRITE = 0x20 };
struct SNDFILE { std::FILE* f; int channels, rate; bool real; uint64_t bytes; bool failed; };

inline void mbWavHeader(SNDFILE* s)
{
    unsigned char h[44]; const uint32_t each = s->real ? 4 : 3, data = (uint32_t) std::min<uint64_t>(s->bytes, 0xffffff00u);
    auto put = [&](int at, uint32_t v, int n) { for (int i = 0; i < n; ++i) h[at + i] = (unsigned char) (v >> (8 * i)); };
    std::memcpy(h, "RIFF", 4); put(4, 36 + data + (data & 1), 4); std::memcpy(h + 8, "WAVEfmt ", 8); put(16, 16, 4); put(20, s->real ? 3 : 1, 2);
    put(22, (uint32_t) s->channels, 2); put(24, (uint32_t) s->rate, 4); put(28, (uint32_t) (s->rate * s->channels) * each, 4); put(32, (uint32_t) s->channels * each, 2); put(34, each * 8, 2);
    std::memcpy(h + 36, "data", 4); put(40, data, 4);
    s->failed |= std::fwrite(h, 1, 44, s->f) != 44;
}
inline SNDFILE* sf_open(const char* path, int, SF_INFO* i)
{
    std::FILE* f = std::fopen(path, "wb");
    if (!f) return nullptr;
    auto* s = new SNDFILE { f, i->channels, i->samplerate, (i->format & 0xf) == SF_FORMAT_FLOAT, 0, false };
    mbWavHeader(s);
    return s;
}
inline sf_count_t sf_writef_float(SNDFILE* s, const float* x, sf_count_t frames)
{
    std::vector<unsigned char> b;
    const size_t n = (size_t) (frames * s->channels), each = s->real ? 4 : 3;
    for (size_t at = 0; at < n; )
    {
        const size_t m = std::min<size_t>(n - at, 65536);
        b.resize(m * each);
        if (s->real) std::memcpy(b.data(), x + at, m * 4);
        else for (size_t k = 0; k < m; ++k)
        {
            const long v = std::clamp(std::lrintf(x[at + k] * 8388607.0f), -8388608L, 8388607L);
            b[3 * k] = (unsigned char) v; b[3 * k + 1] = (unsigned char) (v >> 8); b[3 * k + 2] = (unsigned char) (v >> 16);
        }
        s->failed |= std::fwrite(b.data(), 1, b.size(), s->f) != b.size();
        s->bytes += b.size(); at += m;
    }
    return s->failed ? 0 : frames;
}
inline int sf_close(SNDFILE* s)
{
    if (s->bytes & 1) std::fputc(0, s->f);
    s->failed |= std::fseek(s->f, 0, SEEK_SET) != 0;
    mbWavHeader(s);
    const bool bad = std::fclose(s->f) != 0 || s->failed;
    delete s;
    return bad ? 1 : 0;
}
