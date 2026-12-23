// MusicBrew - instruments that play notes: a sampled piano, a sampled bass, a pad made by our own synth, and
// instrument plugins from other makers (LV2), which are handed the notes as MIDI and make the sound themselves.
// An Instrument is the sound (loaded once, never changed, so the audio thread reads it freely).
// An InstrumentShared belongs to one track: the notes sounding on it, and the notes arriving live from a keyboard.
#pragma once

#include "AudioClip.hpp"
#include "Finish.hpp"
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
        struct Loop { double start = 0.0, end = 0.0; };            // in frames; end 0: none, the sound dies away by itself
        std::vector<Loop> loops;                                   // a held sound goes round here until the key is let go
    };
    uint64_t id = 0;              // unique per loaded instrument; lets the audio thread notice a change
    std::string name;
    bool pad = false;             // no samples: the built-in pad synth
    bool external = false;        // no samples: a plugin on the track makes the sound (Track::player)
    double release = 0.3;         // seconds a note takes to die away after the key is let go
    bool line = false;            // one note at a time, as on a mono synth: a new note takes over from the last
    double glide = 0.0;           // seconds to slide to a note played before the last one was let go; 0: it starts afresh
    std::vector<Zone> strum;      // a second set of samples, strummed across the octaves by itself while a chord is held
    double attack = 0.0;          // seconds a note takes to swell in; 0: as it was recorded
    std::vector<Zone> zones;      // sorted by root
    Finish finish;                // tape, tone, chorus and so on, part of the sound
    // The reverb and echo that go with the sound: put on the track as its SpaceBrew effect when the sound is chosen.
    struct Space { int preset = -1; float mix = 0.0f; int echoSync = 0; float echo = 0.0f; } space;       // preset -1: none

    // Reads an instrument folder (see tools/instruments/build_instruments.py). Slow: never on the audio thread.
    static std::shared_ptr<const Instrument> load(const std::string& folder, double engineRate, std::string& error);
    static std::shared_ptr<const Instrument> makePad();
    static std::shared_ptr<const Instrument> makeExternal(const std::string& name);
};

// An instrument from another maker (a hosted plugin). The engine hands it each block's notes as MIDI.
struct PluginInstrument
{
    struct Event { uint32_t frame = 0; uint8_t bytes[3] = { 0, 0, 0 }; };      // a MIDI message, `frame` samples into the block
    virtual ~PluginInstrument() = default;
    // Audio thread. `events` are in order of frame, each before n. Adds n samples of its sound to left and right.
    virtual void play(const Event* events, int count, float* left, float* right, int n) noexcept = 0;
};

// The arpeggiator of a track: held keys become a pattern in time with the song.
struct Arp
{
    enum Pattern { Off, Up, Down, UpDown, Octaves, Random, Strum, kPatterns };
    static constexpr int kSpeeds = 4;                 // 1/8, 1/8 triplets, 1/16, 1/16 triplets
    int pattern = Off, speed = 2, octaves = 1;        // octaves 1..3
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
    FinishState finish;           // audio thread only

    // ---- live notes (a MIDI keyboard, the computer keyboard): any one thread at a time may push ----
    // velocity 0 lets the key go; note 255 with velocity 1 or 0 is the sustain pedal going down or up.
    void push(uint8_t note, uint8_t velocity) noexcept
    {
        const uint32_t w = writeAt.load(std::memory_order_relaxed);
        if (w - readAt.load(std::memory_order_acquire) >= kQueue) return;      // full: the note is dropped
        queue[w % kQueue] = (uint16_t) (note << 8 | velocity);
        writeAt.store(w + 1, std::memory_order_release);
    }

    // Audio thread: whether there is a key waiting or a note still ringing.
    bool sounding() const noexcept
    {
        if (writeAt.load(std::memory_order_acquire) != readAt.load(std::memory_order_relaxed)) return true;
        for (const auto& v : voices) if (v.on) return true;
        return false;
    }

