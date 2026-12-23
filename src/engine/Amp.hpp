// MusicBrew - AmpBrew: two small valve amps side by side, a guitar amp and a bass amp, with a delay on
// one of them so the two pull against each other. Our own code throughout (no captured amps).
#pragma once
#include "Insert.hpp"
#include "TrackEffects.hpp"
#include <atomic>
#include <vector>

namespace musicbrew
{

class AmpInsert final : public Insert
{
public:
    enum { pDrive, pBlend, pTension, pTone, pWidth, pLevel, pCount };
    static const EffectKnob kKnobs[pCount];
    explicit AmpInsert(double sampleRate);
    const char* type() const noexcept override { return "amp"; }
    void process(float* l, float* r, int n) noexcept override;
    int numParams() const noexcept override { return pCount; }
    float param(int i) const noexcept override { return i >= 0 && i < pCount ? values[i].load(std::memory_order_relaxed) : 0.0f; }
    void setParam(int i, float v) noexcept override;
    // How hard the amps were being pushed since the last call: 0 clean .. 1 flat out.
    float takeHeat() noexcept { return heat.exchange(0.0f, std::memory_order_relaxed); }
    // The same for each amp alone: 0 the guitar amp, 1 the bass amp.
    float takeHeatOf(int amp) noexcept { return (amp ? heatB : heatA).exchange(0.0f, std::memory_order_relaxed); }

    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        inline double run(double x) noexcept { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
        void lowpass(double sr, double hz, double q) noexcept;
        void highpass(double sr, double hz, double q) noexcept;
        void peak(double sr, double hz, double q, double db) noexcept;
    };
    // What makes one amp different from the other.
    struct Character
    {
        double inputCut;      // Hz: bass lost before the first valve
        double stageCut;      // Hz: bass lost between the valves (low keeps the bottom loose and thick when pushed)
        double stageTop;      // Hz: top lost between the valves
        double bias;          // how lopsided the first valve clips
        double sag;           // how much the power stage gives way under a loud note
        double gain;          // extra gain of this amp against the other
        double speakerHz, speakerQ;      // the speaker's own resonance
        double midHz, midDb;             // the speaker's voice
        double topHz;                    // where the speaker stops (at Tone half way)
        double trim;                     // output level against the other amp
    };
    struct Voice
    {
        Character c {};
        double in = 0, inPrev = 0, mid = 0, midPrev = 0, top = 0, env = 0;
        double kIn = 0, kMid = 0, kTop = 0, kUp = 0, kDown = 0;
        Biquad down[3], speaker, voice, cut[2];
        void prepare(double sr, const Character& ch) noexcept;
        void setTone(double sr, double tone) noexcept;
        inline double valve(double x, double pre, double power, double& peak) noexcept;     // one sample at four times the rate
    };

private:
    double sr;
    std::atomic<float> values[pCount];
    std::atomic<float> heat { 0.0f }, heatA { 0.0f }, heatB { 0.0f };
    Biquad up[2];
    Voice a, b;
    float toneSet = -1.0f;
    double drive = 0.0, gA = 1.0, gB = 1.0, wide = 1.0, out = 1.0, wait = 0.0;      // smoothed
    double driveOf = -1.0, pre = 1.0, power = 1.0, match = 1.0;      // what follows from `drive`
    std::vector<float> line;
    size_t at = 0;
};

} // namespace musicbrew
