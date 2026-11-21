// MusicBrew - tempo and beat finding.
// 1. Onset strength: how much the spectrum rises from one short frame to the next.
// 2. Autocorrelation of that curve picks the rough tempo (with a preference for 80-150 BPM).
// 3. A comb of evenly spaced beats is slid over the whole recording to find the exact tempo and the beat positions.
#include "Tempo.hpp"

#include <algorithm>
#include <cmath>
#include <complex>

namespace musicbrew
{
namespace
{
constexpr int kSize = 1024, kHop = 256;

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

double at(const std::vector<float>& e, double x)
{
    if (x < 0.0 || x >= (double) e.size() - 1.0) return 0.0;
    const size_t i = (size_t) x;
    const double f = x - (double) i;
    return e[i] * (1.0 - f) + e[i + 1] * f;
}
} // namespace

TempoEstimate findTempo(const float* left, const float* right, long frames, double sampleRate)
{
    TempoEstimate out;
    frames = std::min(frames, (long) (600.0 * sampleRate));
    const long count = (frames - kSize) / kHop;
    if (count < (long) (8.0 * sampleRate / kHop)) return out;          // under 8 seconds: not enough to go on
    const double fps = sampleRate / kHop;

    // Onset strength, and the same for the bass alone (to guess the downbeat).
    std::vector<float> env((size_t) count, 0.0f), low((size_t) count, 0.0f), window(kSize), prev(kSize / 2, 0.0f), mag(kSize / 2);
    for (int i = 0; i < kSize; ++i) window[(size_t) i] = 0.5f - 0.5f * std::cos(2.0f * (float) M_PI * (float) i / (float) kSize);
    std::vector<std::complex<float>> buf(kSize);
    const int lowBins = std::max(2, (int) (150.0 * kSize / sampleRate));
    for (long n = 0; n < count; ++n)
    {
        const long at0 = n * kHop;
        for (int i = 0; i < kSize; ++i) buf[(size_t) i] = { (left[at0 + i] + (right ? right[at0 + i] : left[at0 + i])) * 0.5f * window[(size_t) i], 0.0f };
        fft(buf);
        float flux = 0.0f, fluxLow = 0.0f;
        for (int k = 1; k < kSize / 2; ++k)
        {
            mag[(size_t) k] = std::log1p(100.0f * std::abs(buf[(size_t) k]));
            const float d = mag[(size_t) k] - prev[(size_t) k];
            if (d > 0.0f) { flux += d; if (k <= lowBins) fluxLow += d; }
            prev[(size_t) k] = mag[(size_t) k];
        }
        env[(size_t) n] = flux; low[(size_t) n] = fluxLow;
    }
    // Take away the slow-moving average so only the peaks are left.
    {
        std::vector<float> smooth(env.size());
        const int half = (int) (0.5 * fps);
        double sum = 0.0; int have = 0;
        for (long n = -half; n < count; ++n)
        {
            if (n + half < count) { sum += env[(size_t) (n + half)]; ++have; }
            if (n - half - 1 >= 0) { sum -= env[(size_t) (n - half - 1)]; --have; }
            if (n >= 0) smooth[(size_t) n] = (float) (sum / std::max(1, have));
        }
        for (long n = 0; n < count; ++n) env[(size_t) n] = std::max(0.0f, env[(size_t) n] - smooth[(size_t) n]);
    }

    // Rough tempo from the autocorrelation, 60 to 200 BPM.
    const int minLag = (int) (fps * 60.0 / 200.0), maxLag = (int) (fps * 60.0 / 60.0);
    auto ac = [&](int lag) { double s = 0.0; for (long n = 0; n + lag < count; ++n) s += (double) env[(size_t) n] * env[(size_t) (n + lag)]; return s / (double) (count - lag); };
    std::vector<double> acs((size_t) maxLag * 2 + 2, 0.0);
    for (int lag = minLag / 2; lag <= maxLag * 2; ++lag) acs[(size_t) lag] = ac(lag);
    double best = -1.0; int bestLag = 0;
    for (int lag = minLag; lag <= maxLag; ++lag)
    {
        const double bpm = 60.0 * fps / lag, oct = std::log2(bpm / 110.0);
        const double prior = std::exp(-0.5 * oct * oct / (0.7 * 0.7));
        const double score = (acs[(size_t) lag] + 0.5 * acs[(size_t) (lag * 2)] + 0.25 * acs[(size_t) (lag / 2)]) * prior;
        if (score > best) { best = score; bestLag = lag; }
    }
    if (bestLag == 0 || best <= 0.0) return out;

    // Exact tempo and beat positions: the comb that collects the most onset strength over the whole recording.
    std::vector<float> soft(env.size());
    for (long n = 0; n < count; ++n)
        soft[(size_t) n] = 0.5f * env[(size_t) n] + 0.25f * (n > 0 ? env[(size_t) (n - 1)] : 0.0f) + 0.25f * (n + 1 < count ? env[(size_t) (n + 1)] : 0.0f);
    auto comb = [&](double period, double phase) { double s = 0.0; for (double x = phase; x < (double) count - 1.0; x += period) s += at(soft, x); return s; };
    double period = bestLag, phase = 0.0, top = -1.0;
    for (int pass = 0; pass < 3; ++pass)       // coarse to fine
    {
        const double span = pass == 0 ? 0.02 : pass == 1 ? 0.002 : 0.0003, step = span / 20.0, centre = period;
        for (double f = -span; f <= span + 1e-12; f += step)
        {
            const double p = centre * (1.0 + f);
            for (double ph = 0.0; ph < p; ph += 0.5)
            {
                const double s = comb(p, ph);
                if (s > top) { top = s; period = p; phase = ph; }
            }
        }
        if (pass < 2) top = -1.0;
    }
    // Recordings made to a click are nearly always at a whole or half BPM: use it if it fits about as well.
    double bpm = 60.0 * fps / period;
    const double round = std::round(bpm * 2.0) / 2.0;
    if (std::fabs(round - bpm) < 0.12)
    {
        const double p = 60.0 * fps / round;
        double s = -1.0, phR = 0.0;
        for (double ph = 0.0; ph < p; ph += 0.5) { const double v = comb(p, ph); if (v > s) { s = v; phR = ph; } }
        if (s > 0.97 * top) { bpm = round; period = p; phase = phR; top = s; }
    }
    // How much the beat stands out against the same comb half a beat off.
    double mean = 0.0; int m = 0;
    for (double ph = 0.0; ph < period; ph += 1.0, ++m) mean += comb(period, ph);
    mean /= std::max(1, m);
    out.confidence = mean > 0.0 ? top / mean : 0.0;
    // The "one" is guessed from the bass: the beat of the four that the low end hits hardest.
    double lowSum[4] = {};
    int beat = 0;
    for (double x = phase; x < (double) count - 1.0; x += period, ++beat) lowSum[beat % 4] += std::max({ at(low, x - 1.0), at(low, x), at(low, x + 1.0) });
    out.downbeat = (int) (std::max_element(lowSum, lowSum + 4) - lowSum);
    out.bpm = bpm;
    // A frame's rise is felt about where the new frame's window starts to count (measured with clicks at known times).
    out.firstBeat = (phase * kHop + kSize * 0.5) / sampleRate + 0.005;
    return out;
}

// Key finding: how much of each of the twelve notes the recording holds (from the peaks of long spectra),
// compared with what each major and minor key usually holds (the profiles from Sha'ath's KeyFinder).
KeyEstimate findKey(const float* left, const float* right, long frames, double sampleRate)
{
    KeyEstimate out;
    const int size = 16384, hop = 8192;
    frames = std::min(frames, (long) (600.0 * sampleRate));
    if (frames < size * 4) return out;
    std::vector<float> window((size_t) size);
    for (int i = 0; i < size; ++i) window[(size_t) i] = 0.5f - 0.5f * std::cos(2.0f * (float) M_PI * (float) i / (float) size);
    std::vector<std::complex<float>> buf((size_t) size);
    std::vector<float> mag((size_t) size / 2);
    double fine[36] = {};                                    // three bins to a semitone, to cope with a recording tuned off 440
    const int lo = std::max(2, (int) (60.0 * size / sampleRate)), hi = std::min(size / 2 - 2, (int) (2100.0 * size / sampleRate));
    for (long at0 = 0; at0 + size <= frames; at0 += hop)
    {
        for (int i = 0; i < size; ++i) buf[(size_t) i] = { (left[at0 + i] + (right ? right[at0 + i] : left[at0 + i])) * 0.5f * window[(size_t) i], 0.0f };
        fft(buf);
        for (int k = lo - 1; k <= hi + 1; ++k) mag[(size_t) k] = std::abs(buf[(size_t) k]);
        double frame[36] = {}, total = 0.0;
        for (int k = lo; k <= hi; ++k)
        {
            const float m = mag[(size_t) k];
            if (m <= mag[(size_t) k - 1] || m < mag[(size_t) k + 1]) continue;      // peaks only: notes, not noise
            // The true peak lies between bins: a parabola through the three points finds it.
            const double a = mag[(size_t) k - 1], b = m, c = mag[(size_t) k + 1], bend = a - 2.0 * b + c, shift = bend < -1e-12 ? 0.5 * (a - c) / bend : 0.0;
            const double hz = ((double) k + shift) * sampleRate / size;
            const double note = 69.0 + 12.0 * std::log2(hz / 440.0);
            const int bin = (((int) std::lround(note * 3.0)) % 36 + 36) % 36;
            const double w = std::sqrt((double) m);
            frame[bin] += w; total += w;
        }
        if (total > 1e-6) for (int i = 0; i < 36; ++i) fine[i] += frame[i] / total;   // every moment counts the same, loud or quiet
    }
    double tuned[3] = {};
    for (int i = 0; i < 36; ++i) tuned[i % 3] += fine[i];
    int centre = 0;                                          // bins 0, 3, 6.. are notes at 440 tuning; 1 is a third of a semitone sharp, 2 flat
    if (tuned[1] > tuned[centre]) centre = 1;
    if (tuned[2] > tuned[centre]) centre = 2;
    double chroma[12], sum = 0.0;
    for (int n = 0; n < 12; ++n)
    {
        const int c = n * 3 + (centre == 2 ? -1 : centre);
        chroma[n] = fine[(c + 36) % 36] + 0.5 * (fine[(c + 35) % 36] + fine[(c + 1) % 36]);
        sum += chroma[n];
    }
    if (sum < 1e-9) return out;
    static const double major[12] = { 6.6, 2.0, 3.5, 2.3, 4.6, 4.0, 2.5, 5.2, 2.4, 3.7, 2.3, 3.4 };
    static const double minor[12] = { 6.5, 2.7, 3.5, 5.4, 2.6, 3.5, 2.5, 5.2, 4.0, 2.7, 4.3, 3.2 };
    auto correlate = [&](const double* profile, int root)
    {
        double mc = 0.0, mp = 0.0;
        for (int i = 0; i < 12; ++i) { mc += chroma[i]; mp += profile[i]; }
        mc /= 12.0; mp /= 12.0;
        double num = 0.0, dc = 0.0, dp = 0.0;
        for (int i = 0; i < 12; ++i)
        {
            const double c = chroma[(i + root) % 12] - mc, p = profile[i] - mp;
            num += c * p; dc += c * c; dp += p * p;
        }
        return num / std::sqrt(std::max(1e-12, dc * dp));
    };
    for (int root = 0; root < 12; ++root)
    {
        out.candidates.push_back({ root, false, correlate(major, root) });
        out.candidates.push_back({ root, true, correlate(minor, root) });
    }
    std::sort(out.candidates.begin(), out.candidates.end(), [](const auto& a, const auto& b) { return a.score > b.score; });
    out.confidence = out.candidates[0].score - out.candidates[1].score;
    out.candidates.resize(4);
    return out;
}

} // namespace musicbrew
