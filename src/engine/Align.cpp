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
constexpr int kBands = 24, kCeps = 12;

struct Features
{
    std::vector<float> shape;      // kCeps numbers per frame: the sound's colour, with the voice's own average colour taken out
    std::vector<float> level;      // dB
    std::vector<float> onset;      // 0..1: how much new sound starts here (a syllable, a consonant, a change of note)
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

float percentile(std::vector<float> v, double p)
{
    if (v.empty()) return 0.0f;
    const size_t k = (size_t) ((double) (v.size() - 1) * p);
    std::nth_element(v.begin(), v.begin() + (long) k, v.end());
    return v[k];
}

// What each 10 ms of a take sounds like. Everything is measured against the take itself (its own loudness,
// its own average colour), so a quiet take matches a loud one and one voice matches another.
Features describe(const float* x, long n, double sr, int hop)
{
    const int size = 2048, inner = 1024;
    Features f;
    f.frames = std::max<long>(0, n / hop);
    const size_t frames = (size_t) f.frames;
    f.shape.assign(frames * kCeps, 0.0f); f.level.assign(frames, -120.0f);
    f.onset.assign(frames, 0.0f); f.sounding.assign(frames, 0);
    if (!frames) return f;
    std::vector<float> window((size_t) size);
    for (int i = 0; i < size; ++i) window[(size_t) i] = 0.5f - 0.5f * std::cos(2.0f * (float) M_PI * (float) i / (float) size);
    // 24 overlapping bands from 100 Hz to 8 kHz, evenly spaced the way the ear hears pitch.
    auto mel = [](double hz) { return 2595.0 * std::log10(1.0 + hz / 700.0); };
    auto hertz = [](double m) { return 700.0 * (std::pow(10.0, m / 2595.0) - 1.0); };
    double edge[kBands + 2];
    for (int b = 0; b < kBands + 2; ++b) edge[b] = hertz(mel(100.0) + (mel(std::min(8000.0, sr * 0.45)) - mel(100.0)) * b / (kBands + 1)) * size / sr;   // in bins
    std::vector<float> bands(frames * kBands), total(frames);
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
            if (i >= (size - inner) / 2 && i < (size + inner) / 2) energy += (double) v * v;
        }
        f.level[(size_t) k] = (float) (10.0 * std::log10(energy / inner + 1e-12));
        fft(buf);
        double sum = 0.0;
        for (int b = 0; b < kBands; ++b)
        {
            double e = 0.0;
            for (int q = std::max(1, (int) std::ceil(edge[b])); q <= std::min(size / 2 - 1, (int) std::floor(edge[b + 2])); ++q)
                e += std::norm(buf[(size_t) q]) * std::max(0.0, std::min((q - edge[b]) / (edge[b + 1] - edge[b]), (edge[b + 2] - q) / (edge[b + 2] - edge[b + 1])));
            bands[(size_t) k * kBands + (size_t) b] = (float) e; sum += e;
        }
        total[(size_t) k] = (float) sum;
    }
    // Singing is whatever stands well clear of the quietest parts of the take.
    const float top = percentile(f.level, 0.95), floor = percentile(f.level, 0.05);
    const float gate = std::max(top - 40.0f, std::min(floor + 10.0f, top - 12.0f));
    long sung = 0;
    for (size_t k = 0; k < frames; ++k) { f.sounding[k] = f.level[k] > gate; sung += f.sounding[k]; }
    const float ref = std::max(1e-20f, percentile(total, 0.95));
    for (float& v : bands) v = std::log(v / ref + 1e-4f);         // loudness in each band, against the take's own loud moments
    // Onsets: how much louder the bands have become over 20 ms.
    std::vector<float> rises;
    for (size_t k = 2; k < frames; ++k)
    {
        float up = 0.0f;
        for (int b = 0; b < kBands; ++b) up += std::max(0.0f, bands[k * kBands + (size_t) b] - bands[(k - 2) * kBands + (size_t) b]);
        f.onset[k] = up / kBands;
        if (f.sounding[k]) rises.push_back(f.onset[k]);
    }
    const float strong = rises.empty() ? 0.0f : percentile(rises, 0.97);
    for (float& v : f.onset) v = strong > 1e-6f ? std::min(1.0f, v / strong) : 0.0f;
    // Colour: the band loudnesses with the take's average taken out, boiled down to 12 numbers of even size.
    if (sung < 2) return f;
    double mean[kBands] = {};
    for (size_t k = 0; k < frames; ++k) if (f.sounding[k]) for (int b = 0; b < kBands; ++b) mean[b] += bands[k * kBands + (size_t) b];
    for (double& v : mean) v /= (double) sung;
    float basis[kCeps][kBands];
    for (int c = 0; c < kCeps; ++c) for (int b = 0; b < kBands; ++b) basis[c][b] = (float) std::cos(M_PI * (c + 1) * (b + 0.5) / kBands);
    double spread[kCeps] = {};
    for (size_t k = 0; k < frames; ++k)
        for (int c = 0; c < kCeps; ++c)
        {
            float v = 0.0f;
            for (int b = 0; b < kBands; ++b) v += (bands[k * kBands + (size_t) b] - (float) mean[b]) * basis[c][b];
            f.shape[k * kCeps + (size_t) c] = v;
            if (f.sounding[k]) spread[c] += (double) v * v;
        }
    for (int c = 0; c < kCeps; ++c)
    {
        const float inv = spread[c] > 1e-12 ? (float) (1.0 / std::sqrt(spread[c] / (double) sung)) : 0.0f;
        for (size_t k = 0; k < frames; ++k) f.shape[k * kCeps + (size_t) c] *= inv;
    }
    return f;
}

