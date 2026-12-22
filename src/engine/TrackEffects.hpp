// MusicBrew - the simple built-in track effects: LevelBrew (vocal rider) and the compressor.
#pragma once

#include "Insert.hpp"
#include <chrono>
#include <cstdint>

namespace spacebrew { struct Stage; }
namespace levelbrew { struct Curve; struct Analysis; }
namespace tunebrew { class TuneEngine; }
namespace spacebrew { class Engine; }

namespace musicbrew
{

// A knob on a simple effect: what it is called, its range and where it starts.
struct EffectKnob { const char* symbol; const char* name; float min, max, def; const char* unit; };

// LevelBrew, Adin's vocal rider. It reads the whole take before a note is played and works out a smooth
// gain curve that evens the performance out; while the song plays it applies that curve at the playhead.
// The engine is LevelBrew's own (engines/level-brew, header only); this adapts it.
class LevelInsert final : public Insert
{
public:
    enum { pStrength, pRange, pSpeed, pOutput, pCount };
    static const EffectKnob kKnobs[pCount];
    explicit LevelInsert(double sampleRate);
    ~LevelInsert() override;
    const char* type() const noexcept override { return "levelbrew"; }
    void locate(int64_t pos, bool running) noexcept override { at = pos; run = running; }
    void process(float* l, float* r, int n) noexcept override;
    int numParams() const noexcept override { return pCount; }
    float param(int i) const noexcept override { return i >= 0 && i < pCount ? values[i].load(std::memory_order_relaxed) : 0.0f; }
    void setParam(int i, float v) noexcept override;        // UI thread: rebuilds the curve

