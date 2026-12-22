// MusicBrew - LevelBrew and the compressor as built-in track effects.
#include "TrackEffects.hpp"
#include "Engine.hpp"
#include "../../engines/level-brew/src/LevelEngine.hpp"
#include "../../engines/tune-brew/src/TuneEngine.hpp"
#include "../../engines/space-brew/src/core/Stage.hpp"
#include "../../engines/space-brew/src/core/SpaceBrew.hpp"
#include <algorithm>
#include <cmath>

namespace musicbrew
{
std::unique_ptr<spacebrew::Stage> makeStage_Pressure4();
std::unique_ptr<spacebrew::Stage> makeStage_EQ();

// ---------------- LevelBrew ----------------

const EffectKnob LevelInsert::kKnobs[pCount] = {
    { "strength", "Strength", 0.0f, 100.0f, 85.0f, "%" },     // how much of the unevenness is taken out
    { "range", "Range", 1.0f, 18.0f, 9.0f, "dB" },             // the most it will ever turn up or down
    { "speed", "Speed", 0.1f, 2.0f, 0.4f, "s" },               // how quickly the ride follows the singer
    { "output", "Output", -24.0f, 12.0f, 0.0f, "dB" },
};

LevelInsert::LevelInsert(double sampleRate) : sr(sampleRate), analysis(std::make_unique<levelbrew::Analysis>())
{
    for (int i = 0; i < pCount; ++i) values[i].store(kKnobs[i].def);
}
LevelInsert::~LevelInsert() = default;

void LevelInsert::setParam(int i, float v) noexcept
{
    if (i < 0 || i >= pCount) return;
    v = std::clamp(v, kKnobs[i].min, kKnobs[i].max);
    if (v == values[i].load(std::memory_order_relaxed)) return;
    values[i].store(v, std::memory_order_relaxed);
    if (i != pOutput) rebuild();
}

void LevelInsert::setAudio(const std::vector<float>& mono, uint64_t signature)
{
    sig = signature;
    levelbrew::Audio a;
    a.sr = sr; a.channels = 1; a.mono = mono;
    *analysis = levelbrew::analyseAudio(a, 0);
    rebuild();
}

void LevelInsert::rebuild()
{
    levelbrew::RideSettings rs;
    rs.strength = values[pStrength].load() * 0.01; rs.range = values[pRange].load(); rs.speed = values[pSpeed].load();
    auto c = levelbrew::buildCurve(*analysis, rs);
    curve.store(c.get(), std::memory_order_release);
    owned.emplace_back(std::move(c), std::chrono::steady_clock::now());
    collect();
}

// The audio thread may still be reading a curve it picked up a moment ago, so old ones live on for a second.
void LevelInsert::collect()
{
    const auto now = std::chrono::steady_clock::now();
    while (owned.size() > 1 && now - owned[1].second > std::chrono::seconds(1)) owned.erase(owned.begin());
}

void LevelInsert::process(float* l, float* r, int n) noexcept
{
    const levelbrew::Curve* c = curve.load(std::memory_order_acquire);
    const double out = std::pow(10.0, values[pOutput].load(std::memory_order_relaxed) / 20.0);
    const double smooth = 1.0 - std::exp(-1.0 / (0.004 * sr)), fade = 1.0 / (0.3 * sr);   // the ride comes in and out over 300 ms
    for (int i = 0; i < n; ++i)
    {
        bool ok = false;
        float db = 0.0f;
        if (run && c) db = c->at(at + i, ok);
        rideMix = ok ? std::min(1.0, rideMix + fade) : std::max(0.0, rideMix - fade);
        const double target = rideMix > 0.0 ? std::pow(10.0, db * rideMix / 20.0) : 1.0;
        g += (target - g) * smooth;
        l[i] = (float) (l[i] * g * out); r[i] = (float) (r[i] * g * out);
    }
    meter.store((float) (20.0 * std::log10(std::max(g, 1e-6))), std::memory_order_relaxed);
}

void LevelInsert::display(int points, double seconds, std::vector<float>& level, std::vector<float>& ride) const
{
    level.assign((size_t) points, -70.0f); ride.assign((size_t) points, 0.0f);
    if (owned.empty() || points < 2 || seconds <= 0.0) return;
    const levelbrew::Curve& c = *owned.back().first;
    const size_t frames = c.an.frames();
    for (int p = 0; p < points; ++p)
    {
        const size_t a = (size_t) std::min<double>((double) frames, seconds * p / points / levelbrew::kHopSec);
        const size_t b = (size_t) std::min<double>((double) frames, seconds * (p + 1) / points / levelbrew::kHopSec);
        float top = -70.0f, sum = 0.0f; int count = 0;
        for (size_t i = a; i < std::max(b, a + 1) && i < frames; ++i) { top = std::max(top, (float) c.an.lev[i]); sum += c.g[i]; ++count; }
        level[(size_t) p] = top; ride[(size_t) p] = count ? sum / (float) count : 0.0f;
    }
}

// ---------------- TuneBrew ----------------

const EffectKnob TuneInsert::kKnobs[pCount] = {
    { "retune", "Retune", 0.0f, 400.0f, 20.0f, "ms" },          // how fast a note is pulled to pitch; 0 is the hard, robotic sound
    { "amount", "Amount", 0.0f, 100.0f, 100.0f, "%" },
    { "flex", "Flex", 0.0f, 100.0f, 20.0f, "%" },               // only correct notes sung near the target
    { "humanize", "Humanize", 0.0f, 100.0f, 30.0f, "%" },       // ease off on long held notes
    { "vibrato", "Vibrato", 0.0f, 200.0f, 100.0f, "%" },        // how much of the singer's own vibrato is kept
    { "transition", "Slides", 0.0f, 150.0f, 40.0f, "ms" },      // leave the start of each note and slides alone for this long
    { "natural", "Natural", 0.0f, 1.0f, 1.0f, "" },             // 1: Natural mode, 0: Classic (plain hard correction)
    { "key", "Key", 0.0f, 11.0f, 0.0f, "" },
    { "scale", "Scale", 0.0f, (float) (tunebrew::kScaleCount - 1), 0.0f, "" },   // 0: chromatic, until the song's key is known
    { "pull", "Pull", 0.0f, 100.0f, 0.0f, "%" },                 // TuneBrew's phrase pull, over the whole track: at 100 every note snaps fully
    { "tune", "Tune", 0.0f, 100.0f, 50.0f, "%" },                // the one knob: turns all the others together, gentle to hard
};

// The Tune knob. Each of the other knobs follows its own path as Tune goes up, so the tuning gets
// harder a step at a time: first more of the correction is applied, then it gets quicker and stops
// sparing far-off notes, long notes and note starts, then the singer's vibrato is flattened, and
// last of all Pull snaps every note. Half way (50) is TuneBrew's own starting point.
float TuneInsert::tuneSetting(int param, float tune) noexcept
{
    const float x = std::clamp(tune, 0.0f, 100.0f) * 0.01f;
    // a line through (x0, y0) and (x1, y1), flat outside them
    auto ramp = [x](float x0, float y0, float x1, float y1) { return y0 + (y1 - y0) * std::clamp((x - x0) / (x1 - x0), 0.0f, 1.0f); };
    switch (param)
    {
        case pAmount:     return ramp(0.0f, 60.0f, 0.3f, 100.0f);
        case pRetune:     return x < 0.5f ? ramp(0.0f, 120.0f, 0.5f, 20.0f) : ramp(0.5f, 20.0f, 0.85f, 0.0f);
        case pFlex:       return x < 0.5f ? ramp(0.0f, 60.0f, 0.5f, 20.0f) : ramp(0.5f, 20.0f, 0.8f, 0.0f);
        case pHumanize:   return x < 0.5f ? ramp(0.0f, 80.0f, 0.5f, 30.0f) : ramp(0.5f, 30.0f, 0.8f, 0.0f);
        case pTransition: return x < 0.5f ? ramp(0.0f, 100.0f, 0.5f, 40.0f) : ramp(0.5f, 40.0f, 0.9f, 0.0f);
        case pVibrato:    return ramp(0.6f, 100.0f, 1.0f, 0.0f);
        case pPull:       return ramp(0.7f, 0.0f, 1.0f, 100.0f);
        default:          return 0.0f;
    }
}

TuneInsert::TuneInsert(double sampleRate) : engine(std::make_unique<tunebrew::TuneEngine>())
{
    for (int i = 0; i < pCount; ++i) values[i].store(kKnobs[i].def);
    engine->init(sampleRate, 2);
    lat = engine->getLatency();
}
TuneInsert::~TuneInsert() = default;

void TuneInsert::setParam(int i, float v) noexcept
{
    if (i < 0 || i >= pCount) return;
    v = std::clamp(v, kKnobs[i].min, kKnobs[i].max);
    values[i].store(v, std::memory_order_relaxed);
    if (i == pTune)
        for (int p : { pAmount, pRetune, pFlex, pHumanize, pTransition, pVibrato, pPull }) setParam(p, tuneSetting(p, v));
    if (i == pPull)      // the engine's phrase pull, with one phrase that covers the whole song
    {
        tunebrew::RegionSet all;
        if (v > 0.0f) { all.n = 1; all.r[0].start = -10.0; all.r[0].end = 1.0e9; all.r[0].pull = v * 0.01f; all.r[0].shift = 0; }
        engine->setRegions(all);
    }
}

void TuneInsert::process(float* l, float* r, int n) noexcept
{
    auto v = [this](int i) { return (double) values[i].load(std::memory_order_relaxed); };
    tunebrew::TuneEngine& e = *engine;
    e.key = (int) std::lround(v(pKey)); e.scale = (int) std::lround(v(pScale));
    e.retuneMs = v(pRetune); e.amount = v(pAmount) * 0.01; e.flex = v(pFlex) * 0.01; e.humanize = v(pHumanize) * 0.01;
    e.vibrato = v(pVibrato) * 0.01; e.transitionMs = v(pTransition); e.mode = v(pNatural) > 0.5 ? 1 : 0;
    e.setTimeline(true, true, (double) std::max<int64_t>(0, at));      // Pull works from the song position (and while stopped, for monitoring)
    at += n;
    const float* in[2] = { l, r };
    float* out[2] = { l, r };
    e.process(in, out, (uint32_t) n);
}

float TuneInsert::sungHz() const noexcept { return engine->meterHz; }
float TuneInsert::targetNote() const noexcept { return engine->meterTarget; }
float TuneInsert::cents() const noexcept { return engine->meterCents; }

// ---------------- SpaceBrew on a track ----------------

const EffectKnob SpaceInsert::kKnobs[pCount] = {
    { "preset", "Space", 0.0f, (float) (spacebrew::kNumPresets - 1), 7.0f, "" },
    { "mix", "Reverb", 0.0f, 100.0f, 25.0f, "%" },
    { "echoOn", "Echo on", 0.0f, 1.0f, 0.0f, "" },
    { "time", "Time", 30.0f, 1200.0f, 350.0f, "ms" },
    { "repeats", "Repeats", 0.0f, 90.0f, 30.0f, "%" },
    { "echo", "Echo", 0.0f, 100.0f, 20.0f, "%" },
    { "pingPong", "Ping-pong", 0.0f, 1.0f, 0.0f, "" },
    { "sync", "Sync", 0.0f, (float) (SpaceInsert::kSyncCount - 1), 0.0f, "" },     // 0: Time is in milliseconds; otherwise a note length that follows the tempo
};
static const struct { const char* name; double beats; } kSync[SpaceInsert::kSyncCount] = {
    { "Free", 0.0 }, { "1/16", 0.25 }, { "1/8", 0.5 }, { "1/8 dotted", 0.75 }, { "1/4", 1.0 }, { "1/4 dotted", 1.5 }, { "1/2", 2.0 } };
const char* SpaceInsert::syncName(int i) noexcept { return kSync[std::clamp(i, 0, kSyncCount - 1)].name; }
double SpaceInsert::syncBeats(int i) noexcept { return kSync[std::clamp(i, 0, kSyncCount - 1)].beats; }
void SpaceInsert::setTempo(double bpm) noexcept
{
    if (bpm == tempo.load(std::memory_order_relaxed)) return;
    tempo.store(bpm, std::memory_order_relaxed);
    dirty.store(true, std::memory_order_release);
}

SpaceInsert::SpaceInsert(double sampleRate) : engine(std::make_unique<spacebrew::Engine>())
{
    for (int i = 0; i < pCount; ++i) values[i].store(kKnobs[i].def);
    engine->createAllSpaces();
    engine->prepare(sampleRate, Engine::kMaxBlock);
    for (auto& d : dry) d.resize((size_t) Engine::kMaxBlock);
    driftK = 1.0 - std::exp(-2.0 * M_PI * 10.0 / sampleRate);
}
SpaceInsert::~SpaceInsert() = default;

void SpaceInsert::setParam(int i, float v) noexcept
{
    if (i < 0 || i >= pCount) return;
    values[i].store(std::clamp(v, kKnobs[i].min, kKnobs[i].max), std::memory_order_relaxed);
    dirty.store(true, std::memory_order_release);
}

void SpaceInsert::process(float* l, float* r, int n) noexcept
{
    if (dirty.exchange(false, std::memory_order_acquire))
    {
        auto v = [this](int i) { return values[i].load(std::memory_order_relaxed); };
        const int preset = (int) std::lround(v(pPreset));
        if (preset != presetSet) { engine->selectPreset(preset); presetSet = preset; }
        engine->setReverbMix(v(pMix) * 0.01f);
        spacebrew::CleanDelay::Params d;
        const double beats = syncBeats((int) std::lround(v(pSync)));
        d.timeMs = beats > 0.0 ? (float) std::clamp(beats * 60000.0 / tempo.load(std::memory_order_relaxed), 1.0, 2000.0) : v(pTime); d.feedback = v(pRepeats); d.mix = v(pEcho); d.pingPong = v(pPingPong) > 0.5f;
        engine->setDelay(d);
        engine->setDelayOn(v(pEchoOn) > 0.5f);
    }
    float* io[2] = { l, r };
    n = std::min(n, Engine::kMaxBlock);
    for (int c = 0; c < 2; ++c) std::copy(io[c], io[c] + n, dry[c].data());
    engine->process(io, n);
    // Some of the halls (Big warm hall most of all) push the whole signal to one side of zero. Take that out of what was added; the dry sound stays as it is.
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < n; ++i)
        {
            drift[c] += driftK * ((double) io[c][i] - dry[c][(size_t) i] - drift[c]);
            io[c][i] = (float) (io[c][i] - drift[c]);
        }
}