    // ---- audio thread only ----
    struct Voice
    {
        bool on = false;
        const AudioClip* clip = nullptr;   // sampled instruments
        double loopStart = 0.0, loopEnd = 0.0;
        double glideTo = 1.0, glideK = 1.0, turnTo = 0.0; int turnAt = -1; int64_t turnLeft = -1;      // a slide to another note, waiting for its moment
        bool strummed = false;
        float releaseK = 0.0f;             // 0: the instrument's own release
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
    void silence() noexcept { for (auto& v : voices) v.on = false; letGoAll = true; }
    // Starts a note `delay` samples into the next block. `length` < 0: a live note, held until noteOff.
    void noteOn(const Instrument& inst, int note, float velocity, int delay, int64_t length, bool live, bool strummed = false) noexcept;
    // This block's notes, from the song and the keyboard: straight to noteOn, or through the arpeggiator.
    void playNotes(const Instrument& inst, const std::vector<NoteRT>& notes, const Arp& arp, int64_t pos, int n, bool running, double samplesPerBeat, double gridOffset) noexcept;
    void noteOff(int note) noexcept;                 // a live key let go (kept ringing while the pedal is down)
    void releaseWritten() noexcept;                  // the song stopped: written notes die away
    void takeLive(const Instrument& inst) noexcept;  // start and stop what arrived from the keyboard
    // Adds every sounding voice to the buffers.
    void render(const Instrument& inst, float* left, float* right, int n, double sampleRate) noexcept;

    // render(), and the finishing that belongs to the sound. Once it has died away completely the finishing rests.
    // False: there was nothing to hear.
    bool sound(const Instrument& inst, float* left, float* right, int n, double sampleRate) noexcept
    {
        bool any = false;
        for (const auto& v : voices) any = any || v.on;
        render(inst, left, right, n, sampleRate);
        if (any || inst.id != quietId) { quietFor = 0; quietId = inst.id; }
        if (quietFor > (int64_t) sampleRate) return false;
        finish.process(inst.finish, inst.id, left, right, n, sampleRate);
        if (!any)
        {
            float m = 0.0f;
            for (int i = 0; i < n; ++i) m = std::fmax(m, std::fmax(std::fabs(left[i]), std::fabs(right[i])));
            quietFor = m > 1e-6f ? 0 : quietFor + n;
        }
        return true;
    }

    // For a plugin instrument: this block's MIDI, from [pos, pos + n) of the song. What the keyboard sent comes first;
    // then the written notes that start and end in the block, a note's end before a new note on the same frame.
    // Stopping, a jump (the cycle starting again, a click on the ruler) or silence() lets go of the written notes still held.
    // Returns how many events were written to `out`.
    int midiFor(const std::vector<NoteRT>& notes, int64_t pos, int n, bool running, PluginInstrument::Event* out, int max) noexcept;

private:
    void keyDown(const Instrument& inst, int note, float velocity) noexcept;
    void keyUp(const Instrument& inst, int note) noexcept;
    // The keys held down now, in the order they were pressed (`down` false: only the pedal holds it).
    struct Key { uint8_t note = 0; float velocity = 0.0f; bool down = false; int64_t since = 0; };
    static constexpr int kKeys = 32;
    Key keys[kKeys];
    int keyCount = 0;
    int64_t keysSince = 0, clock = 0;    // when the first of them went down; samples on the arpeggiator's clock
    int64_t lastStep = INT64_MIN;        // the step played last, so a late key does not play it twice
    bool arpWas = false, ranBefore = false, freshKeys = false;
    // A plugin instrument's written notes that are sounding, and when each is let go.
    struct Held { int64_t end = 0; uint8_t note = 0; };
    static constexpr int kHeld = 256;
    Held held[kHeld];
    int heldCount = 0;
    int64_t expect = -1;          // where the next block should start if the song plays straight on
    int64_t quietFor = 0; uint64_t quietId = 0;      // sound(): samples since anything was heard, and of which instrument
    bool letGoAll = false;        // silence() was called: the plugin is told to stop every note
    static constexpr uint32_t kQueue = 256;
    uint16_t queue[kQueue] = {};
    std::atomic<uint32_t> writeAt { 0 }, readAt { 0 };
};

} // namespace musicbrew
