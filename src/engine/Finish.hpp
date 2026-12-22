// MusicBrew - the finishing that belongs to a built-in sound: tape wobble, tremolo, tone, drive, chorus and compression.
// It is what turns bare samples into a finished instrument, and it is set by the sound, not by the user.
// The settings never change once a sound is loaded; the state belongs to one track. Reverb and echo are not here: they are
// put on the track as a SpaceBrew effect, where they can be seen and changed.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace musicbrew
{

struct Finish
{
    float level = 1.0f;                  // into the chain: every sound meets the drive and the compressor at the same loudness
    float out = 1.0f;                    // out of it
    float lowCut = 30.0f;                // Hz
    bool steep = false;                  // the low cut twice over, for recordings with room rumble
    float drive = 0.0f, low = 0.0f, high = 0.0f;      // 0..1; dB below about 120 Hz; dB above about 6 kHz
    float chorus = 0.0f, chorusHz = 0.5f;
    float comp = 0.0f;
    float tremolo = 0.0f, tremoloHz = 5.0f;           // side to side
    float tape = 0.0f;                   // 1: the wobble of a worn cassette
    float spin = 0.0f, spinHz = 5.6f;    // a turning speaker: louder and higher as it comes round, the other side the other way
    float dark = 0.0f, opens = 1.0f;     // a soft low-pass at this many Hz (0: off), slowly opening to `opens` times that and closing again
    bool on = false;                     // false: the sound is left as it is
};

class FinishState
{
public:
    // UI thread.
    FinishState() { for (auto& z : chorusLine) z.assign(kLine, 0.0f); for (auto& z : tapeLine) z.assign(kLine, 0.0f); for (auto& z : spinLine) z.assign(kLine, 0.0f); }

    // Audio thread, in place.
    void process(const Finish& f, uint64_t id, float* l, float* r, int n, double sampleRate) noexcept
    {
        if (!f.on) return;
        if (id != made || sampleRate != rate) prepare(f, id, sampleRate);
        const double dr = 1.0 + 5.0 * f.drive, undrive = 1.0 / std::pow(dr, 0.75);
        const double up = 1.0 - std::exp(-1.0 / (0.008 * rate)), down = 1.0 - std::exp(-1.0 / (0.12 * rate));
        const double makeUp = std::pow(10.0, 4.0 * f.comp / 20.0);
        for (int i = 0; i < n; ++i)
        {
            double x[2] = { l[i] * f.level, r[i] * f.level };
            if (f.tape > 0.0f)
            {
                const double d = (118.0 + f.tape * (110.0 * wave(tapeA) + 9.0 * wave(tapeB))) * rate / 48000.0;
                turn(tapeA, 0.55); turn(tapeB, 6.1);
                for (int s = 0; s < 2; ++s) { tapeLine[s][at & (kLine - 1)] = (float) x[s]; x[s] = read(tapeLine[s], d); }
            }
            if (f.dark > 0.0f)
            {
                const double w = 0.5 + 0.5 * wave(sweep - 0.19); turn(sweep, 0.09);
                for (int s = 0; s < 2; ++s)
                {
                    shut[s] += darkA * (x[s] - shut[s]); open[s] += darkB * (x[s] - open[s]);
                    x[s] = shut[s] + w * (open[s] - shut[s]);
                }
            }
            if (f.spin > 0.0f)
            {
                const double w = wave(round);
                for (int s = 0; s < 2; ++s) { spinLine[s][at & (kLine - 1)] = (float) x[s]; x[s] = read(spinLine[s], (40.0 + (s ? -26.0 : 26.0) * w) * rate / 48000.0) * (1.0 + (s ? -f.spin : f.spin) * w); }
                turn(round, f.spinHz);
            }
            if (f.tremolo > 0.0f) { const double w = f.tremolo * wave(trem); turn(trem, f.tremoloHz); x[0] *= 1.0 + w; x[1] *= 1.0 - w; }
            for (int s = 0; s < 2; ++s)
            {
                double y = cut[s].go(x[s]);
                if (f.steep) y = cut2[s].go(y);
                y = lowShelf[s].go(y);
                if (f.drive > 0.0f)
                {
                    // tanh, averaged between one sample and the next, so the harmonics it adds do not fold back down
                    const double in = y * dr + 0.22 * f.drive, step = in - before[s];
                    const double t = std::fabs(step) < 1e-5 ? std::tanh(0.5 * (in + before[s])) : (lnCosh(in) - lnCosh(before[s])) / step;
                    before[s] = in;
                    y = centre[s].go((1.0 - 0.8 * f.drive) * y + 0.8 * f.drive * t * undrive * 1.4);
                }
                x[s] = highShelf[s].go(y);
            }
            if (f.chorus > 0.0f)
            {
                const double mid = 0.5 * (belowL.go(x[0]) + belowR.go(x[1]));           // the lows stay in the middle
                const double h[2] = { aboveL.go(x[0]), aboveR.go(x[1]) };
                double o[2] = { 0.0, 0.0 };
                for (int s = 0; s < 2; ++s) chorusLine[s][at & (kLine - 1)] = (float) h[s];
                for (int t = 0; t < 3; ++t)
                    for (int s = 0; s < 2; ++s) o[s] += read(chorusLine[s ^ (t & 1)], (7.0 + 3.5 * t + 2.2 * wave(chor[t] + t / 3.0 + 0.25 * s)) * 0.001 * rate);
                for (int t = 0; t < 3; ++t) turn(chor[t], f.chorusHz * (1.0 + 0.13 * t));
                for (int s = 0; s < 2; ++s) x[s] = mid + h[s] * (1.0 - 0.35 * f.chorus) + o[s] * 0.42 * f.chorus;
            }
            if (f.comp > 0.0f)
            {
                const double loud = std::max(std::fabs(x[0]), std::fabs(x[1]));
                follow += (loud - follow) * (loud > follow ? up : down);
                const double g = (follow > 0.16 ? std::pow(follow / 0.16, -0.72 * f.comp) : 1.0) * makeUp;
                x[0] *= g; x[1] *= g;
            }
            ++at;
            l[i] = (float) ceiling(x[0] * f.out); r[i] = (float) ceiling(x[1] * f.out);
        }
        for (auto* q : { cut, cut2, lowShelf, highShelf, centre }) for (int s = 0; s < 2; ++s) q[s].rest();
        for (auto* q : { &belowL, &belowR, &aboveL, &aboveR }) q->rest();
        if (follow < 1e-12) follow = 0.0;
        for (int s = 0; s < 2; ++s) { if (!(std::fabs(shut[s]) > 1e-15)) shut[s] = 0.0; if (!(std::fabs(open[s]) > 1e-15)) open[s] = 0.0; }
    }

private:
    struct Filter
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        double go(double x) noexcept { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
        void rest() noexcept { if (!(std::fabs(z1) > 1e-15)) z1 = 0; if (!(std::fabs(z2) > 1e-15)) z2 = 0; }     // no denormals left ringing; a NaN goes too
        void clear() noexcept { z1 = z2 = 0; }
        void pass(bool high, double hz, double rate) noexcept
        {
            const double w = 2 * M_PI * std::min(hz, 0.45 * rate) / rate, c = std::cos(w), al = std::sin(w) / 1.414, a0 = 1 + al, k = high ? 1 + c : 1 - c;
            b0 = k / 2 / a0; b1 = (high ? -k : k) / a0; b2 = b0; a1 = -2 * c / a0; a2 = (1 - al) / a0; clear();
        }
        void shelf(bool high, double hz, double dB, double rate) noexcept
        {
            const double A = std::pow(10.0, dB / 40), w = 2 * M_PI * hz / rate, c = std::cos(w), q = std::sqrt(2.0 * A) * std::sin(w), h = high ? -1 : 1;
            const double a0 = (A + 1) + h * (A - 1) * c + q;
            b0 = A * ((A + 1) - h * (A - 1) * c + q) / a0; b1 = h * 2 * A * ((A - 1) - h * (A + 1) * c) / a0; b2 = A * ((A + 1) - h * (A - 1) * c - q) / a0;
            a1 = -h * 2 * ((A - 1) + h * (A + 1) * c) / a0; a2 = ((A + 1) + h * (A - 1) * c - q) / a0; clear();
        }
    };
    static constexpr uint32_t kLine = 4096;
    static double lnCosh(double x) noexcept { x = std::fabs(x); return x + std::log1p(std::exp(-2 * x)) - 0.6931471805599453; }
    // Leaves everything below 0.7 alone and rounds off what is above, so the hardest hit stays under full scale.
    static double ceiling(double x) noexcept { const double a = std::fabs(x); return a <= 0.7 ? x : std::copysign(0.7 + 0.28 * std::tanh((a - 0.7) / 0.28), x); }
    static double wave(double phase) noexcept { return std::sin(2 * M_PI * phase); }
    void turn(double& phase, double hz) noexcept { phase += hz / rate; if (phase >= 1.0) phase -= 1.0; }
    double read(const std::vector<float>& z, double d) const noexcept
    {
        d = std::clamp(d, 0.0, (double) kLine - 2.0);
        const uint32_t k = (uint32_t) d; const double f = d - k;
        return z[(at - k) & (kLine - 1)] * (1 - f) + z[(at - k - 1) & (kLine - 1)] * f;
    }
    void prepare(const Finish& f, uint64_t id, double sampleRate) noexcept
    {
        made = id; rate = sampleRate; follow = 0.0;
        for (int s = 0; s < 2; ++s)
        {
            cut[s].pass(true, f.lowCut, rate); cut2[s].pass(true, f.lowCut, rate); centre[s].pass(true, 18.0, rate); before[s] = 0.0;
            lowShelf[s].shelf(false, 120.0, f.low, rate); highShelf[s].shelf(true, 6000.0, f.high, rate);
            std::fill(chorusLine[s].begin(), chorusLine[s].end(), 0.0f); std::fill(tapeLine[s].begin(), tapeLine[s].end(), 0.0f); std::fill(spinLine[s].begin(), spinLine[s].end(), 0.0f);
            shut[s] = open[s] = 0.0;
        }
        darkA = 1.0 - std::exp(-2 * M_PI * std::min((double) f.dark, 0.4 * rate) / rate); darkB = 1.0 - std::exp(-2 * M_PI * std::min((double) f.dark * f.opens, 0.4 * rate) / rate);
        belowL.pass(false, 180.0, rate); belowR.pass(false, 180.0, rate); aboveL.pass(true, 180.0, rate); aboveR.pass(true, 180.0, rate);
    }

    std::vector<float> chorusLine[2], tapeLine[2], spinLine[2];
    double shut[2] = {}, open[2] = {}, darkA = 0.0, darkB = 0.0, sweep = 0.0, round = 0.0;
    Filter cut[2], cut2[2], lowShelf[2], highShelf[2], centre[2], belowL, belowR, aboveL, aboveR;
    double before[2] = {}, follow = 0.0, trem = 0.0, tapeA = 0.0, tapeB = 0.0, chor[3] = {}, rate = 0.0;
    uint32_t at = 0;
    uint64_t made = 0;                   // the instrument the filters are set for
};

} // namespace musicbrew