// ---------------- EQ ----------------

const EffectKnob EqInsert::kKnobs[pCount] = {
    { "lowCut", "Low cut", 30.0f, 400.0f, 30.0f, "Hz" },       // everything below this is rolled off; 30 is as good as off
    { "low", "Low", -12.0f, 12.0f, 0.0f, "dB" },                // below about 200 Hz: weight and warmth
    { "mid", "Mid", -12.0f, 12.0f, 0.0f, "dB" },                // the body of the sound
    { "high", "High", -12.0f, 12.0f, 0.0f, "dB" },              // above about 4 kHz: air and bite
    { "output", "Output", -18.0f, 18.0f, 0.0f, "dB" },
    { "deEss", "De-ess", 0.0f, 100.0f, 0.0f, "%" },             // how far an "s" is turned down: up to 12 dB at the top of the knob
};
// Airwindows EQ's own controls, 0..1: Treble, Mid, Bass, Lowpass, TrebFrq, BassFrq, Hipass, OutGain.
enum { kEqTreble, kEqMid, kEqBass, kEqLowpass, kEqTrebFrq, kEqBassFrq, kEqHipass, kEqOut };

EqInsert::EqInsert(double sampleRate) : stage(makeStage_EQ()), sr(sampleRate)
{
    for (int i = 0; i < pCount; ++i) values[i].store(kKnobs[i].def);
    stage->prepare(sampleRate);
    stage->set(kEqLowpass, 1.0f);                                        // no top cut
    // Where the bands sit was measured, not taken from the plugin's own labels (which read higher than it acts at 48 kHz).
    stage->set(kEqTrebFrq, 0.75f);                                       // High turns over at about 4 kHz
    stage->set(kEqBassFrq, 0.8f);                                        // Low turns over at about 200 Hz
}
EqInsert::~EqInsert() = default;

