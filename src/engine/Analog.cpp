// MusicBrew - builds the analog signal path.
#include "Analog.hpp"
#include <algorithm>
#include <cmath>

namespace musicbrew
{
std::unique_ptr<spacebrew::Stage> makeStage_Console8ChannelIn();
std::unique_ptr<spacebrew::Stage> makeStage_Console8ChannelOut();
std::unique_ptr<spacebrew::Stage> makeStage_Console8BussIn();
std::unique_ptr<spacebrew::Stage> makeStage_Console8BussOut();
std::unique_ptr<spacebrew::Stage> makeStage_ToTape8();
std::unique_ptr<spacebrew::Stage> makeStage_Tube2();
std::unique_ptr<spacebrew::Stage> makeStage_Channel9();
std::unique_ptr<spacebrew::Stage> makeStage_Density2();

const char* driveModelName(int model)
{
    static const char* const names[kNumDriveModels] = { "Tube", "Console N", "Console A", "Console S", "Density" };
    return model >= 0 && model < kNumDriveModels ? names[model] : "";
}
const char* driveModelId(int model)
{
    static const char* const ids[kNumDriveModels] = { "tube2", "channel9_neve", "channel9_api", "channel9_ssl", "density2" };
    return model >= 0 && model < kNumDriveModels ? ids[model] : "";
}

std::unique_ptr<DriveUnit> makeDriveUnit(double sampleRate)
{
    auto d = std::make_unique<DriveUnit>();
    d->tube = makeStage_Tube2(); d->channel = makeStage_Channel9(); d->density = makeStage_Density2();
    for (auto* st : { d->tube.get(), d->channel.get(), d->density.get() }) st->prepare(sampleRate);
    return d;
}

// Harmonic distortion (percent) of each saturator on a sine, against the level driven into it,
// from -36 to +12 dBFS in 6 dB steps. Measured from the real code (the three consoles measure alike).
static const float kDistortion[3][9] = {
    { 0.06f, 0.11f, 0.23f, 0.46f, 0.94f, 2.00f, 4.83f, 24.5f, 34.2f },     // Tube2, Tube at 0.7
    { 0.01f, 0.02f, 0.05f, 0.18f, 0.67f, 2.84f, 14.3f, 32.7f, 49.9f },     // Channel9, Drive at 200%
    { 0.00f, 0.01f, 0.04f, 0.16f, 0.66f, 2.70f, 12.2f, 28.5f, 36.7f },     // Density2, Density at 0.4
};

void DriveUnit::process(float* l, float* r, int n, float amount, int model, double sampleRate) noexcept
{
    model = std::clamp(model, 0, kNumDriveModels - 1);
    spacebrew::Stage* st = model == kDriveTube ? tube.get() : model == kDriveDensity ? density.get() : channel.get();
    if (model != modelSet)
    {
        if (model == kDriveTube) { st->set(0, 0.5f); st->set(1, 0.7f); }
        else if (model == kDriveDensity) { st->set(0, 0.4f); st->set(1, 0.0f); st->set(2, 1.0f); st->set(3, 1.0f); }
        else { st->set(0, 0.25f * (float) (model - kDriveNeve)); st->set(1, 1.0f); st->set(2, 1.0f); }
        modelSet = model;
    }
    const float target = std::pow(10.0f, 18.0f * std::clamp(amount, 0.0f, 1.0f) / 20.0f);   // up to +18 dB into the saturator
    const float slew = 1.0f - std::exp(-1.0f / (0.02f * (float) sampleRate));
    double in2 = 0.0; float peak = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        in2 += (double) l[i] * l[i] + (double) r[i] * r[i];
        pre += slew * (target - pre);
        l[i] *= pre; r[i] *= pre;
        peak = std::fmax(peak, std::fmax(std::fabs(l[i]), std::fabs(r[i])));
    }
    float* io[2] = { l, r };
    st->process(io, io, n);
    double out2 = 0.0;
    for (int i = 0; i < n; ++i) out2 += (double) l[i] * l[i] + (double) r[i] * r[i];
    // Level match: follow the loudness before and after over about a third of a second.
    const double k = 1.0 - std::exp(-(double) n / (0.3 * sampleRate));
    eIn += k * (in2 / n - eIn); eOut += k * (out2 / n - eOut);
    const float want = eOut > 1e-12 && eIn > 1e-12 ? (float) std::clamp(std::sqrt(eIn / eOut), 0.05, 2.0) : 1.0f / target;
    for (int i = 0; i < n; ++i) { makeup += slew * (want - makeup); l[i] *= makeup; r[i] *= makeup; }
    // The light: how much distortion that peak level means for this saturator.
    if (peak > 1e-5f)
    {
        const float* t = kDistortion[model == kDriveTube ? 0 : model == kDriveDensity ? 2 : 1];
        const float x = std::clamp((20.0f * std::log10(peak) + 36.0f) / 6.0f, 0.0f, 8.0f);
        const int i0 = std::min(7, (int) x);
        const float est = t[i0] + (t[i0 + 1] - t[i0]) * (x - (float) i0);
        float old = heat.load(std::memory_order_relaxed);
        while (est > old && !heat.compare_exchange_weak(old, est, std::memory_order_relaxed)) {}
    }
}

void setTapeAmount(spacebrew::Stage& tape, float amount, bool master) noexcept
{
    amount = std::clamp(amount, 0.0f, 1.0f);
    tape.set(kTapeInput, 0.5f + 0.22f * amount);
    tape.set(kTapeOutput, 0.5f - 0.17f * amount);
    tape.set(kTapeHeadBump, 0.35f + 0.25f * amount);
    // Flutter is a pitch wobble: lovely on a whole mix, but on separate tracks it makes them drift
    // against each other, so the channels get very little of it.
    tape.set(kTapeFlutter, master ? 0.2f + 0.2f * amount : 0.1f);
}

std::unique_ptr<ChannelStrip> makeChannelStrip(double sampleRate)
{
    auto s = std::make_unique<ChannelStrip>();
    s->in = makeStage_Console8ChannelIn();
    s->tape = makeStage_ToTape8();
    s->out = makeStage_Console8ChannelOut();
    s->drive = makeDriveUnit(sampleRate);
    for (auto* st : { s->in.get(), s->tape.get(), s->out.get() }) st->prepare(sampleRate);
    s->out->set(0, 0.5f);                    // Console8's own fader at unity: the track fader sits before it
    return s;
}

std::unique_ptr<MasterStrip> makeMasterStrip(double sampleRate, int maxBlock)
{
    auto m = std::make_unique<MasterStrip>();
    m->busIn = makeStage_Console8BussIn();
    m->tape = makeStage_ToTape8();
    m->busOut = makeStage_Console8BussOut();
    m->drive = makeDriveUnit(sampleRate);
    for (auto* st : { m->busIn.get(), m->tape.get(), m->busOut.get() }) st->prepare(sampleRate);
    m->busOut->set(0, 0.5f);
    m->space.createAllSpaces();
    m->space.prepare(sampleRate, maxBlock);
    m->space.setDelayOn(false);
    m->space.setReverbMix(1.0f);
    return m;
}

} // namespace musicbrew
