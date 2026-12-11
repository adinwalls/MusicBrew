// MusicBrew - guessing the instrument on a track from its sound. See Guess.hpp.
#include "Guess.hpp"

#include <algorithm>
#include <cmath>
#include <complex>
#include <numeric>

namespace musicbrew
{

namespace
{

constexpr double kRate = 16000.0;      // everything is measured on a 16 kHz copy
constexpr int kHop = 320;              // 20 ms
constexpr int kWindow = 1024;          // 64 ms: long enough for two periods of a bass's lowest note
constexpr int kMinLag = 16, kMaxLag = 400;   // 1000 Hz down to 40 Hz

double median(std::vector<double> v)
{
    if (v.empty()) return 0.0;
    std::nth_element(v.begin(), v.begin() + (long) (v.size() / 2), v.end());
    return v[v.size() / 2];
}

// Mono at 16 kHz: a running average over each output sample's span, which is filter enough for these measures.
std::vector<float> toMono16k(const std::vector<float>& l, const std::vector<float>& r, double rate)
{
    const double step = rate / kRate;
    const size_t n = (size_t) ((double) l.size() / step);
    std::vector<float> out(n);
    const bool stereo = r.size() == l.size();
    for (size_t i = 0; i < n; ++i)
    {
        const size_t a = (size_t) ((double) i * step), b = std::min(l.size(), std::max(a + 1, (size_t) ((double) (i + 1) * step)));
        double s = 0.0;
        for (size_t j = a; j < b; ++j) s += stereo ? 0.5 * ((double) l[j] + r[j]) : (double) l[j];
        out[i] = (float) (s / (double) (b - a));
    }
    return out;
}

void fft(std::vector<std::complex<double>>& a)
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
        const double ang = -2.0 * M_PI / (double) len;
        const std::complex<double> wl(std::cos(ang), std::sin(ang));
        for (size_t i = 0; i < n; i += len)
        {
            std::complex<double> w(1.0, 0.0);
            for (size_t k = 0; k < len / 2; ++k, w *= wl)
            {
                const auto u = a[i + k], v = a[i + k + len / 2] * w;
                a[i + k] = u + v; a[i + k + len / 2] = u - v;
            }
        }
    }
}

// The pitch of one window (0 if it has none) and how clear it is, by the McLeod method: the first strong
// peak of the normalised self-similarity.
double pitchOf(const float* x, double& clarity)
{
    static thread_local std::vector<double> nsdf;
    nsdf.assign((size_t) kMaxLag + 2, 0.0);
    for (int lag = kMinLag - 1; lag <= kMaxLag + 1; ++lag)
    {
        double ac = 0.0, en = 0.0;
        for (int i = 0; i + lag < kWindow; ++i) { ac += (double) x[i] * x[i + lag]; en += (double) x[i] * x[i] + (double) x[i + lag] * x[i + lag]; }
        nsdf[(size_t) lag] = en > 1e-12 ? 2.0 * ac / en : 0.0;
    }
    double best = 0.0;
    for (int lag = kMinLag; lag <= kMaxLag; ++lag)
        if (nsdf[(size_t) lag] > nsdf[(size_t) lag - 1] && nsdf[(size_t) lag] >= nsdf[(size_t) lag + 1]) best = std::max(best, nsdf[(size_t) lag]);
    clarity = best;
    if (best < 0.5) return 0.0;
    for (int lag = kMinLag; lag <= kMaxLag; ++lag)
    {
        const double a = nsdf[(size_t) lag - 1], b = nsdf[(size_t) lag], c = nsdf[(size_t) lag + 1];
        if (b > a && b >= c && b >= 0.9 * best)
        {
            const double d = a - 2.0 * b + c, shift = std::fabs(d) > 1e-12 ? 0.5 * (a - c) / d : 0.0;
            return kRate / ((double) lag + shift);
        }
    }
    return 0.0;
}

} // namespace

