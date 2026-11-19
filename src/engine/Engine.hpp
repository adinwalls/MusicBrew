// MusicBrew - the audio engine core: transport, tracks with audio regions, a mixer and a metronome.
//
// Threading: process() runs on the audio thread and is real-time safe (no allocation, locks, I/O
// or logging). The UI thread owns the Session (Session.hpp), builds an immutable Snapshot of it
// and hands it over with publish(); the audio thread swaps it in at the start of a block and
// passes the old one back through a lock-free queue for the UI thread to delete.
#pragma once

#include "AudioClip.hpp"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

namespace musicbrew
{

// Per-track controls and meters, shared between the UI and audio threads through atomics.
struct TrackShared
{
    std::atomic<float> gain { 0.8f };      // 0..1 fader position; 0.8 is unity
    std::atomic<bool> mute { false }, solo { false };
    std::atomic<float> peak { 0.0f };
    float smoothed = 0.0f;                 // audio thread only

    float takePeak() noexcept { return peak.exchange(0.0f, std::memory_order_relaxed); }
    // Fader law: 0.8 -> 0 dB, 1.0 -> about +6 dB, 0 -> silence.
    static float faderToGain(float f) noexcept { const float x = f / 0.8f; return x * x * x; }
};

struct RegionRT
{
    std::shared_ptr<const AudioClip> clip;   // keeps the samples alive while the audio thread uses them
    int64_t start = 0, length = 0;           // in engine samples from the start of the song
};

struct TrackRT
{
    std::shared_ptr<TrackShared> shared;
    std::vector<RegionRT> regions;
};

struct Snapshot
{
    std::vector<TrackRT> tracks;
    double samplesPerBeat = 24000.0;
    int64_t loopLength = 64 * 24000;
};

class Engine
{
public:
    static constexpr double kLoopBeats = 64.0;   // 16 bars of 4/4, cycling
    static constexpr int kMaxBlock = 8192;

    Engine() { current = new Snapshot; }
    ~Engine()
    {
        delete current;
        delete pending.exchange(nullptr);
        collectGarbage();
    }
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    void prepare(double sampleRate) noexcept { sr = sampleRate; clickAge = -1; }
    double sampleRate() const noexcept { return sr; }

    // ---- UI thread ----
    void setPlaying(bool p) noexcept { playing.store(p, std::memory_order_relaxed); }
    bool isPlaying() const noexcept { return playing.load(std::memory_order_relaxed); }
    void setVolume(float v) noexcept { volume.store(v, std::memory_order_relaxed); }
    float getVolume() const noexcept { return volume.load(std::memory_order_relaxed); }
    void setMetronome(bool on) noexcept { metronome.store(on, std::memory_order_relaxed); }
    bool getMetronome() const noexcept { return metronome.load(std::memory_order_relaxed); }
    void rewind() noexcept { rewindRequest.store(true, std::memory_order_relaxed); }
    double positionBeats() const noexcept { return uiBeats.load(std::memory_order_relaxed); }
    float takePeak(int ch) noexcept { return peak[ch].exchange(0.0f, std::memory_order_relaxed); }

    // Hands a new snapshot to the audio thread. Takes ownership.
    void publish(Snapshot* s) noexcept
    {
        Snapshot* unseen = pending.exchange(s, std::memory_order_acq_rel);
        delete unseen;                         // the audio thread never saw this one
        if (!audioRunning.load(std::memory_order_relaxed)) adoptPending();   // nothing is processing: swap here
    }
    // Deletes snapshots the audio thread has finished with. Call regularly from the UI thread.
    void collectGarbage() noexcept
    {
        size_t r = trashRead.load(std::memory_order_relaxed);
        const size_t w = trashWrite.load(std::memory_order_acquire);
        while (r != w) { delete trash[r % kTrash]; ++r; }
        trashRead.store(r, std::memory_order_release);
    }
    // The output calls this when its callback starts and stops.
    void setAudioRunning(bool on) noexcept { audioRunning.store(on, std::memory_order_relaxed); }

    // ---- audio thread ----
    void process(float* left, float* right, int frames) noexcept
    {
        adoptPending();
        const Snapshot& s = *current;
        if (rewindRequest.exchange(false, std::memory_order_relaxed)) { pos = 0; clickAge = -1; lastBeat = -1; }
        const bool run = playing.load(std::memory_order_relaxed);
        std::fill(left, left + frames, 0.0f);
        std::fill(right, right + frames, 0.0f);

        bool anySolo = false;
        for (const auto& t : s.tracks) anySolo = anySolo || t.shared->solo.load(std::memory_order_relaxed);

        if (run)
        {
            // Split the block wherever the cycle wraps, so regions stay sample-accurate across the loop.
            int done = 0;
            while (done < frames)
            {
                const int n = (int) std::min<int64_t>(frames - done, s.loopLength - pos);
                mixTracks(s, anySolo, left + done, right + done, n);
                if (metronome.load(std::memory_order_relaxed)) startClicks(s, n, done);
                pos += n; done += n;
                if (pos >= s.loopLength) { pos = 0; lastBeat = -1; }
            }
        }
        else
        {
            lastBeat = -1;
            for (const auto& t : s.tracks) t.shared->smoothed = 0.0f;   // fade in again on the next play
        }
        renderClick(left, right, frames);

        const float target = TrackShared::faderToGain(volume.load(std::memory_order_relaxed));   // 0.8 is unity, like the track faders
        float pkL = 0.0f, pkR = 0.0f;
        for (int i = 0; i < frames; ++i)
        {
            master += 0.002f * (target - master);
            left[i] = clip(left[i] * master); right[i] = clip(right[i] * master);
            pkL = std::fmax(pkL, std::fabs(left[i])); pkR = std::fmax(pkR, std::fabs(right[i]));
        }
        uiBeats.store((double) pos / s.samplesPerBeat, std::memory_order_relaxed);
        raise(peak[0], pkL); raise(peak[1], pkR);
    }

private:
    static float clip(float x) noexcept { return x > 1.0f ? 1.0f : (x < -1.0f ? -1.0f : x); }
    static void raise(std::atomic<float>& a, float v) noexcept
    {
        float old = a.load(std::memory_order_relaxed);
        while (v > old && !a.compare_exchange_weak(old, v, std::memory_order_relaxed)) {}
    }