// The clear onsets of a take: frame numbers, in order.
std::vector<long> onsetsOf(const Features& f)
{
    std::vector<long> out;
    for (long k = 3; k + 3 < f.frames; ++k)
    {
        const float v = f.onset[(size_t) k];
        if (v < 0.5f || v <= f.onset[(size_t) k - 1]) continue;
        bool peak = true;
        for (long q = k - 3; q <= k + 3; ++q) if (f.onset[(size_t) q] > v) peak = false;
        if (peak) out.push_back(k);
    }
    return out;
}

// An onset's place to a fraction of a frame.
double exactly(const Features& f, long k)
{
    const double l = f.onset[(size_t) k - 1], c = f.onset[(size_t) k], r = f.onset[(size_t) k + 1], bend = l - 2.0 * c + r;
    return (double) k + (bend < 0.0 ? std::clamp(0.5 * (l - r) / bend, -0.5, 0.5) : 0.0);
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

// How it works, in two steps.
// 1. A rough route: every 10 ms of the lead is compared with every 10 ms of the double within `reach`, and the
//    cheapest way through is found. Single moments of two different voices compare poorly, so each comparison
//    is averaged over the 0.2 s either side of it: it is the pattern of syllables that has to fit, not one instant.
// 2. The clear onsets of the double (syllables, consonants, changes of note) are each paired with the lead's
//    onset that the route puts them at. Only those pairs move anything: between them the shift glides from one
//    to the next. Held notes, breaths and the ends of notes (where a lead with reverb rings on and a dry double
//    stops) decide nothing.
TimeMap alignTakes(const float* lead, long leadFrames, const float* dbl, long dblFrames, double sampleRate, double reach)
{
    TimeMap map;
    const int hop = (int) std::lround(sampleRate * map.hop);
    const Features a = describe(lead, leadFrames, sampleRate, hop), b = describe(dbl, dblFrames, sampleRate, hop);
    const long n = a.frames, m = b.frames;
    map.source.resize((size_t) n); map.trust.assign((size_t) n, 0.0f);
    for (long i = 0; i < n; ++i) map.source[(size_t) i] = (double) i * map.hop;       // start from "leave it where it is"
    if (n < 20 || m < 20) return map;

    const int band = std::max(4, (int) std::lround(reach / map.hop)), width = 2 * band + 1;
    const float huge = std::numeric_limits<float>::max() / 4.0f, turn = 0.06f;
    // How different lead frame i and double frame i + d - band are: 0 the same sound, about 1 quite different.
    std::vector<float> differ((size_t) n * width, 0.0f);
    for (long i = 0; i < n; ++i)
        for (int d = 0; d < width; ++d)
        {
            const long j = i + d - band;
            float v;
            if (j < 0 || j >= m) v = a.sounding[(size_t) i] ? 0.3f : 0.15f;
            else
            {
                const bool si = a.sounding[(size_t) i], sj = b.sounding[(size_t) j];
                if (si && sj)
                {
                    const float* p = &a.shape[(size_t) i * kCeps]; const float* q = &b.shape[(size_t) j * kCeps];
                    float sum = 0.0f;
                    for (int k = 0; k < kCeps; ++k) sum += (p[k] - q[k]) * (p[k] - q[k]);
                    v = 0.5f * std::sqrt(sum / kCeps);
                }
                else v = si || sj ? 0.3f : 0.15f;     // one sings and the other does not: cheap, so a note that rings on longer in one take pulls nothing
                v += std::fabs(a.onset[(size_t) i] - b.onset[(size_t) j]);
            }
            differ[(size_t) i * width + (size_t) d] = v + 0.1f * (float) std::abs(d - band) / (float) band;   // when in doubt, stay put
        }
    {   // Average along time (twice over 0.2 s: a gentle hump 0.2 s either side).
        std::vector<double> run((size_t) n + 1);
        std::vector<float> col((size_t) n);
        const long half = 10;
        for (int d = 0; d < width; ++d)
            for (int pass = 0; pass < 2; ++pass)
            {
                run[0] = 0.0;
                for (long i = 0; i < n; ++i) run[(size_t) i + 1] = run[(size_t) i] + differ[(size_t) i * width + (size_t) d];
                for (long i = 0; i < n; ++i) { const long lo = std::max<long>(0, i - half), hi = std::min<long>(n, i + half + 1); col[(size_t) i] = (float) ((run[(size_t) hi] - run[(size_t) lo]) / (double) (hi - lo)); }
                for (long i = 0; i < n; ++i) differ[(size_t) i * width + (size_t) d] = col[(size_t) i];
            }
    }

    // The cheapest route through the grid of (lead frame, double frame) pairs, staying within `reach` of
    // straight ahead. Steps are 1:1, 1:2 and 2:1, so the route never runs at more than double or half speed.
    std::vector<float> cost((size_t) n * width, huge);
    std::vector<uint8_t> from((size_t) n * width, 0);
    auto inside = [&](long i, long j) { const long d = j - i + band; return d >= 0 && d < width && j >= 0 && j < m; };
    auto at = [&](long i, long j) -> size_t { return (size_t) i * width + (size_t) (j - i + band); };
    for (long j = 0; j <= std::min<long>(band, m - 1); ++j) cost[at(0, j)] = differ[at(0, j)] + turn * (float) j;   // may start a little in
    for (long i = 1; i < n; ++i)
        for (long j = std::max<long>(0, i - band); j <= std::min<long>(m - 1, i + band); ++j)
        {
            const float d = differ[at(i, j)];
            float best = huge; uint8_t how = 0;
            if (j >= 1 && inside(i - 1, j - 1)) if (const float c = cost[at(i - 1, j - 1)]; c < huge && c + d < best) { best = c + d; how = 1; }
            if (j >= 2 && inside(i - 1, j - 2)) if (const float c = cost[at(i - 1, j - 2)]; c < huge && c + d + turn < best) { best = c + d + turn; how = 2; }
            if (i >= 2 && j >= 1 && inside(i - 2, j - 1)) if (const float c = cost[at(i - 2, j - 1)]; c < huge && c + 2.0f * d + turn < best) { best = c + 2.0f * d + turn; how = 3; }
            if (how) { cost[at(i, j)] = best; from[at(i, j)] = how; }
        }
    long endJ = -1; float endCost = huge;
    for (long j = std::max<long>(0, n - 1 - band); j <= std::min<long>(m - 1, n - 1 + band); ++j)
        if (const float c = cost[at(n - 1, j)]; c < huge && c + turn * (float) std::labs(j - (n - 1)) < endCost) { endCost = c + turn * (float) std::labs(j - (n - 1)); endJ = j; }
    if (endJ < 0) return map;
    std::vector<double> match((size_t) n, -1.0);
    for (long i = n - 1, j = endJ; i >= 0 && j >= 0;)
    {
        match[(size_t) i] = (double) j;
        const uint8_t how = from[at(i, j)];
        if (how == 1) { --i; --j; }
        else if (how == 2) { --i; j -= 2; }
        else if (how == 3) { match[(size_t) i - 1] = (double) j - 0.5; i -= 2; --j; }
        else break;
    }
    for (long i = 0; i < n; ++i) if (match[(size_t) i] < 0.0) match[(size_t) i] = (double) i;
    for (long i = 1; i < n; ++i) match[(size_t) i] = std::max(match[(size_t) i], match[(size_t) i - 1]);

    // Pair each clear onset of the double with the lead's onset the route puts it at (within 60 ms of the route).
    struct Pair { double lead, dbl; float strength; size_t onset; bool sure; };
    std::vector<Pair> pairs;
    const std::vector<long> leadOnsets = onsetsOf(a), dblOnsets = onsetsOf(b);
    for (size_t which = 0; which < dblOnsets.size(); ++which)
    {
        const long q = dblOnsets[which];
        const long i = (long) (std::lower_bound(match.begin(), match.end(), (double) q) - match.begin());
        if (i >= n) continue;
        const double routed = i > 0 && match[(size_t) i] > match[(size_t) i - 1] ? (double) i - (match[(size_t) i] - (double) q) / (match[(size_t) i] - match[(size_t) i - 1]) : (double) i;
        long best = -1;
        for (long p : leadOnsets) if (std::fabs((double) p - routed) <= 6.0 && (best < 0 || std::fabs((double) p - routed) < std::fabs((double) best - routed))) best = p;
        if (best < 0) continue;
        Pair pr { exactly(a, best), exactly(b, q), std::min(a.onset[(size_t) best], b.onset[(size_t) q]), which, true };
        // Always forwards and never wildly: a pair that would need more than 2.5 times or less than 0.4 times the speed
        // loses to its neighbour, the weaker of the two going.
        bool keep = true;
        while (!pairs.empty())
        {
            const double dl = pr.lead - pairs.back().lead, dd = pr.dbl - pairs.back().dbl;
            if (dl > 0.0 && dd >= 0.4 * dl && dd <= 2.5 * dl) break;
            if (pairs.back().strength < pr.strength) pairs.pop_back(); else { keep = false; break; }
        }
        if (keep) pairs.push_back(pr);
    }
    {   // A pair more than 100 ms away from what its neighbours say is a mistake.
        std::vector<Pair> good;
        for (size_t k = 0; k < pairs.size(); ++k)
        {
            std::vector<double> near;
            for (size_t q = k >= 2 ? k - 2 : 0; q < std::min(pairs.size(), k + 3); ++q) near.push_back(pairs[q].dbl - pairs[q].lead);
            std::sort(near.begin(), near.end());
            if (std::fabs(pairs[k].dbl - pairs[k].lead - near[near.size() / 2]) <= 10.0) good.push_back(pairs[k]);
        }
        pairs.swap(good);
    }
    {   // Where fewer than 45% of the double's onsets (over 3 s either side) found a partner, the two takes are not
        // singing the same thing: the pairs there are chance, and the double is left where it is.
        std::vector<int> paired(dblOnsets.size(), -1);
        for (size_t k = 0; k < pairs.size(); ++k) paired[pairs[k].onset] = (int) k;
        std::vector<Pair> kept;
        for (size_t k = 0, lo = 0, hi = 0; k < dblOnsets.size(); ++k)
        {
            while (dblOnsets[lo] < dblOnsets[k] - 300) ++lo;
            while (hi < dblOnsets.size() && dblOnsets[hi] <= dblOnsets[k] + 300) ++hi;
            int found = 0;
            for (size_t q = lo; q < hi; ++q) found += paired[q] >= 0;
            Pair pr;
            if ((double) found >= 0.45 * (double) (hi - lo)) { if (paired[k] < 0) continue; pr = pairs[(size_t) paired[k]]; }
            else { const double here = exactly(b, dblOnsets[k]); pr = { here, here, 0.0f, k, false }; }
            if (!kept.empty() && (pr.lead <= kept.back().lead || pr.dbl < kept.back().dbl)) { if (pr.sure || !kept.back().sure) continue; kept.pop_back(); if (!kept.empty() && (pr.lead <= kept.back().lead || pr.dbl < kept.back().dbl)) continue; }
            kept.push_back(pr);
        }
        pairs.swap(kept);
    }
    long sure = 0;
    for (const auto& p : pairs) sure += p.sure;
    map.matched = dblOnsets.empty() ? 0.0 : (double) sure / (double) dblOnsets.size();
    if (std::getenv("MB_ALIGN_DEBUG")) for (const auto& p : pairs) std::fprintf(stderr, "lead %.2f s double %+.0f ms%s\n", p.lead * map.hop, (p.dbl - p.lead) * 1000.0 * map.hop, p.sure ? "" : " (left)");
    if (map.matched < 0.4) return map;      // on the whole not the same performance: nothing is moved

    // The shift glides from pair to pair, and holds before the first and after the last.
    size_t next = 0;
    for (long i = 0; i < n; ++i)
    {
        while (next < pairs.size() && pairs[next].lead < (double) i) ++next;
        double shift, away; bool sureHere;
        if (next == 0) { shift = pairs[0].dbl - pairs[0].lead; away = pairs[0].lead - (double) i; sureHere = pairs[0].sure; }
        else if (next == pairs.size()) { shift = pairs.back().dbl - pairs.back().lead; away = (double) i - pairs.back().lead; sureHere = pairs.back().sure; }
        else
        {
            const Pair& l = pairs[next - 1]; const Pair& r = pairs[next];
            const double x = (r.lead - l.lead) > 1e-9 ? ((double) i - l.lead) / (r.lead - l.lead) : 0.0;
            shift = (l.dbl - l.lead) + x * ((r.dbl - r.lead) - (l.dbl - l.lead));
            away = std::min((double) i - l.lead, r.lead - (double) i); sureHere = ((double) i - l.lead < r.lead - (double) i ? l : r).sure;
        }
        double j = (double) i + shift;
        if (i > 0) j = std::clamp(j, map.source[(size_t) i - 1] / map.hop + 0.3, map.source[(size_t) i - 1] / map.hop + 3.0);   // always forwards, never wildly
        map.source[(size_t) i] = std::clamp(j, 0.0, (double) (m - 1)) * map.hop;
        map.trust[(size_t) i] = sureHere && away <= 50.0 ? 1.0f : 0.0f;       // within half a second of a pair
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
