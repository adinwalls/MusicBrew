// MusicBrew - vocal alignment (see Align.hpp).
#include "Align.hpp"
#include "../../vendor/signalsmith/signalsmith-stretch.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>

namespace musicbrew
{
namespace
{
constexpr int kBands = 20;

struct Features
{
    std::vector<float> shape;      // kBands numbers per frame: the spectrum's shape, length 1
    std::vector<float> level;      // dB
    std::vector<float> rise;       // how sharply the level is rising (onsets)
    std::vector<uint8_t> sounding;
    long frames = 0;
};

void fft(std::vector<std::complex<float>>& a)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i)
    {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const float ang = -2.0f * (float) M_PI / (float) len;
        const std::complex<float> wl(std::cos(ang), std::sin(ang));
        for (size_t i = 0; i < n; i += len)
        {
            std::complex<float> w(1.0f, 0.0f);
            for (size_t k = 0; k < len / 2; ++k, w *= wl)
            {
                const auto u = a[i + k], v = a[i + k + len / 2] * w;
                a[i + k] = u + v; a[i + k + len / 2] = u - v;
            }
        }
    }
}

// What each 10 ms of a take sounds like: its level, and the shape of its spectrum in 20 bands from 100 Hz to 8 kHz.
Features describe(const float* x, long n, double sr, int hop)
{
    const int size = 1024;
    Features f;
    f.frames = std::max<long>(0, n / hop);
    f.shape.assign((size_t) f.frames * kBands, 0.0f); f.level.assign((size_t) f.frames, -120.0f);
    f.rise.assign((size_t) f.frames, 0.0f); f.sounding.assign((size_t) f.frames, 0);
    std::vector<float> window((size_t) size);
    for (int i = 0; i < size; ++i) window[(size_t) i] = 0.5f - 0.5f * std::cos(2.0f * (float) M_PI * (float) i / (float) size);
    int edge[kBands + 1];
    for (int b = 0; b <= kBands; ++b) edge[b] = std::clamp((int) std::lround(100.0 * std::pow(80.0, (double) b / kBands) * size / sr), 1, size / 2 - 1);
    std::vector<std::complex<float>> buf((size_t) size);
    for (long k = 0; k < f.frames; ++k)
    {
        const long centre = k * hop + hop / 2;
        double energy = 0.0;
        for (int i = 0; i < size; ++i)
        {
            const long at = centre - size / 2 + i;
            const float v = at >= 0 && at < n ? x[at] : 0.0f;
            buf[(size_t) i] = { v * window[(size_t) i], 0.0f };
            energy += (double) v * v;
        }
        f.level[(size_t) k] = (float) (10.0 * std::log10(energy / size + 1e-12));
        fft(buf);
        float* s = &f.shape[(size_t) k * kBands];
        double norm = 0.0;
        for (int b = 0; b < kBands; ++b)
        {
            double e = 0.0;
            for (int q = edge[b]; q < std::max(edge[b] + 1, edge[b + 1]); ++q) e += std::norm(buf[(size_t) q]);
            s[b] = (float) std::log1p(2000.0 * std::sqrt(e));
            norm += (double) s[b] * s[b];
        }
        const float inv = norm > 1e-12 ? (float) (1.0 / std::sqrt(norm)) : 0.0f;
        for (int b = 0; b < kBands; ++b) s[b] *= inv;
    }
    // Singing is whatever stands well clear of the quietest parts of the take.
    std::vector<float> sorted(f.level);
    std::sort(sorted.begin(), sorted.end());
    if (!sorted.empty())
    {
        const float top = sorted[(size_t) ((sorted.size() - 1) * 0.95)], floor = sorted[(size_t) ((sorted.size() - 1) * 0.05)];
        const float gate = std::max(top - 40.0f, std::min(floor + 10.0f, top - 12.0f));
        for (long k = 0; k < f.frames; ++k)
        {
            f.sounding[(size_t) k] = f.level[(size_t) k] > gate;
            if (k >= 2) f.rise[(size_t) k] = std::clamp((std::max(f.level[(size_t) k], gate) - std::max(f.level[(size_t) k - 2], gate)) / 20.0f, 0.0f, 1.0f);
        }
    }
    return f;
}
} // namespace