void EqInsert::setParam(int i, float v) noexcept
{
    if (i < 0 || i >= pCount) return;
    values[i].store(std::clamp(v, kKnobs[i].min, kKnobs[i].max), std::memory_order_relaxed);
    dirty.store(true, std::memory_order_release);
}

void EqInsert::process(float* l, float* r, int n) noexcept
{
    if (dirty.exchange(false, std::memory_order_acquire))
    {
        auto v = [this](int i) { return values[i].load(std::memory_order_relaxed); };
        stage->set(kEqHipass, v(pLowCut) <= 31.0f ? 0.0f : std::min(1.0f, std::sqrt(v(pLowCut) / 600.0f)));   // measured: 3 dB down at 600 x setting squared
        stage->set(kEqBass, (v(pLow) + 12.0f) / 24.0f);
        stage->set(kEqMid, (v(pMid) + 12.0f) / 24.0f);
        stage->set(kEqTreble, (v(pHigh) + 12.0f) / 24.0f);
        stage->set(kEqOut, (v(pOutput) + 18.0f) / 36.0f);
    }
    float* io[2] = { l, r };
    stage->process(io, io, n);

    const float amount = values[pDeEss].load(std::memory_order_relaxed) * 0.01f;
    if (amount <= 0.001f) { gainTop = 1.0; return; }
    const double split = 1.0 - std::exp(-2.0 * M_PI * 4500.0 / sr);
    const double attack = 1.0 - std::exp(-1.0 / (0.001 * sr)), release = 1.0 - std::exp(-1.0 / (0.06 * sr)), slow = 1.0 - std::exp(-1.0 / (0.03 * sr));
    const double deepest = std::pow(10.0, -12.0 * amount / 20.0);
    float most = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        // Two gentle low-pass stages make the bottom; what is left is the top. Adding them back gives the input exactly.
        double top[2], bottom[2];
        float* ch[2] = { l, r };
        for (int c = 0; c < 2; ++c)
        {
            lo1[c] += split * (ch[c][i] - lo1[c]); lo2[c] += split * (lo1[c] - lo2[c]);
            bottom[c] = lo2[c]; top[c] = ch[c][i] - lo2[c];
        }
        const double t = std::max(std::fabs(top[0]), std::fabs(top[1])), a = std::max(std::fabs((double) l[i]), std::fabs((double) r[i]));
        envTop += (t > envTop ? attack : release) * (t - envTop);
        envAll += slow * (a - envAll);
        // An "s" is when the top is most of the sound. Below that the de-esser does nothing at all.
        const double share = envAll > 1e-5 ? envTop / envAll : 0.0;
        const double x = std::clamp((share - 0.45) / 0.35, 0.0, 1.0), ess = x * x * (3.0 - 2.0 * x);
        const double want = 1.0 + (deepest - 1.0) * ess;
        gainTop += (want < gainTop ? attack : release) * (want - gainTop);
        l[i] = (float) (bottom[0] + top[0] * gainTop); r[i] = (float) (bottom[1] + top[1] * gainTop);
        most = std::min(most, (float) (20.0 * std::log10(std::max(1e-4, gainTop))));
    }
    float old = deEssed.load(std::memory_order_relaxed);
    while (most < old && !deEssed.compare_exchange_weak(old, most, std::memory_order_relaxed)) {}
}

