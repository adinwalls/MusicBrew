// MusicBrew - AmpBrew. See Amp.hpp.
#include "Amp.hpp"
#include "Engine.hpp"
#include <algorithm>
#include <cmath>

namespace musicbrew
{

const EffectKnob AmpInsert::kKnobs[pCount] = {
    { "drive", "Drive", 0.0f, 100.0f, 65.0f, "%" },
    { "blend", "Blend", 0.0f, 100.0f, 50.0f, "%" },            // 0: the guitar amp alone, 100: the bass amp alone
    { "tension", "Tension", 0.0f, 150.0f, 60.0f, "ms" },       // how far the bass amp trails the guitar amp
    { "tone", "Tone", 0.0f, 100.0f, 50.0f, "%" },
    { "width", "Width", 0.0f, 100.0f, 100.0f, "%" },           // 100: one amp on each side
    { "level", "Level", -24.0f, 12.0f, 0.0f, "dB" },
};

// A small guitar amp: little bottom, tight when pushed, a bright honk from a small speaker.
static const AmpInsert::Character kGuitarAmp { 140.0, 260.0, 7000.0, 0.22, 0.55, 1.0, 130.0, 0.85, 1900.0, 3.5, 4800.0, 1.0 };
// A small bass amp: the whole bottom goes into the valves, so it turns thick and woolly, through a darker speaker.
static const AmpInsert::Character kBassAmp { 32.0, 45.0, 3600.0, 0.12, 0.9, 0.8, 88.0, 1.9, 500.0, 1.5, 2700.0, 1.45 };

static constexpr int kOver = 4;
static constexpr double kMaxWait = 0.2;       // seconds of delay line

void AmpInsert::Biquad::lowpass(double sr, double hz, double q) noexcept
{
    const double w = 2 * M_PI * std::min(hz, sr * 0.45) / sr, al = std::sin(w) / (2 * q), c = std::cos(w), a0 = 1 + al;
    b0 = (1 - c) / 2 / a0; b1 = (1 - c) / a0; b2 = b0; a1 = -2 * c / a0; a2 = (1 - al) / a0;
}
void AmpInsert::Biquad::highpass(double sr, double hz, double q) noexcept
{
    const double w = 2 * M_PI * hz / sr, al = std::sin(w) / (2 * q), c = std::cos(w), a0 = 1 + al;
    b0 = (1 + c) / 2 / a0; b1 = -(1 + c) / a0; b2 = b0; a1 = -2 * c / a0; a2 = (1 - al) / a0;
}
void AmpInsert::Biquad::peak(double sr, double hz, double q, double db) noexcept
{
    const double A = std::pow(10.0, db / 40.0), w = 2 * M_PI * hz / sr, al = std::sin(w) / (2 * q), c = std::cos(w), a0 = 1 + al / A;
    b0 = (1 + al * A) / a0; b1 = -2 * c / a0; b2 = (1 - al * A) / a0; a1 = b1; a2 = (1 - al / A) / a0;
}

void AmpInsert::Voice::prepare(double sr, const Character& ch) noexcept
{
    c = ch;
    const double fast = sr * kOver;
    kIn = std::exp(-2 * M_PI * c.inputCut / fast);
    kMid = std::exp(-2 * M_PI * c.stageCut / fast);
    kTop = 1.0 - std::exp(-2 * M_PI * c.stageTop / fast);
    kUp = 1.0 - std::exp(-1.0 / (0.004 * fast));
    kDown = 1.0 - std::exp(-1.0 / (0.14 * fast));
    static const double q[3] = { 0.5177, 0.7071, 1.9319 };          // sixth-order Butterworth
    for (int i = 0; i < 3; ++i) down[i].lowpass(fast, std::min(19000.0, sr * 0.42), q[i]);
    speaker.highpass(sr, c.speakerHz, c.speakerQ);
    voice.peak(sr, c.midHz, 0.9, c.midDb);
    setTone(sr, 0.5);
}

void AmpInsert::Voice::setTone(double sr, double tone) noexcept
{
    const double hz = c.topHz * std::pow(2.0, (tone - 0.5) * 2.4);   // just over an octave either way
    cut[0].lowpass(sr, hz, 0.54); cut[1].lowpass(sr, hz, 1.31);      // fourth order: a speaker stops quickly
}

// One valve's curve: it gives way gently one way and sooner the other.
static inline double bend(double x) noexcept { return x >= 0.0 ? std::tanh(x) : 1.4 * std::tanh(x / 1.4); }

inline double AmpInsert::Voice::valve(double x, double pre, double power, double& peak) noexcept
{
    // into the first valve, through its input capacitor
    const double i0 = x - inPrev + kIn * in; inPrev = x; in = i0;
    double y = bend(i0 * pre * c.gain + c.bias) - bend(c.bias);
    // between the valves: a capacitor (bass) and the wiring (top)
    const double m0 = y - midPrev + kMid * mid; midPrev = y; mid = m0;
    top += kTop * (m0 - top);
    // the power stage, which gives way under a loud note and comes back
    const double push = top * power / (1.0 + c.sag * 2.2 * env);
    y = std::tanh(push * 0.9 + 0.12 * push * push / (1.0 + push * push));
    const double mag = std::fabs(y);
    env += (mag > env ? kUp : kDown) * (mag - env);
    if (std::fabs(push) > peak) peak = std::fabs(push);
    return y;
}

AmpInsert::AmpInsert(double sampleRate) : sr(sampleRate), line((size_t) (kMaxWait * sampleRate) + 8, 0.0f)
{
    for (int i = 0; i < pCount; ++i) values[i].store(kKnobs[i].def);
    up[0].lowpass(sr * kOver, std::min(19000.0, sr * 0.42), 0.5412); up[1].lowpass(sr * kOver, std::min(19000.0, sr * 0.42), 1.3066);
    a.prepare(sr, kGuitarAmp); b.prepare(sr, kBassAmp);
    drive = values[pDrive].load() * 0.01; wait = values[pTension].load() * 0.001 * sr; wide = values[pWidth].load() * 0.01;
}

void AmpInsert::setParam(int i, float v) noexcept
{
    if (i >= 0 && i < pCount) values[i].store(std::clamp(v, kKnobs[i].min, kKnobs[i].max), std::memory_order_relaxed);
}

// How much quieter to make the amps as Drive goes up, so the knob adds colour and not loudness.
// Measured on a played guitar (tools/amp/level.cpp), in dB at Drive 0, 10 .. 100.
static const double kMatch[11] = { -9.8, -5.2, -1.0, 2.7, 6.0, 8.9, 11.3, 13.1, 14.5, 15.4, 16.0 };

void AmpInsert::process(float* l, float* r, int n) noexcept
{
    const float tone = values[pTone].load(std::memory_order_relaxed) * 0.01f;
    if (tone != toneSet) { a.setTone(sr, tone); b.setTone(sr, tone); toneSet = tone; }
    const double driveTo = values[pDrive].load(std::memory_order_relaxed) * 0.01, blend = values[pBlend].load(std::memory_order_relaxed) * 0.01;
    const double alone = 1.0 + 0.5 * std::fabs(2.0 * blend - 1.0);      // one amp alone is turned up to be as loud as the pair
    const double gATo = std::min(1.0, 2.0 * (1.0 - blend)) * alone, gBTo = std::min(1.0, 2.0 * blend) * alone;
    const double wideTo = values[pWidth].load(std::memory_order_relaxed) * 0.01;
    const double waitTo = std::min(kMaxWait * sr - 4.0, values[pTension].load(std::memory_order_relaxed) * 0.001 * sr);
    const double outTo = std::pow(10.0, values[pLevel].load(std::memory_order_relaxed) / 20.0);
    const double k = 1.0 - std::exp(-1.0 / (0.03 * sr)), kWait = 1.0 - std::exp(-1.0 / (0.12 * sr));
    const size_t size = line.size();
    double peakA = 0.0, peakB = 0.0;
    for (int i = 0; i < n; ++i)
    {
        drive += k * (driveTo - drive); gA += k * (gATo - gA); gB += k * (gBTo - gB); wide += k * (wideTo - wide); out += k * (outTo - out);
        wait += kWait * (waitTo - wait);
        // Drive: 10 dB (barely breaking up on a hard-played chord) to 64 dB (flat out), shared between the two valves.
        if (drive != driveOf)                    // only while the knob moves
        {
            driveOf = drive;
            pre = std::pow(10.0, (14.0 + 34.0 * drive) / 20.0); power = std::pow(10.0, (-4.0 + 20.0 * drive) / 20.0);
            const double pos = drive * 10.0; const int seg = std::min(9, (int) pos);
            match = std::pow(10.0, -(kMatch[seg] + (kMatch[seg + 1] - kMatch[seg]) * (pos - seg)) / 20.0);
        }
        const double x = 0.5 * ((double) l[i] + (double) r[i]);
        double ya = 0.0, yb = 0.0;
        for (int o = 0; o < kOver; ++o)
        {
            const double u = up[1].run(up[0].run(o == 0 ? x * kOver : 0.0));
            double va = a.valve(u, pre, power, peakA), vb = b.valve(u, pre, power, peakB);
            for (auto& f : a.down) va = f.run(va);
            for (auto& f : b.down) vb = f.run(vb);
            if (o == 0) { ya = va; yb = vb; }
        }
        ya = a.cut[1].run(a.cut[0].run(a.voice.run(a.speaker.run(ya)))) * a.c.trim * gA * match;
        yb = b.cut[1].run(b.cut[0].run(b.voice.run(b.speaker.run(yb)))) * b.c.trim * gB * match;
        // the bass amp trails the guitar amp
        line[at] = (float) yb;
        const size_t whole = (size_t) wait; const double f = wait - (double) whole;
        const size_t i0 = (at + size - whole) % size, i1 = (i0 + size - 1) % size;
        yb = line[i0] + (line[i1] - line[i0]) * f;
        if (++at == size) at = 0;
        const double near = 0.5 * (1.0 + wide), far = 0.5 * (1.0 - wide);
        l[i] = (float) ((ya * near + yb * far) * out);
        r[i] = (float) ((yb * near + ya * far) * out);
    }
    // -6 dB into the power stage: clean; +24: flat out. An amp that Blend has turned away from shows less.
    auto hot = [](double peak, double share) { return (float) (std::clamp((20.0 * std::log10(peak + 1e-9) + 6.0) / 30.0, 0.0, 1.0) * std::min(1.0, share)); };
    const float ha = hot(peakA, gA), hb = hot(peakB, gB), h = std::max(ha, hb);
    if (h > heat.load(std::memory_order_relaxed)) heat.store(h, std::memory_order_relaxed);
    if (ha > heatA.load(std::memory_order_relaxed)) heatA.store(ha, std::memory_order_relaxed);
    if (hb > heatB.load(std::memory_order_relaxed)) heatB.store(hb, std::memory_order_relaxed);
}

} // namespace musicbrew