double TimeMap::at(double seconds) const
{
    if (source.empty()) return seconds;
    const double x = seconds / hop;
    if (x <= 0.0) return source.front() + seconds;                       // before and after the map: carry on at normal speed
    if (x >= (double) source.size() - 1.0) return source.back() + (seconds - (double) (source.size() - 1) * hop);
    const size_t i = (size_t) x;
    return source[i] + (source[i + 1] - source[i]) * (x - (double) i);
}

double TimeMap::averageShift() const
{
    double sum = 0.0, weight = 0.0;
    for (size_t i = 0; i < source.size(); ++i) { const double w = i < trust.size() ? trust[i] : 1.0; sum += w * std::fabs(source[i] - (double) i * hop); weight += w; }
    return weight > 0.0 ? sum / weight : 0.0;
}

TimeMap alignTakes(const float* lead, long leadFrames, const float* dbl, long dblFrames, double sampleRate, double reach)
{
    TimeMap map;
    const int hop = (int) std::lround(sampleRate * map.hop);
    const Features a = describe(lead, leadFrames, sampleRate, hop), b = describe(dbl, dblFrames, sampleRate, hop);
    const long n = a.frames, m = b.frames;
    map.source.resize((size_t) n); map.trust.assign((size_t) n, 0.0f);
    for (long i = 0; i < n; ++i) map.source[(size_t) i] = (double) i * map.hop;       // start from "leave it where it is"
    if (n < 20 || m < 20) return map;

    // How different two frames are: 0 the same sound, about 1 quite different.
    auto differ = [&](long i, long j)
    {
        const bool si = a.sounding[(size_t) i], sj = b.sounding[(size_t) j];
        if (!si && !sj) return 0.15f;                 // silence against silence: free to slide, at a small price
        if (si != sj) return 0.55f;                   // one sings, the other does not: dearer than a good match, cheaper than
                                                      // forcing the wrong syllable in (so a missed line is left as a gap)
        const float* p = &a.shape[(size_t) i * kBands]; const float* q = &b.shape[(size_t) j * kBands];
        float dot = 0.0f;
        for (int k = 0; k < kBands; ++k) dot += p[k] * q[k];
        return std::min(1.0f, (1.0f - dot) * 6.0f) + 0.6f * std::fabs(a.rise[(size_t) i] - b.rise[(size_t) j]);
    };

    // The cheapest route through the grid of (lead frame, double frame) pairs, staying within `reach` of
    // straight ahead. Steps are 1:1, 1:2 and 2:1, so the double is never stretched or squeezed beyond double or half.
    const int band = std::max(4, (int) std::lround(reach / map.hop)), width = 2 * band + 1;
    const float huge = std::numeric_limits<float>::max() / 4.0f, turn = 0.06f;
    std::vector<float> cost((size_t) n * width, huge);
    std::vector<uint8_t> from((size_t) n * width, 0);
    auto cell = [&](long i, long j) -> float* { const long d = j - i + band; return d >= 0 && d < width && j >= 0 && j < m ? &cost[(size_t) i * width + (size_t) d] : nullptr; };
    for (long j = 0; j <= std::min<long>(band, m - 1); ++j) *cell(0, j) = differ(0, j) + turn * (float) j;   // may start a little in
    for (long i = 1; i < n; ++i)
        for (long j = std::max<long>(0, i - band); j <= std::min<long>(m - 1, i + band); ++j)
        {
            const float d = differ(i, j);
            float best = huge; uint8_t how = 0;
            if (const float* c = j >= 1 ? cell(i - 1, j - 1) : nullptr; c && *c < huge && *c + d < best) { best = *c + d; how = 1; }
            if (const float* c = j >= 2 ? cell(i - 1, j - 2) : nullptr; c && *c < huge && *c + d + turn < best) { best = *c + d + turn; how = 2; }
            if (const float* c = (i >= 2 && j >= 1) ? cell(i - 2, j - 1) : nullptr; c && *c < huge && *c + 2.0f * d + turn < best) { best = *c + 2.0f * d + turn; how = 3; }
            if (how) { *cell(i, j) = best; from[(size_t) i * width + (size_t) (j - i + band)] = how; }
        }
    long endJ = -1; float endCost = huge;
    for (long j = std::max<long>(0, n - 1 - band); j <= std::min<long>(m - 1, n - 1 + band); ++j)
        if (const float* c = cell(n - 1, j); c && *c + turn * (float) std::labs(j - (n - 1)) < endCost) { endCost = *c + turn * (float) std::labs(j - (n - 1)); endJ = j; }
    if (endJ < 0) return map;
    std::vector<double> match((size_t) n, -1.0);
    std::vector<float> badness((size_t) n, 0.0f);
    std::vector<uint8_t> voiced((size_t) n, 0);       // either take is singing at this point of the route
    for (long i = n - 1, j = endJ; i >= 0 && j >= 0;)
    {
        match[(size_t) i] = (double) j; badness[(size_t) i] = differ(i, j); voiced[(size_t) i] = a.sounding[(size_t) i] || b.sounding[(size_t) j];
        const uint8_t how = from[(size_t) i * width + (size_t) (j - i + band)];
        if (how == 1) { --i; --j; }
        else if (how == 2) { --i; j -= 2; }
        else if (how == 3) { match[(size_t) i - 1] = (double) j - 0.5; badness[(size_t) i - 1] = badness[(size_t) i]; voiced[(size_t) i - 1] = voiced[(size_t) i]; i -= 2; --j; }
        else break;
    }
    for (long i = 0; i < n; ++i) if (match[(size_t) i] < 0.0) match[(size_t) i] = (double) i;

    // Trust: where the two takes really are the same sounds (averaged over a quarter of a second each way).
    // Silence carries no information either way and takes its trust from the singing around it.
    std::vector<float> trust((size_t) n, 0.0f);
    for (long i = 0; i < n; ++i)
    {
        double sum = 0.0; int count = 0;
        for (long k = std::max<long>(0, i - 25); k <= std::min<long>(n - 1, i + 25); ++k)
            if (voiced[(size_t) k]) { sum += badness[(size_t) k]; ++count; }
        trust[(size_t) i] = count >= 5 ? (float) std::clamp((0.5 - sum / count) / 0.2, 0.0, 1.0) : -1.0f;
        if (std::getenv("MB_ALIGN_DEBUG") && i % 50 == 0) std::fprintf(stderr, "t %.1f badness %.2f trust %.2f shift %.0f ms\n", i * map.hop, count ? sum / count : -1.0, trust[(size_t) i], (match[(size_t) i] - i) * 10.0);
    }
    for (long i = 0, last = -1; i <= n; ++i)          // fill the silences from their neighbours
        if (i == n || trust[(size_t) i] >= 0.0f)
        {
            for (long k = last + 1; k < i; ++k)
                trust[(size_t) k] = last < 0 ? (i < n ? trust[(size_t) i] : 0.0f) : i == n ? trust[(size_t) last] : std::min(trust[(size_t) last], trust[(size_t) i]);
            last = i;
        }
    // The shift (double minus lead), faded out where it is not trusted, then smoothed so the stretch never jerks.
    std::vector<double> shift((size_t) n), smooth((size_t) n);
    for (long i = 0; i < n; ++i) shift[(size_t) i] = (match[(size_t) i] - (double) i) * trust[(size_t) i];
    for (int pass = 0; pass < 2; ++pass)
    {
        for (long i = 0; i < n; ++i)
        {
            double sum = 0.0; int count = 0;
            for (long k = std::max<long>(0, i - 3); k <= std::min<long>(n - 1, i + 3); ++k) { sum += shift[(size_t) k]; ++count; }
            smooth[(size_t) i] = sum / count;
        }
        shift.swap(smooth);
    }
    for (long i = 0; i < n; ++i)
    {
        double j = (double) i + shift[(size_t) i];
        if (i > 0) j = std::clamp(j, map.source[(size_t) i - 1] / map.hop + 0.3, map.source[(size_t) i - 1] / map.hop + 3.0);   // always forwards, never wildly
        map.source[(size_t) i] = std::clamp(j, 0.0, (double) (m - 1)) * map.hop;
        map.trust[(size_t) i] = trust[(size_t) i];
    }
    return map;
}

