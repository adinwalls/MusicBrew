#include "SynthBrew.hpp"

#include "plaits/dsp/engine/additive_engine.h"
#include "plaits/dsp/engine/bass_drum_engine.h"
#include "plaits/dsp/engine/fm_engine.h"
#include "plaits/dsp/engine/grain_engine.h"
#include "plaits/dsp/engine/modal_engine.h"
#include "plaits/dsp/engine/string_engine.h"
#include "plaits/dsp/engine/waveshaping_engine.h"
#include "plaits/dsp/engine/wavetable_engine.h"
#include "plaits/dsp/engine2/six_op_engine.h"
#include "plaits/dsp/envelope.h"
#include "plaits/dsp/fx/low_pass_gate.h"
#include "stmlib/dsp/limiter.h"
#include "stmlib/dsp/units.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace musicbrew
{

namespace
{
enum Kind { kFm, kFolder, kString, kModal, kBoom, kSixOp, kWavetable, kAdditive, kGrain };

// What each sound is made of besides its three knobs, which are the engine's harmonics, timbre and morph.
struct Recipe
{
    Kind kind;
    float timbreMod, decay, colour;        // how far the built-in envelope opens the timbre, how long it lasts, how bright it stays
    float attack, settle, sustain, release;    // seconds to swell in (0: struck), seconds to settle at the sustain level, that level, seconds to die away
    bool chords;                           // several keys at once; a bass plays one note at a time, the last one pressed
    int transpose;
    float gain;                            // evens the sounds out with each other and with the sampled Bass
    float cents;                           // corrects the engines that sound a little sharp
};
const SynthBrew::Sound kSounds[] = {
    { "sb-fm",     "FM bass",      "Round and knocky",                    { "Ratio", "Bite", "Grit" },     { 0.25f, 0.42f, 0.20f } },
    { "sb-folder", "Fold bass",    "Gritty and buzzy",                    { "Shape", "Fold", "Lean" },     { 0.30f, 0.30f, 0.30f } },
    { "sb-string", "String bass",  "A modelled string",                   { "Stiff", "Bright", "Ring" },   { 0.25f, 0.65f, 0.45f } },
    { "sb-mallet", "Mallet bass",  "A modelled bar, struck",              { "Body", "Bright", "Ring" },    { 0.30f, 0.45f, 0.40f } },
    { "sb-boom",   "Boom",         "A long, tuned drum boom",             { "Punch", "Tone", "Length" },   { 0.40f, 0.35f, 0.75f } },
    { "sb-solid",  "Solid bass",   "Deep FM, six operators",              { "", "Bright", "Length" },      { 0.00f, 0.55f, 0.50f } },
    { "sb-keys",   "FM keys",      "Soft, like an electric piano",        { "Ratio", "Bite", "Grit" },     { 0.25f, 0.22f, 0.10f } },
    { "sb-wave",   "Wave pad",     "Dark and slow",                       { "Bank", "Wave", "Blend" },     { 0.30f, 0.35f, 0.45f } },
    { "sb-tones",  "Tone organ",   "Pure tones added together",           { "Spread", "Tone", "Width" },   { 0.25f, 0.12f, 0.45f } },
    { "sb-haze",   "Haze pad",     "Hazy, almost a voice",                { "Vowel", "Shift", "Shape" },   { 0.45f, 0.50f, 0.40f } },
};
const Recipe kRecipes[] = {
    //            tMod   decay  colour  attack settle sust  release chords  octave gain   cents
    { kFm,        0.60f, 0.40f, 0.90f,  0.0f,  0.25f, 0.7f, 0.06f,  false,    0, 0.39f,   0.0f },
    { kFolder,    0.45f, 0.45f, 0.60f,  0.0f,  0.25f, 0.8f, 0.06f,  false,    0, 0.38f,   0.0f },
    { kString,    0.0f,  0.50f, 0.50f,  0.0f,  0.25f, 1.0f, 0.45f,  false,    0, 1.70f, -12.0f },
    { kModal,     0.0f,  0.50f, 0.50f,  0.0f,  0.25f, 1.0f, 0.45f,  false,  -12, 0.80f,   0.0f },
    { kBoom,      0.0f,  0.50f, 0.50f,  0.0f,  0.25f, 1.0f, 0.60f,  false,    0, 0.85f, -28.0f },
    { kSixOp,     0.0f,  0.50f, 0.90f,  0.0f,  0.25f, 0.9f, 0.08f,  false,    0, 0.42f,   0.0f },
    { kFm,        0.45f, 0.50f, 0.90f,  0.0f,  0.40f, 0.3f, 0.30f,  true,     0, 0.30f,   0.0f },
    { kWavetable, 0.0f,  0.50f, 0.80f,  0.35f, 0.25f, 1.0f, 0.80f,  true,     0, 0.30f,   0.0f },
    { kAdditive,  0.0f,  0.50f, 1.00f,  0.08f, 0.25f, 1.0f, 0.40f,  true,     0, 0.30f,   0.0f },
    { kGrain,     0.0f,  0.50f, 0.90f,  0.25f, 0.25f, 1.0f, 0.60f,  true,     0, 0.30f,   0.0f },
};
constexpr int kSoundCount = (int) (sizeof(kSounds) / sizeof(kSounds[0]));

// Our own six-operator patch for Solid bass, in the packed layout the engine reads: three pairs side by side.
// One operator: rates 1-4, levels 1-4, output level, frequency (0 is a half), detune (7 is none), velocity 0-7.
struct Op { uint8_t rate[4], level[4], out, coarse, detune, velocity; };
void solidPatch(uint8_t* bank)
{
    static const Op ops[6] = {      // written from operator 6 down to 1
        { { 99, 72, 40, 60 }, { 99, 40,  0, 0 }, 66, 3, 7, 4 },     // 6: the click of the attack, on 5
        { { 99, 60, 40, 60 }, { 99, 70,  0, 0 }, 78, 2, 7, 3 },     // 5: an octave up, short
        { { 99, 55, 30, 55 }, { 99, 72, 45, 0 }, 70, 1, 8, 4 },     // 4: the growl of 3
        { { 99, 40, 22, 62 }, { 99, 90, 70, 0 }, 90, 1, 8, 1 },     // 3: body, a hair sharp
        { { 99, 50, 28, 55 }, { 99, 60, 30, 0 }, 64, 1, 7, 3 },     // 2: the edge on 1
        { { 99, 35, 20, 62 }, { 99, 94, 80, 0 }, 99, 1, 7, 1 },     // 1: the note itself
    };
    uint8_t p[128] = {};
    for (int i = 0; i < 6; ++i)
    {
        uint8_t* o = p + i * 17;
        for (int k = 0; k < 4; ++k) { o[k] = ops[i].rate[k]; o[4 + k] = ops[i].level[k]; }
        o[12] = (uint8_t) (ops[i].detune << 3); o[13] = (uint8_t) (ops[i].velocity << 2); o[14] = ops[i].out;
        o[15] = (uint8_t) (ops[i].coarse << 1);
    }
    for (int k = 0; k < 4; ++k) { p[102 + k] = 99; p[106 + k] = 50; }     // no pitch envelope
    p[110] = 4;                 // three pairs: 2 into 1, 4 into 3, 6 into 5
    p[111] = 3 | 8;             // a little feedback; every note starts the same way
    p[112] = 35; p[117] = 24;   // the vibrato is off; no transposing
    std::memcpy(p + 118, "SOLID     ", 10);
    for (int i = 0; i < 32; ++i) std::memcpy(bank + i * 128, p, 128);
}
constexpr int kBlock = 12;      // the engines work in blocks of 12
} // namespace

const char* const SynthBrew::kPatterns[] = { "Off", "Up", "Down", "Up & down", "Octaves", "Random" };
const char* const SynthBrew::kSpeeds[] = { "1/8", "1/8 triplet", "1/16", "1/16 triplet" };
int SynthBrew::soundCount() noexcept { return kSoundCount; }
const SynthBrew::Sound& SynthBrew::sound(int i) noexcept { return kSounds[std::clamp(i, 0, kSoundCount - 1)]; }
int SynthBrew::find(const std::string& id) noexcept { for (int i = 0; i < kSoundCount; ++i) if (id == kSounds[i].id) return i; return -1; }

namespace
{
// One voice: an engine, then the low-pass gate that shapes the engines without an envelope of their own.
struct SynthVoice
{
    std::unique_ptr<plaits::Engine> engine;
    std::vector<char> ram = std::vector<char>(32768);
    stmlib::BufferAllocator alloc;
    plaits::DecayEnvelope decayEnv; plaits::LPGEnvelope lpgEnv; plaits::LowPassGate lpg; stmlib::Limiter limiter;
    Recipe recipe;
    float tuning = 0.0f;
    double sampleRate = 48000.0;
    float out[plaits::kMaxBlockSize] = {}, aux[plaits::kMaxBlockSize] = {};

    bool sounding = false, gate = false, strike = false, gateHigh = false;
    int strikeWait = 0;                  // blocks of silence on the trigger before a new strike is seen
    float level = 0.0f, tail = 0.0f, note = 48.0f, lastNote = 48.0f, velocity = 0.8f, loud = 0.0f;
    float playing = 48.0f, playingVelocity = 0.8f;
    int key = -1, quiet = 0;             // the key that plays it; blocks in a row with nothing to hear
    uint32_t born = 0;
    float knob[3] = {};

    void init(const Recipe& what, double rate, const float* knobs)
    {
        recipe = what; sampleRate = rate;
        tuning = (float) (12.0 * std::log2((double) plaits::kCorrectedSampleRate / rate)) + recipe.cents / 100.0f;     // the engines count on a slightly slower clock
        bool enveloped = false; float gain = 1.0f;
        switch (recipe.kind)
        {
            case kFm:        engine.reset(new plaits::FMEngine);          gain = 0.6f; break;
            case kFolder:    engine.reset(new plaits::WaveshapingEngine); gain = 0.7f; break;
            case kString:    engine.reset(new plaits::StringEngine);      gain = -1.0f; enveloped = true; break;
            case kModal:     engine.reset(new plaits::ModalEngine);       gain = -1.0f; enveloped = true; break;
            case kBoom:      engine.reset(new plaits::BassDrumEngine);    gain = 0.8f; enveloped = true; break;
            case kSixOp:     engine.reset(new plaits::SixOpEngine);       gain = 1.0f; enveloped = true; break;
            case kWavetable: engine.reset(new plaits::WavetableEngine);   gain = 0.6f; break;
            case kAdditive:  engine.reset(new plaits::AdditiveEngine);    gain = 0.8f; break;
            case kGrain:     engine.reset(new plaits::GrainEngine);       gain = 0.7f; break;
        }
        engine->post_processing_settings.already_enveloped = enveloped;
        engine->post_processing_settings.out_gain = engine->post_processing_settings.aux_gain = gain;
        alloc.Init(ram.data(), ram.size());
        engine->Init(&alloc);
        uint8_t bank[32 * 128];
        solidPatch(bank);
        engine->LoadUserData(recipe.kind == kSixOp ? bank : nullptr);
        engine->Reset();
        decayEnv.Init(); lpgEnv.Init(); lpg.Init(); limiter.Init();
        std::copy(knobs, knobs + 3, knob);
    }
    void press(int n, float v, int fromKey, const float* knobs) noexcept
    {
        key = fromKey; note = (float) (n + recipe.transpose); velocity = v;
        if (!sounding) { lastNote = note; std::copy(knobs, knobs + 3, knob); }
        gate = sounding = strike = true; quiet = 0;
    }

    // Adds the next 12 samples to `mix`.
    void render(float* mix, const float* knobTo) noexcept
    {
        if (!sounding) return;
        const float blk = (float) (kBlock / sampleRate);
        for (int k = 0; k < 3; ++k) knob[k] += 0.02f * (knobTo[k] - knob[k]);      // no zipper noise

        // The trigger has to fall before it can rise again, or a repeated note would not be struck.
        const bool struck = recipe.attack <= 0.0f;
        int trigger = plaits::TRIGGER_LOW;
        if (strike && strikeWait == 0) { strikeWait = gateHigh ? 2 : 1; gateHigh = false; }
        if (strikeWait > 0 && --strikeWait == 0)
        {
            strike = false; gateHigh = true; tail = 1.0f; if (struck) level = 1.0f;
            trigger = plaits::TRIGGER_RISING_EDGE; decayEnv.Trigger();
            playing = note; playingVelocity = velocity;
        }
        if (!gate && !strike && strikeWait == 0) gateHigh = false;
        if (gateHigh) trigger |= plaits::TRIGGER_HIGH;
        if (!struck) trigger = plaits::TRIGGER_UNPATCHED;       // it swells in instead

        if (gate || strike)
        {
            if (struck) level = recipe.sustain + (level - recipe.sustain) * std::exp(-blk / recipe.settle);
            else level += (1.0f - level) * (1.0f - std::exp(-blk / recipe.attack));
        }
        else { level *= std::exp(-blk / recipe.release); tail *= std::exp(-blk / recipe.release); }

        const float shortDecay = 200.0f * (float) kBlock / plaits::kSampleRate * stmlib::SemitonesToRatio(-96.0f * recipe.decay);
        decayEnv.Process(shortDecay * 2.0f);
        const float accented = level * (0.4f + 0.6f * playingVelocity);
        const float pressed = std::clamp(1.3f * accented / (0.3f + accented), 0.0f, 1.0f);

        plaits::EngineParameters p;
        p.trigger = trigger;
        p.accent = pressed;
        p.note = 0.5f * (playing + lastNote) + tuning; lastNote = playing;
        p.harmonics = knob[0]; p.morph = knob[2];
        const float mod = recipe.timbreMod * std::max(recipe.timbreMod - 0.05f, 0.05f) * 1.05f;
        p.timbre = std::clamp(knob[1] + mod * decayEnv.value(), 0.0f, 1.0f);

        bool enveloped = engine->post_processing_settings.already_enveloped;
        engine->Render(p, out, aux, kBlock, &enveloped);
        const float gain = engine->post_processing_settings.out_gain;
        if (gain < 0.0f) limiter.Process(-gain, out, kBlock); else for (int i = 0; i < kBlock; ++i) out[i] *= gain;
        if (!enveloped)
        {
            const float hf = recipe.colour;
            const float decayTail = 20.0f * (float) kBlock / plaits::kSampleRate * stmlib::SemitonesToRatio(-72.0f * recipe.decay + 12.0f * hf) - shortDecay;
            lpgEnv.ProcessLP(pressed, shortDecay, decayTail, hf);
            lpg.Process(lpgEnv.gain(), lpgEnv.frequency(), lpgEnv.hf_bleed(), out, kBlock);
        }
        // How hard the key was hit; and for the engines that ring by themselves, letting go of the key damps them.
        const float to = (0.3f + 0.7f * playingVelocity) * (enveloped && recipe.kind != kSixOp ? tail : 1.0f) * recipe.gain;
        float pk = 0.0f;
        for (int i = 0; i < kBlock; ++i)
        {
            loud += 0.01f * (to - loud);
            const float x = std::isfinite(out[i]) ? out[i] * loud : 0.0f;
            mix[i] += x;
            pk = std::max(pk, std::fabs(x));
        }
        quiet = pk < 1.5e-4f && !gate && !strike ? quiet + 1 : 0;
        if (quiet > 400) { sounding = false; gateHigh = false; level = 0.0f; }      // a tenth of a second of nothing: the voice rests
    }
};
} // namespace

struct SynthBrew::Impl
{
    static constexpr int kVoices = 10;
    std::vector<std::unique_ptr<SynthVoice>> voices;      // one for a bass, kVoices for a sound that plays chords
    uint32_t counter = 0;
    float knobTo[3] = {};
    float chunk[kBlock] = {};
    int chunkAt = kBlock;                // read position in chunk; kBlock: used up

    // ---- keys ----
    struct Key { uint8_t note, velocity; bool down; };
    static constexpr int kKeys = 32;
    Key keys[kKeys]; int keyCount = 0;   // held, in the order they were pressed (down false: only the pedal holds it)
    bool pedal = false;

    // ---- arpeggiator ----
    Place place;
    int64_t at = 0;                      // the next sample, on the song's clock while it plays, else on our own
    int64_t fired = -1, freeStart = 0;   // the last step played; where the pattern started while the song stands still
    int64_t stepOff = -1;                // when the sounding step is let go
    int stepIndex = 0; uint32_t seed = 7;
    bool arpWas = false, runningWas = false;

    bool chords() const noexcept { return voices.size() > 1; }
    void press(int n, float v) noexcept
    {
        // The same key again, else a resting voice, else the oldest one let go, else the oldest.
        SynthVoice* use = nullptr;
        for (auto& o : voices) if (o->sounding && o->key == n) { use = o.get(); break; }
        if (!use) for (auto& o : voices) if (!o->sounding) { use = o.get(); break; }
        if (!use) for (auto& o : voices) if (!o->gate && (!use || (int32_t) (o->born - use->born) < 0)) use = o.get();
        if (!use) for (auto& o : voices) if (!use || (int32_t) (o->born - use->born) < 0) use = o.get();
        use->born = counter++;
        use->press(n, v, n, knobTo);
    }
    void letGo() noexcept { for (auto& o : voices) o->gate = false; }
    void letGo(int n) noexcept { for (auto& o : voices) if (o->key == n) o->gate = false; }

    void removeKey(int i) noexcept { for (int k = i; k + 1 < keyCount; ++k) keys[k] = keys[k + 1]; --keyCount; }
    void keyDown(uint8_t n, uint8_t v) noexcept
    {
        for (int i = 0; i < keyCount; ++i) if (keys[i].note == n) { removeKey(i); break; }
        if (keyCount == kKeys) removeKey(0);
        const bool first = keyCount == 0;
        keys[keyCount++] = { n, v, true };
        if (place.pattern == 0) press(n, (float) v / 127.0f);
        else if (first) begin();
    }
    void keyUp(uint8_t n) noexcept
    {
        for (int i = 0; i < keyCount; ++i)
            if (keys[i].note == n) { if (pedal) keys[i].down = false; else drop(i); return; }
    }
    void drop(int i) noexcept
    {
        const bool top = i == keyCount - 1; const int n = keys[i].note;
        removeKey(i);
        if (place.pattern != 0) return;
        if (chords()) letGo(n);
        else if (keyCount == 0) letGo();
        else if (top) press(keys[keyCount - 1].note, (float) keys[keyCount - 1].velocity / 127.0f);      // back to the key still held
    }
    void setPedal(bool on) noexcept
    {
        pedal = on;
        if (!on) for (int i = keyCount - 1; i >= 0; --i) if (i < keyCount && !keys[i].down) drop(i);
    }
    void take(const uint8_t* b) noexcept      // one MIDI message
    {
        if (b[0] == 0x90 && b[2] > 0) keyDown(b[1], b[2]);
        else if (b[0] == 0x80 || b[0] == 0x90) keyUp(b[1]);
        else if (b[0] == 0xB0 && b[1] == 64) setPedal(b[2] >= 64);
        else if (b[0] == 0xB0 && b[1] == 123) { keyCount = 0; stepOff = -1; letGo(); }
    }

    double stepSamples() const noexcept
    {
        static const double beats[kSpeedCount] = { 0.5, 1.0 / 3.0, 0.25, 1.0 / 6.0 };
        return std::max(64.0, beats[std::clamp(place.speed, 0, kSpeedCount - 1)] * place.samplesPerBeat);
    }
    // Which step the clock is on, and how far into it (0..1). Two samples late, so a chord written on the beat is in first.
    int64_t stepNow(double& into) const noexcept
    {
        const double x = ((double) (at - 2) - (place.running ? place.gridOffset : (double) freeStart)) / stepSamples();
        const double whole = std::floor(x); into = x - whole;
        return (int64_t) whole;
    }
    // The first key of a new chord: the pattern starts over. Played a touch late, it still sounds at once; early, it waits.
    void begin() noexcept
    {
        stepIndex = 0;
        if (!place.running) { freeStart = at - 2; fired = -1; return; }
        double into; const int64_t s = stepNow(into);
        fired = into < 0.5 ? s - 1 : s;
    }
    void arpeggiate() noexcept
    {
        if (stepOff >= 0 && at >= stepOff) { letGo(); stepOff = -1; }
        if (keyCount == 0) return;
        double into; const int64_t s = stepNow(into);
        if (s == fired) return;
        fired = s;
        uint8_t sorted[kKeys]; int loudest = 0;
        for (int i = 0; i < keyCount; ++i) { sorted[i] = keys[i].note; loudest = std::max<int>(loudest, keys[i].velocity); }
        std::sort(sorted, sorted + keyCount);
        const int octaves = std::clamp(place.octaves, 1, 3), total = keyCount * octaves;
        auto nth = [&](int i) { return (int) sorted[i % keyCount] + 12 * (i / keyCount); };
        int n = sorted[0];
        switch (place.pattern)
        {
            case 1: n = nth(stepIndex % total); break;
            case 2: n = nth(total - 1 - stepIndex % total); break;
            case 3: { const int lap = std::max(1, 2 * total - 2), i = stepIndex % lap; n = nth(i < total ? i : lap - i); break; }
            case 4: n = sorted[0] + 12 * (stepIndex % (octaves + 1)); break;
            default: seed = seed * 1103515245u + 12345u; n = nth((int) ((seed >> 16) % (uint32_t) total)); break;
        }
        // The first of every four steps leans a little.
        const float v = (float) loudest / 127.0f * (stepIndex % 4 == 0 ? 1.0f : 0.8f);
        ++stepIndex;
        press(std::min(n, 120), v);
        stepOff = at + (int64_t) (stepSamples() * 0.6);
    }
};

SynthBrew::SynthBrew(int which, double sampleRate) : impl(new Impl), soundIndex(std::clamp(which, 0, kSoundCount - 1))
{
    Impl& d = *impl;
    const Recipe& recipe = kRecipes[soundIndex];
    for (int k = 0; k < 3; ++k) d.knobTo[k] = d.place.knobs[k] = kSounds[soundIndex].knobs[k];
    for (int i = 0; i < (recipe.chords ? Impl::kVoices : 1); ++i)
    {
        d.voices.emplace_back(new SynthVoice);
        d.voices.back()->init(recipe, sampleRate, d.knobTo);
    }
}
SynthBrew::~SynthBrew() = default;

void SynthBrew::where(const Place& p) noexcept
{
    Impl& d = *impl;
    // The clock: the song's while it plays, our own (carrying on from there) while it stands still.
    const bool jumped = p.running && (!d.runningWas || p.pos != d.at);
    if (p.running) d.at = p.pos;
    const bool arp = p.pattern != 0;
    const bool speedChanged = p.speed != d.place.speed || p.samplesPerBeat != d.place.samplesPerBeat;
    d.place = p;
    if (jumped || p.running != d.runningWas || speedChanged)
    {
        d.stepOff = d.stepOff >= 0 ? d.at : -1;
        if (!p.running) { d.freeStart = d.at - 2; d.fired = -1; }
        else { double into; const int64_t s = d.stepNow(into); d.fired = into < 0.02 ? s - 1 : s; }
    }
    if (arp != d.arpWas)
    {
        if (arp) { d.letGo(); if (d.keyCount > 0) d.begin(); }
        else { d.stepOff = -1; d.letGo(); }
        d.arpWas = arp;
    }
    d.runningWas = p.running;
    for (int k = 0; k < 3; ++k) d.knobTo[k] = std::clamp(p.knobs[k], 0.0f, 1.0f);
}

void SynthBrew::play(const Event* events, int count, float* left, float* right, int n) noexcept
{
    Impl& d = *impl;
    int next = 0;
    for (int i = 0; i < n;)
    {
        if (d.chunkAt >= kBlock)
        {
            // Everything due before the middle of the coming 12 samples happens now.
            for (; next < count && (int) events[next].frame < i + kBlock / 2; ++next) d.take(events[next].bytes);
            if (d.place.pattern != 0) d.arpeggiate();
            std::fill(d.chunk, d.chunk + kBlock, 0.0f);
            for (auto& v : d.voices) v->render(d.chunk, d.knobTo);
            d.chunkAt = 0;
        }
        const int m = std::min(n - i, kBlock - d.chunkAt);
        for (int k = 0; k < m; ++k) { left[i + k] += d.chunk[d.chunkAt + k]; right[i + k] += d.chunk[d.chunkAt + k]; }
        d.chunkAt += m; d.at += m; i += m;
    }
    for (; next < count; ++next) d.take(events[next].bytes);       // the last few samples of the block fall in 12 that are already made
}

} // namespace musicbrew