    // UI thread. The track's audio as one mono line from the start of the song, and a number that changes
    // whenever that audio does (so the take is only read again when it has to be).
    void setAudio(const std::vector<float>& mono, uint64_t signature);
    uint64_t signature() const noexcept { return sig; }
    void collect();                                          // frees curves the audio thread has finished with
    float rideDb() const noexcept { return meter.load(std::memory_order_relaxed); }   // what it is doing right now
    // For the display: the take's level and the ride, `points` values each across `seconds` of song.
    void display(int points, double seconds, std::vector<float>& level, std::vector<float>& ride) const;

private:
    void rebuild();
    double sr;
    std::atomic<float> values[pCount];
    std::atomic<const levelbrew::Curve*> curve { nullptr };
    std::atomic<float> meter { 0.0f };
    std::unique_ptr<levelbrew::Analysis> analysis;
    std::vector<std::pair<std::shared_ptr<levelbrew::Curve>, std::chrono::steady_clock::time_point>> owned;
    uint64_t sig = 0;
    // audio thread
    int64_t at = 0;
    bool run = false;
    double g = 1.0, rideMix = 0.0;
};

// TuneBrew, Adin's pitch correction. The engine is TuneBrew's own (engines/tune-brew, header only).
// MusicBrew shows the controls that shape the sound; the key comes from the song.
class TuneInsert final : public Insert
{
public:
    enum { pRetune, pAmount, pFlex, pHumanize, pVibrato, pTransition, pNatural, pKey, pScale, pPull, pTune, pCount };
    static const EffectKnob kKnobs[pCount];
    explicit TuneInsert(double sampleRate);
    ~TuneInsert() override;
    const char* type() const noexcept override { return "tunebrew"; }
    int latency() const noexcept override { return lat; }
    void locate(int64_t pos, bool running) noexcept override { if (running) at = pos; }
    void process(float* l, float* r, int n) noexcept override;
    int numParams() const noexcept override { return pCount; }
    float param(int i) const noexcept override { return i >= 0 && i < pCount ? values[i].load(std::memory_order_relaxed) : 0.0f; }
    // Setting pTune moves Retune, Amount, Pull, Flex, Humanize, Vibrato and Slides together (see tuneSettings).
    void setParam(int i, float v) noexcept override;        // UI thread
    // What the Tune knob at `tune` (0..100) sets each of the other knobs to.
    static float tuneSetting(int param, float tune) noexcept;
    // For the display: the pitch being sung (Hz, 0: none), the note it is pulled to (MIDI, -1: none), and by how many cents.
    float sungHz() const noexcept;
    float targetNote() const noexcept;
    float cents() const noexcept;

private:
    std::unique_ptr<tunebrew::TuneEngine> engine;
    std::atomic<float> values[pCount];
    int lat = 0;
    int64_t at = 0;      // audio thread: where in the song the next block starts
};

// The EQ: Airwindows EQ (MIT). Four moves that cover most of what a track needs: cut the rumble,
// then more or less low, middle and top.
class EqInsert final : public Insert
{
public:
    enum { pLowCut, pLow, pMid, pHigh, pOutput, pDeEss, pCount };
    static const EffectKnob kKnobs[pCount];
    explicit EqInsert(double sampleRate);
    // The deepest the de-esser has turned the top down since the last call, in dB (0 or negative).
    float takeDeEss() noexcept { return deEssed.exchange(0.0f, std::memory_order_relaxed); }
    ~EqInsert() override;
    const char* type() const noexcept override { return "eq"; }
    void process(float* l, float* r, int n) noexcept override;
    int numParams() const noexcept override { return pCount; }
    float param(int i) const noexcept override { return i >= 0 && i < pCount ? values[i].load(std::memory_order_relaxed) : 0.0f; }
    void setParam(int i, float v) noexcept override;

private:
    std::unique_ptr<spacebrew::Stage> stage;
    std::atomic<float> values[pCount];
    std::atomic<bool> dirty { true };
    // The de-esser (MusicBrew's own): the signal is split at about 4.5 kHz; while the top dominates (an "s",
    // a "t", a "sh") the top alone is turned down, and the rest of the voice is left exactly as it was.
    double sr;
    double lo1[2] = {}, lo2[2] = {}, envTop = 0.0, envAll = 0.0, gainTop = 1.0;
    std::atomic<float> deEssed { 0.0f };
};

// The compressor: Airwindows Pressure4 (MIT), with the loudness matched before and after so that
// turning Squeeze up makes the track denser, not louder.
class CompInsert final : public Insert
{
public:
    enum { pSqueeze, pSpeed, pOutput, pCount };
    static const EffectKnob kKnobs[pCount];
    explicit CompInsert(double sampleRate);
    ~CompInsert() override;
    const char* type() const noexcept override { return "compressor"; }
    void process(float* l, float* r, int n) noexcept override;
    int numParams() const noexcept override { return pCount; }
    float param(int i) const noexcept override { return i >= 0 && i < pCount ? values[i].load(std::memory_order_relaxed) : 0.0f; }
    void setParam(int i, float v) noexcept override;
    // The deepest gain reduction since the last call, in dB (0 or negative).
    float takeReduction() noexcept { return reduction.exchange(0.0f, std::memory_order_relaxed); }

private:
    double sr;
    std::unique_ptr<spacebrew::Stage> stage;
    std::atomic<float> values[pCount];
    std::atomic<float> reduction { 0.0f };
    float squeezeSet = -1.0f, speedSet = -1.0f;
    double eIn = 0.0, eOut = 0.0, envIn = 0.0, envOut = 0.0;
    float makeup = 1.0f, trim = 1.0f;
    std::vector<float> keepL, keepR;
};

// SpaceBrew on one track: its own reverb setting and echo, separate from the Space send that every
// track shares. The engine is SpaceBrew's own (engines/space-brew).
class SpaceInsert final : public Insert
{
public:
    enum { pPreset, pMix, pEchoOn, pTime, pRepeats, pEcho, pPingPong, pSync, pCount };
    static constexpr int kSyncCount = 7;                    // Free, then six note lengths
    static const char* syncName(int i) noexcept;
    static double syncBeats(int i) noexcept;                 // the echo time in beats (0 for Free)
    void setTempo(double bpm) noexcept;                      // UI thread: the song's tempo, for an echo set in beats
    static const EffectKnob kKnobs[pCount];
    explicit SpaceInsert(double sampleRate);
    ~SpaceInsert() override;
    const char* type() const noexcept override { return "spacebrew"; }
    void process(float* l, float* r, int n) noexcept override;
    int numParams() const noexcept override { return pCount; }
    float param(int i) const noexcept override { return i >= 0 && i < pCount ? values[i].load(std::memory_order_relaxed) : 0.0f; }
    void setParam(int i, float v) noexcept override;

private:
    std::unique_ptr<spacebrew::Engine> engine;
    std::vector<float> dry[2];                               // the sound as it came in, one block
    double drift[2] = {}, driftK = 0.0;                      // the constant offset some of the halls build up, and how fast it is followed
    std::atomic<float> values[pCount];
    std::atomic<bool> dirty { true };
    std::atomic<double> tempo { 120.0 };
    int presetSet = -1;
};

} // namespace musicbrew