// `source(o)`: where in the input the sound for output sample `o` comes from.
template <class Source>
static void stretchAlong(const float* inL, const float* inR, long inFrames, double sampleRate, Source source,
                         long outFrames, std::vector<float>& outL, std::vector<float>& outR)
{
    outL.assign((size_t) std::max<long>(0, outFrames), 0.0f); outR.assign((size_t) std::max<long>(0, outFrames), 0.0f);
    if (outFrames <= 0 || inFrames <= 0) return;

    signalsmith::stretch::SignalsmithStretch<float> stretch;
    stretch.presetDefault(2, (float) sampleRate);
    const int inLat = stretch.inputLatency(), outLat = stretch.outputLatency(), block = 256;
    // The stretcher is fed a little ahead of where it is working and answers a little behind, so it is run
    // from before the start (on silence) and its first answers are thrown away.
    const long lead = ((outLat + 4 * stretch.blockSamples()) / block + 1) * block;
    std::vector<float> feedL, feedR, gotL((size_t) block), gotR((size_t) block);
    double fed = source((double) -lead) + inLat;          // the next input position to hand over (fractional part carried)
    long written = -lead - outLat;                         // the output position of the next sample that comes back
    for (long p = -lead; written < outFrames; p += block)
    {
        const double upTo = source((double) (p + block)) + inLat;
        const long first = (long) std::floor(fed), count = std::max<long>(0, (long) std::floor(upTo) - first);
        feedL.resize((size_t) count); feedR.resize((size_t) count);
        for (long i = 0; i < count; ++i)
        {
            const long at = first + i;
            feedL[(size_t) i] = at >= 0 && at < inFrames ? inL[at] : 0.0f;
            feedR[(size_t) i] = at >= 0 && at < inFrames ? inR[at] : 0.0f;
        }
        fed = (double) (first + count);
        float* in[2] = { feedL.data(), feedR.data() };
        float* out[2] = { gotL.data(), gotR.data() };
        stretch.process(in, (int) count, out, block);
        for (int i = 0; i < block; ++i, ++written)
            if (written >= 0 && written < outFrames) { outL[(size_t) written] = gotL[(size_t) i]; outR[(size_t) written] = gotR[(size_t) i]; }
    }
}

void stretchToMap(const float* inL, const float* inR, long inFrames, double sampleRate, const TimeMap& map, double tightness,
                  long outFrames, std::vector<float>& outL, std::vector<float>& outR)
{
    tightness = std::clamp(tightness, 0.0, 1.0);
    stretchAlong(inL, inR, inFrames, sampleRate, [&](double o) { const double t = o / sampleRate; return (t + tightness * (map.at(t) - t)) * sampleRate; }, outFrames, outL, outR);
}

void stretchBy(const float* inL, const float* inR, long inFrames, double sampleRate, double rate, std::vector<float>& outL, std::vector<float>& outR)
{
    rate = std::clamp(rate, 0.25, 4.0);
    stretchAlong(inL, inR, inFrames, sampleRate, [rate](double o) { return o / rate; }, (long) std::llround((double) inFrames * rate), outL, outR);
}

} // namespace musicbrew
