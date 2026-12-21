// MusicBrew - instruments that play notes: a sampled piano, a sampled bass, and a pad made by our own synth.
// An Instrument is the sound (loaded once, never changed, so the audio thread reads it freely).
// An InstrumentShared belongs to one track: the notes sounding on it, and the notes arriving live from a keyboard.
#pragma once

#include "AudioClip.hpp"
#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace musicbrew
{

struct Instrument
{
    struct Zone
    {
        int root = 60;                                             // the MIDI note the samples were played at
        std::vector<std::shared_ptr<const AudioClip>> layers;      // soft to hard
        std::vector<float> gains;                                  // evens the layers out
    };
    uint64_t id = 0;              // unique per loaded instrument; lets the audio thread notice a change
    std::string name;
    bool pad = false;             // no samples: the built-in pad synth
    double release = 0.3;         // seconds a note takes to die away after the key is let go
    std::vector<Zone> zones;      // sorted by root

    // Reads an instrument folder (see tools/instruments/build_instruments.py). Slow: never on the audio thread.
    static std::shared_ptr<const Instrument> load(const std::string& folder, double engineRate, std::string& error);
    static std::shared_ptr<const Instrument> makePad();
};

// One written note, resolved to samples from the start of the song.
struct NoteRT
{
    int64_t start = 0, length = 0;
    uint8_t note = 60;
    float velocity = 0.8f;       // 0..1
};

struct InstrumentShared
{
    static constexpr int kVoices = 40;
    std::atomic<float> peak { 0.0f };

    // ---- live notes (a MIDI keyboard, the computer keyboard): any one thread at a time may push ----
    // velocity 0 lets the key go; note 255 with velocity 1 or 0 is the sustain pedal going down or up.
    void push(uint8_t note, uint8_t velocity) noexcept
    {
        const uint32_t w = writeAt.load(std::memory_order_relaxed);
        if (w - readAt.load(std::memory_order_acquire) >= kQueue) return;      // full: the note is dropped
        queue[w % kQueue] = (uint16_t) (note << 8 | velocity);
        writeAt.store(w + 1, std::memory_order_release);
    }

    // ---- audio thread only ----
    struct Voice
    {
        bool on = false;
        const AudioClip* clip = nullptr;   // sampled instruments
        double at = 0.0, step = 1.0;       // where in the clip, and how fast it is read (the pitch)
        float gain = 1.0f, env = 1.0f;
        int delay = 0;                     // samples into the current block before it starts
        int64_t left = -1;                 // samples until the key is let go; -1: held until told otherwise
        bool live = false, releasing = false, pedalHeld = false;
        uint8_t note = 0;
        uint32_t born = 0;
        double phase[3] = { 0, 0, 0 }, hz = 0.0;      // the pad's oscillators
        float lowL = 0.0f, lowR = 0.0f, attack = 0.0f;
    };
    Voice voices[kVoices];
    uint64_t instrumentId = 0;
    uint32_t counter = 0;
    bool pedal = false;
    void silence() noexcept { for (auto& v : voices) v.on = false; }
    // Starts a note `delay` samples into the next block. `length` < 0: a live note, held until noteOff.
    void noteOn(const Instrument& inst, int note, float velocity, int delay, int64_t length, bool live) noexcept;
    void noteOff(int note) noexcept;                 // a live key let go (kept ringing while the pedal is down)
    void releaseWritten() noexcept;                  // the song stopped: written notes die away
    void takeLive(const Instrument& inst) noexcept;  // start and stop what arrived from the keyboard
    // Adds every sounding voice to the buffers.
    void render(const Instrument& inst, float* left, float* right, int n, double sampleRate) noexcept;

private:
    static constexpr uint32_t kQueue = 256;
    uint16_t queue[kQueue] = {};
    std::atomic<uint32_t> writeAt { 0 }, readAt { 0 };
};

} // namespace musicbrew