// ---------------- compressor ----------------

const EffectKnob CompInsert::kKnobs[pCount] = {
    { "squeeze", "Squeeze", 0.0f, 100.0f, 35.0f, "%" },
    { "speed", "Speed", 0.0f, 100.0f, 50.0f, "%" },            // how fast it lets go
    { "output", "Output", -12.0f, 12.0f, 0.0f, "dB" },
};
enum { kPressure, kPressureSpeed, kPressureMewiness, kPressureOutput };

CompInsert::CompInsert(double sampleRate) : sr(sampleRate), stage(makeStage_Pressure4()), keepL(Engine::kMaxBlock), keepR(Engine::kMaxBlock)
{
    for (int i = 0; i < pCount; ++i) values[i].store(kKnobs[i].def);
    stage->prepare(sampleRate);
    stage->set(kPressureMewiness, 1.0f);
    stage->set(kPressureOutput, 1.0f);
}
CompInsert::~CompInsert() = default;

void CompInsert::setParam(int i, float v) noexcept
{
    if (i >= 0 && i < pCount) values[i].store(std::clamp(v, kKnobs[i].min, kKnobs[i].max), std::memory_order_relaxed);
}

void CompInsert::process(float* l, float* r, int n) noexcept
{
    const float squeeze = values[pSqueeze].load(std::memory_order_relaxed) * 0.01f, speed = values[pSpeed].load(std::memory_order_relaxed) * 0.01f;
    if (squeeze != squeezeSet) { stage->set(kPressure, squeeze); squeezeSet = squeeze; }
    // Pressure4's own Speed only lets go quickly near the top of its travel; the knob spreads the useful part evenly.
    if (speed != speedSet) { stage->set(kPressureSpeed, 1.28f - std::pow(2500.0f * std::pow(120.0f / 2500.0f, speed) / 32768.0f, 0.2f)); speedSet = speed; }
    const double pushed = 1.0 / (1.0 - squeeze * 0.95);      // Pressure4 turns its input up by this much before it squeezes
    n = std::min(n, Engine::kMaxBlock);
    double in2 = 0.0;
    for (int i = 0; i < n; ++i) { keepL[(size_t) i] = l[i]; keepR[(size_t) i] = r[i]; in2 += (double) l[i] * l[i] + (double) r[i] * r[i]; }
    float* io[2] = { l, r };
    stage->process(io, io, n);
    double out2 = 0.0;
    const double attack = 1.0 - std::exp(-1.0 / (0.005 * sr)), release = 1.0 - std::exp(-1.0 / (0.15 * sr));
    float deepest = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        out2 += (double) l[i] * l[i] + (double) r[i] * r[i];
        // The meter: how far the squeezed signal sits under the pushed one.
        const double a = std::max(std::fabs(keepL[(size_t) i]), std::fabs(keepR[(size_t) i])) * pushed, b = std::max(std::fabs(l[i]), std::fabs(r[i]));
        envIn += (a > envIn ? attack : release) * (a - envIn);
        envOut += (b > envOut ? attack : release) * (b - envOut);
        if (envIn > 1e-3) deepest = std::min(deepest, (float) (20.0 * std::log10(std::max(1e-6, envOut / envIn))));
    }
    // Level match over about a second, held while the track is silent.
    if (in2 / n > 1e-9)
    {
        const double k = 1.0 - std::exp(-(double) n / (1.0 * sr));
        if (eIn == 0.0) { eIn = in2 / n; eOut = out2 / n; }
        eIn += k * (in2 / n - eIn); eOut += k * (out2 / n - eOut);
    }
    const float want = eOut > 1e-12 && eIn > 1e-12 ? (float) std::clamp(std::sqrt(eIn / eOut), 0.02, 2.0) : (float) (1.0 / pushed);
    const float out = std::pow(10.0f, values[pOutput].load(std::memory_order_relaxed) / 20.0f);
    const float slew = 1.0f - std::exp(-1.0f / (0.05f * (float) sr));
    for (int i = 0; i < n; ++i) { makeup += slew * (want - makeup); trim += slew * (out - trim); l[i] *= makeup * trim; r[i] *= makeup * trim; }
    float old = reduction.load(std::memory_order_relaxed);
    while (deepest < old && !reduction.compare_exchange_weak(old, deepest, std::memory_order_relaxed)) {}
}

} // namespace musicbrew
