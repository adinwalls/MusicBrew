// MusicBrew - the audio engine core (M0): transport and a metronome click.
// Everything in process() is real-time safe: no allocation, locks, I/O or logging.
// The UI talks to it only through atomics.
#pragma once

#include <atomic>
#include <cmath>
#include <cstdint>

namespace musicbrew
{

class Engine
{
public:
    static constexpr double kLoopBeats = 64.0;   // 16 bars of 4/4, cycling

    void prepare(double sampleRate) noexcept { sr = sampleRate; clickAge = -1; }

    // ---- called from the UI thread ----
    void setPlaying(bool p) noexcept { playing.store(p, std::memory_order_relaxed); }
    bool isPlaying() const noexcept { return playing.load(std::memory_order_relaxed); }
    void setTempo(double bpm) noexcept { tempo.store(bpm, std::memory_order_relaxed); }
    double getTempo() const noexcept { return tempo.load(std::memory_order_relaxed); }
    void setVolume(float v) noexcept { volume.store(v, std::memory_order_relaxed); }
    float getVolume() const noexcept { return volume.load(std::memory_order_relaxed); }
    void rewind() noexcept { rewindRequest.store(true, std::memory_order_relaxed); }
    double positionBeats() const noexcept { return uiBeats.load(std::memory_order_relaxed); }
    // Peak since the last call, per channel (the meter reads and clears it).
    float takePeak(int ch) noexcept { return peak[ch].exchange(0.0f, std::memory_order_relaxed); }

    // ---- called from the audio thread ----
    void process(float* left, float* right, int frames) noexcept
    {
        if (rewindRequest.exchange(false, std::memory_order_relaxed)) { beats = 0.0; clickAge = -1; started = false; }
        const bool run = playing.load(std::memory_order_relaxed);
        const double inc = tempo.load(std::memory_order_relaxed) / 60.0 / sr;
        const float target = volume.load(std::memory_order_relaxed);
        float pkL = 0.0f, pkR = 0.0f;
        for (int i = 0; i < frames; ++i)
        {
            gain += 0.002f * (target - gain);              // smooth volume changes
            float out = 0.0f;
            if (run)
            {
                if (!started || std::floor(beats + inc) > std::floor(beats))
                {
                    const long beat = started ? (long) std::floor(beats + inc) : (long) std::floor(beats);
                    clickHz = (beat % 4 == 0) ? 1760.0 : 880.0;   // accent the bar line
                    clickAge = 0;
                    started = true;
                }
                beats += inc;
                if (beats >= kLoopBeats) beats -= kLoopBeats;
            }
            else started = false;
            if (clickAge >= 0)
            {
                const double t = clickAge / sr;
                out = (float) (std::sin(2.0 * M_PI * clickHz * t) * std::exp(-t / 0.012)) * 0.5f;
                if (++clickAge > (long) (0.08 * sr)) clickAge = -1;
            }
            out *= gain;
            left[i] = out; right[i] = out;
            pkL = std::fmax(pkL, std::fabs(out)); pkR = pkL;
        }
        uiBeats.store(beats, std::memory_order_relaxed);
        raisePeak(0, pkL); raisePeak(1, pkR);
    }

private:
    void raisePeak(int ch, float v) noexcept
    {
        float old = peak[ch].load(std::memory_order_relaxed);
        while (v > old && !peak[ch].compare_exchange_weak(old, v, std::memory_order_relaxed)) {}
    }

    double sr = 48000.0, beats = 0.0, clickHz = 880.0;
    long clickAge = -1;
    bool started = false;
    float gain = 0.0f;
    std::atomic<bool> playing { false }, rewindRequest { false };
    std::atomic<double> tempo { 120.0 }, uiBeats { 0.0 };
    std::atomic<float> volume { 0.8f };
    std::atomic<float> peak[2] { 0.0f, 0.0f };
};

} // namespace musicbrew