Guess guessInstrument(const std::vector<float>& left, const std::vector<float>& right, double sampleRate)
{
    Guess g;
    if (left.empty() || sampleRate < 8000.0) return g;
    std::vector<float> x = toMono16k(left, right, sampleRate);
    if (x.size() < (size_t) kWindow * 4) return g;

    // Loudness every 20 ms, and which of those frames have sound in them.
    const int frames = (int) ((x.size() - (size_t) kWindow) / (size_t) kHop) + 1;
    std::vector<double> db((size_t) frames);
    double top = -200.0;
    for (int f = 0; f < frames; ++f)
    {
        double e = 0.0;
        const float* p = x.data() + (size_t) f * kHop;
        for (int i = 0; i < kHop * 2 && (size_t) f * kHop + (size_t) i < x.size(); ++i) e += (double) p[i] * p[i];
        db[(size_t) f] = 10.0 * std::log10(e / (kHop * 2.0) + 1e-12);
        top = std::max(top, db[(size_t) f]);
    }
    if (top < -70.0) return g;                                   // silence
    std::vector<int> active;
    for (int f = 0; f < frames; ++f) if (db[(size_t) f] > top - 35.0) active.push_back(f);
    // Twenty seconds of sound is plenty: take them from evenly across the track.
    const size_t most = (size_t) (20.0 * kRate / kHop);
    if (active.size() > most)
    {
        // Keep whole stretches (the measures below look at neighbouring frames), ten of them.
        std::vector<int> kept;
        const size_t piece = most / 10, gap = active.size() / 10;
        for (size_t k = 0; k < 10; ++k) for (size_t i = 0; i < piece; ++i) kept.push_back(active[k * gap + i]);
        active.swap(kept);
    }
    GuessFeatures& ft = g.features;
    ft.seconds = (double) active.size() * kHop / kRate;
    if (ft.seconds < 0.5) return g;

    // Pitch and spectrum of every frame that has sound.
    std::vector<double> pitch((size_t) frames, 0.0), clar((size_t) frames, 0.0), cent((size_t) frames, 0.0);
    std::vector<std::complex<double>> buf((size_t) kWindow);
    double lowE = 0.0, deepE = 0.0, allE = 0.0, centSum = 0.0, centW = 0.0, clarSum = 0.0;
    for (int f : active)
    {
        const float* p = x.data() + (size_t) f * kHop;
        pitch[(size_t) f] = pitchOf(p, clar[(size_t) f]);
        clarSum += clar[(size_t) f];
        for (int i = 0; i < kWindow; ++i) buf[(size_t) i] = (double) p[i] * (0.5 - 0.5 * std::cos(2.0 * M_PI * i / (kWindow - 1)));
        fft(buf);
        double e = 0.0, m = 0.0;
        for (int k = 1; k < kWindow / 2; ++k)
        {
            const double pw = std::norm(buf[(size_t) k]), hz = k * kRate / kWindow;
            e += pw; m += pw * hz;
            if (hz < 200.0) lowE += pw;
            if (hz < 110.0) deepE += pw;
        }
        allE += e;
        cent[(size_t) f] = e > 1e-12 ? m / e : 0.0;
        centSum += m; centW += e;
    }
    ft.clarity = clarSum / (double) active.size();
    ft.low = allE > 0.0 ? lowE / allE : 0.0;
    ft.deep = allE > 0.0 ? deepE / allE : 0.0;
    ft.centre = centW > 0.0 ? centSum / centW : 0.0;

    // Held notes: runs of neighbouring frames with a clear pitch that stays within a semitone.
    std::vector<double> pitches, wanders, decays, decayW, colours;
    int voicedFrames = 0;
    auto clear = [&](int f) { return clar[(size_t) f] > 0.8 && pitch[(size_t) f] > 0.0; };
    for (size_t a = 0; a < active.size();)
    {
        if (!clear(active[a])) { ++a; continue; }
        size_t b = a + 1;
        while (b < active.size() && active[b] == active[b - 1] + 1 && clear(active[b])
               && std::fabs(1200.0 * std::log2(pitch[(size_t) active[b]] / pitch[(size_t) active[b - 1]])) < 100.0) ++b;
        const int len = (int) (b - a);
        voicedFrames += len;
        for (size_t i = a; i < b; ++i) pitches.push_back(pitch[(size_t) active[i]]);
        if (len >= 6)                                            // 120 ms or more
        {
            // Leave out the first and last frame, where the note is starting or ending.
            double move = 0.0; int moves = 0;
            for (size_t i = a + 2; i + 1 < b; ++i) { move += std::fabs(1200.0 * std::log2(pitch[(size_t) active[i]] / pitch[(size_t) active[i - 1]])); ++moves; }
            if (moves > 0) wanders.push_back(move / moves);
            // The slope of the loudness across the note (least squares), in dB per second.
            double sx = 0, sy = 0, sxx = 0, sxy = 0; int n = 0;
            for (size_t i = a + 1; i + 1 < b; ++i) { const double t = (double) n * kHop / kRate, y = db[(size_t) active[i]]; sx += t; sy += y; sxx += t * t; sxy += t * y; ++n; }
            const double den = n * sxx - sx * sx;
            if (n >= 4 && den > 1e-9) { decays.push_back((n * sxy - sx * sy) / den); decayW.push_back(n); }
            // How much the tone colour moves while the note is held.
            double cm = 0.0; int cn = 0;
            for (size_t i = a + 1; i + 1 < b; ++i) { cm += cent[(size_t) active[i]]; ++cn; }
            cm /= std::max(1, cn);
            double cv = 0.0;
            for (size_t i = a + 1; i + 1 < b; ++i) cv += std::fabs(cent[(size_t) active[i]] - cm);
            if (cm > 1.0) colours.push_back(cv / std::max(1, cn) / cm);
        }
        a = b;
    }
    ft.voiced = (double) voicedFrames / (double) active.size();
    ft.pitch = median(pitches);
    ft.wander = median(wanders);
    ft.colour = median(colours);
    if (!decays.empty())
    {
        // The middle slope, counting long notes more.
        std::vector<size_t> order(decays.size());
        std::iota(order.begin(), order.end(), (size_t) 0);
        std::sort(order.begin(), order.end(), [&](size_t p, size_t q) { return decays[p] < decays[q]; });
        const double total = std::accumulate(decayW.begin(), decayW.end(), 0.0);
        double run = 0.0;
        for (size_t i : order) { run += decayW[i]; if (run >= total * 0.5) { ft.decay = decays[i]; break; } }
    }
    // How the loudness moves between neighbouring moments: a plucked string is falling most of the time.
    {
        std::vector<double> steps; int down = 0;
        for (size_t i = 1; i < active.size(); ++i)
            if (active[i] == active[i - 1] + 1) { const double d = db[(size_t) active[i]] - db[(size_t) active[i - 1]]; steps.push_back(d); down += d < -0.05; }
        ft.fall = median(steps) * kRate / kHop;
        ft.falling = steps.empty() ? 0.0 : (double) down / (double) steps.size();
    }
    // Sudden starts: the loudness jumps 8 dB or more inside 40 ms (counted once per jump).
    int hits = 0;
    auto jump = [&](int f) { return f >= 2 && db[(size_t) f] - db[(size_t) f - 2] > 8.0; };
    for (int f : active) if (jump(f) && !jump(f - 1)) ++hits;
    ft.hits = (double) hits / ft.seconds;

    // ---- the decision: each instrument scores 0 to 1 on the things that mark it out ----
    auto ramp = [](double v, double from, double to) { return std::clamp((v - from) / (to - from), 0.0, 1.0); };
    const double wavers = ramp(ft.wander, 5.0, 7.5);              // the pitch is alive inside each note, as a voice's is
    const double lowNote = ft.pitch > 0.0 ? 1.0 - ramp(ft.pitch, 110.0, 160.0) : 0.0;
    const double oneNote = ramp(ft.voiced, 0.85, 0.9) * ramp(ft.clarity, 0.9, 0.94);   // one clean note at a time
    const double rings = ramp(-ft.fall, 3.5, 6.5);                // the loudness is falling most of the time: plucked or struck
    const double holds = 1.0 - ramp(-ft.fall, 1.0, 4.0);          // notes stay level for as long as they are held
    const double calm = 1.0 - ramp(ft.hits, 2.0, 3.0);            // not a run of hits

    struct Score { const char* name; double value; };
    Score scores[] = {
        { "Drums",  (1.0 - ramp(ft.clarity, 0.5, 0.7)) * ramp(ft.hits, 0.8, 2.0) },
        { "Bass",   oneNote * lowNote * ramp(ft.low, 0.25, 0.4) * (1.0 - wavers) },
        { "Vocal",  ramp(ft.voiced, 0.2, 0.3) * (1.0 - lowNote) * wavers * calm },
        // What is left is told apart by how its notes behave. A plucked or struck note that rings out is
        // called a guitar (a piano does the same, and gets the same name); a steady held note is a synth.
        { "Guitar", ramp(ft.voiced, 0.15, 0.4) * ramp(ft.clarity, 0.68, 0.76) * (1.0 - lowNote * oneNote) * rings * (1.0 - wavers) * calm },
        { "Synth",  ramp(ft.voiced, 0.6, 0.85) * (1.0 - lowNote) * holds * (1.0 - wavers) * calm },
    };
    std::sort(std::begin(scores), std::end(scores), [](const Score& a, const Score& b) { return a.value > b.value; });
    g.confidence = scores[0].value - scores[1].value;
    if (scores[0].value >= 0.6 && g.confidence >= 0.25) g.name = scores[0].name;
    return g;
}

} // namespace musicbrew