    void adoptPending() noexcept
    {
        Snapshot* next = pending.exchange(nullptr, std::memory_order_acq_rel);
        if (next == nullptr) return;
        // Keep the musical position when the tempo (samples per beat) changes.
        if (next->samplesPerBeat != current->samplesPerBeat)
            pos = (int64_t) std::llround((double) pos / current->samplesPerBeat * next->samplesPerBeat);
        if (pos >= next->loopLength) pos = 0;
        const size_t w = trashWrite.load(std::memory_order_relaxed);
        if (w - trashRead.load(std::memory_order_acquire) < kTrash) { trash[w % kTrash] = current; trashWrite.store(w + 1, std::memory_order_release); }
        // (If the queue were ever full the old snapshot would be leaked rather than freed on the audio thread.)
        current = next;
    }

    void mixTracks(const Snapshot& s, bool anySolo, float* left, float* right, int n) noexcept
    {
        for (const auto& t : s.tracks)
        {
            TrackShared& sh = *t.shared;
            const bool audible = !sh.mute.load(std::memory_order_relaxed) && (!anySolo || sh.solo.load(std::memory_order_relaxed));
            const float target = audible ? TrackShared::faderToGain(sh.gain.load(std::memory_order_relaxed)) : 0.0f;
            float g = sh.smoothed, pk = 0.0f;
            if (target == 0.0f && g < 1e-5f) { sh.smoothed = 0.0f; continue; }
            for (int i = 0; i < n; ++i) scratchL[i] = scratchR[i] = 0.0f;
            for (const auto& r : t.regions)
            {
                const int64_t a = std::max<int64_t>(pos, r.start), b = std::min<int64_t>(pos + n, r.start + r.length);
                if (b <= a) continue;
                const float* cl = r.clip->left.data() + (a - r.start);
                const float* cr = r.clip->right.data() + (a - r.start);
                float* dl = scratchL + (a - pos); float* dr = scratchR + (a - pos);
                for (int64_t i = 0; i < b - a; ++i) { dl[i] += cl[i]; dr[i] += cr[i]; }
            }
            for (int i = 0; i < n; ++i)
            {
                g += 0.002f * (target - g);            // click-free fader, mute and solo
                const float l = scratchL[i] * g, r = scratchR[i] * g;
                left[i] += l; right[i] += r;
                pk = std::fmax(pk, std::fmax(std::fabs(l), std::fabs(r)));
            }
            sh.smoothed = g;
            raise(sh.peak, pk);
        }
    }

    // Finds beats that start inside [pos, pos + n) and schedules the click (at most one per block segment).
    void startClicks(const Snapshot& s, int n, int offsetInBlock) noexcept
    {
        const int64_t firstBeat = (int64_t) std::ceil((double) pos / s.samplesPerBeat - 1e-9);
        const int64_t at = (int64_t) std::llround((double) firstBeat * s.samplesPerBeat);
        if (at >= pos && at < pos + n && firstBeat != lastBeat)
        {
            lastBeat = firstBeat;
            clickHz = (firstBeat % 4 == 0) ? 1760.0 : 880.0;
            clickAge = 0;
            clickDelay = offsetInBlock + (int) (at - pos);
        }
    }
    void renderClick(float* left, float* right, int frames) noexcept
    {
        if (clickAge < 0) return;
        for (int i = clickDelay; i < frames && clickAge >= 0; ++i)
        {
            const double t = (double) clickAge / sr;
            const float v = (float) (std::sin(2.0 * M_PI * clickHz * t) * std::exp(-t / 0.012)) * 0.5f;
            left[i] += v; right[i] += v;
            if (++clickAge > (long) (0.08 * sr)) clickAge = -1;
        }
        clickDelay = 0;
    }

    static constexpr size_t kTrash = 64;
    double sr = 48000.0, clickHz = 880.0;
    int64_t pos = 0, lastBeat = -1;
    long clickAge = -1;
    int clickDelay = 0;
    float master = 0.0f;
    float scratchL[kMaxBlock], scratchR[kMaxBlock];
    Snapshot* current = nullptr;                      // audio thread (or UI thread while audio is stopped)
    std::atomic<Snapshot*> pending { nullptr };
    Snapshot* trash[kTrash] = {};
    std::atomic<size_t> trashWrite { 0 }, trashRead { 0 };
    std::atomic<bool> playing { false }, rewindRequest { false }, metronome { true }, audioRunning { false };
    std::atomic<double> uiBeats { 0.0 };
    std::atomic<float> volume { 0.8f };
    std::atomic<float> peak[2] { 0.0f, 0.0f };
};

} // namespace musicbrew
