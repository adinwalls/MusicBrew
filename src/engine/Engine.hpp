// MusicBrew - the audio engine core: transport, tracks with audio regions, a mixer and a metronome.
//
// Threading: process() runs on the audio thread and is real-time safe (no allocation, locks, I/O
// or logging). The UI thread owns the Session (Session.hpp), builds an immutable Snapshot of it
// and hands it over with publish(); the audio thread swaps it in at the start of a block and
// passes the old one back through a lock-free queue for the UI thread to delete.
#pragma once

#include "Analog.hpp"
#include "AudioThread.hpp"
#include "AudioClip.hpp"
#include "DrumKit.hpp"
#include "Instrument.hpp"
#include "Insert.hpp"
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
    std::atomic<bool> monitor { false };   // the live input is heard through this track
    std::atomic<float> peak { 0.0f };
    std::atomic<float> pan { 0.0f };       // -1 left .. 1 right
    std::atomic<float> send { 0.0f };      // 0..1 fader-law send to the Space reverb
    std::atomic<float> tape { 0.0f };      // 0: no tape; up to 1: driven hard
    std::atomic<float> drive { 0.0f };     // 0: no saturator; up to 1: pushed 18 dB into it
    std::unique_ptr<ChannelStrip> strip;   // the analog channel; without one the track is mixed clean
    float smoothed = 0.0f;                 // audio thread only
    float panL = 1.0f, panR = 1.0f;        // audio thread only (smoothed pan gains)
    // Audio thread only: the block this track is making (left, right), and what of it goes to the Space reverb (left, right).
    static constexpr int kMaxBlock = 8192;
    std::unique_ptr<float[]> made = std::make_unique<float[]>(4 * kMaxBlock);
    bool sounding = false, sending = false;     // whether there is anything in them
    int64_t quietFor = 0;                       // samples since anything went into its effects or came out

    float takePeak() noexcept { return peak.exchange(0.0f, std::memory_order_relaxed); }
    // Fader law: 0.8 -> 0 dB, 1.0 -> about +6 dB, 0 -> silence.
    static float faderToGain(float f) noexcept { const float x = f / 0.8f; return x * x * x; }
};

// A drum track's kit mixer and its sounding voices. The controls are atomics shared with the UI;
// everything below "audio thread only" belongs to process().
struct DrumShared
{
    static constexpr int kVoices = 48;
    std::atomic<float> gain[kBuses];       // 0..1 fader position per kit channel; 0.8 is unity
    std::atomic<bool> mute[kBuses];
    std::atomic<float> peak[kBuses];
    DrumShared() { for (int b = 0; b < kBuses; ++b) { gain[b].store(0.8f); mute[b].store(false); peak[b].store(0.0f); smoothed[b] = 0.0f; } }
    float takePeak(int bus) noexcept { return peak[bus].exchange(0.0f, std::memory_order_relaxed); }

    // Plays one drum now, to hear it while its notes are written. Any thread; of several at once the last one counts.
    void tap(int piece, float velocity) noexcept { tapped.store((uint32_t) (piece + 1) << 8 | (uint32_t) std::lround(std::clamp(velocity, 0.0f, 1.0f) * 255.0f)); }
    std::atomic<uint32_t> tapped { 0 };

    // ---- audio thread only ----
    struct Voice
    {
        const AudioClip* clip = nullptr;   // nullptr: free
        long at = 0;                       // next sample of the clip
        int delay = 0;                     // samples into the current block before it starts
        int choke = -1;                    // -1: ringing; > 0: samples until the fade starts; 0: fading
        int fade = 0;                      // fade samples left
        float gl = 1.0f, gr = 1.0f;
        uint8_t piece = 0, bus = 0;
        uint32_t born = 0;
    };
    Voice voices[kVoices];
    float smoothed[kBuses];
    uint64_t kitId = 0;
    uint32_t counter = 0;
    void silence() noexcept { for (auto& v : voices) v.clip = nullptr; }
};

// One drum hit, resolved to a sample (velocity layer and round robin already chosen) and a position in samples.
struct HitRT
{
    int64_t start = 0;
    const AudioClip* clip = nullptr;       // owned by the kit, which the snapshot keeps alive
    float gl = 1.0f, gr = 1.0f;
    uint8_t piece = 0, bus = 0;
};

// Which sample a stroke plays, and how loud: the velocity picks a layer; inside a layer the level still moves a little.
inline bool soundOf(const DrumKit& kit, int which, float velocity, int robin, HitRT& out) noexcept
{
    if (which < 0 || which >= kPieces) return false;
    const auto& piece = kit.pieces[(size_t) which];
    const int layers = (int) piece.layers.size();
    if (layers == 0) return false;
    const float x = velocity * (float) layers;
    const int layer = std::clamp((int) std::ceil(x), 1, layers);
    const auto& robins = piece.layers[(size_t) layer - 1];
    if (robins.empty()) return false;
    const float level = (piece.linearVelocity ? velocity : 0.6f + 0.4f * std::clamp(x - (float) (layer - 1), 0.0f, 1.0f)) * piece.gain;
    const float angle = (std::clamp(piece.pan, -1.0f, 1.0f) + 1.0f) * 0.25f * (float) M_PI;   // equal power, unity in the centre
    out.clip = robins[(size_t) (robin % (int) robins.size())].get();
    out.gl = level * std::cos(angle) * (float) M_SQRT2; out.gr = level * std::sin(angle) * (float) M_SQRT2;
    out.piece = (uint8_t) which; out.bus = (uint8_t) busOf(which);
    return true;
}

struct RegionRT
{
    std::shared_ptr<const AudioClip> clip;   // keeps the samples alive while the audio thread uses them
    int64_t start = 0, length = 0;           // in engine samples from the start of the song
    int64_t offset = 0;                      // where in the clip the region starts
    int64_t fadeIn = 0, fadeOut = 0;         // samples of fade at each end
};

// One automated control of a track: its line as (sample, 0..1) points in order. Between points the value
// moves in a straight line; before the first and after the last it holds.
struct AutoRT
{
    enum { kVolume = -1, kPan = -2, kSend = -3 };
    int chain = kVolume;                     // one of the above, or which effect in TrackRT::chain
    int param = 0;                           // that effect's parameter
    float min = 0.0f, max = 1.0f;            // what 0 and 1 mean for it
    std::vector<std::pair<int64_t, float>> points;
    float at(int64_t pos) const noexcept
    {
        if (pos <= points.front().first) return points.front().second;
        if (pos >= points.back().first) return points.back().second;
        size_t lo = 0, hi = points.size() - 1;
        while (hi - lo > 1) { const size_t mid = (lo + hi) / 2; (points[mid].first <= pos ? lo : hi) = mid; }
        const double span = (double) (points[hi].first - points[lo].first);
        return span <= 0.0 ? points[hi].second : points[lo].second + (points[hi].second - points[lo].second) * (float) ((double) (pos - points[lo].first) / span);
    }
};

struct TrackRT
{
    std::shared_ptr<TrackShared> shared;
    std::vector<RegionRT> regions;
    std::shared_ptr<const DrumKit> kit;      // drum tracks only
    std::shared_ptr<DrumShared> drums;
    std::vector<HitRT> hits;                 // sorted by start
    std::shared_ptr<const Instrument> instrument;   // instrument tracks only
    std::shared_ptr<InstrumentShared> synth;
    Arp arp;
    std::shared_ptr<PluginInstrument> player; // an instrument plugin that makes the sound in place of `instrument`
    std::vector<NoteRT> notes;               // sorted by start
    static constexpr int kPlugins = 4;       // other people's plugins a track (or the master) can carry, after its own effects
    std::shared_ptr<Insert> chain[7 + kPlugins];   // the track's effects in the order the sound passes through them
    std::vector<AutoRT> automation;          // only lines with at least one point
};

struct Snapshot
{
    std::vector<TrackRT> tracks;
    double samplesPerBeat = 24000.0;
    int64_t loopLength = 64 * 24000;
    double gridOffset = 0.0;                 // samples from the start of the song to a bar line (the click follows it)
    std::shared_ptr<Insert> masterPlugins[TrackRT::kPlugins];   // on the whole mix, after the console and tape and before the master fader
    std::shared_ptr<const Instrument> chordVoice;               // plays a chord as it is chosen (see Session)
    std::shared_ptr<InstrumentShared> chordKeys;
};

// Threads that share the making of one block. share() calls job(who, 0 .. count - 1), each once, on any of them and on the
// calling thread, and returns when all of it is done.
struct Helpers
{
    virtual ~Helpers() = default;
    virtual void share(int count, void (*job)(void* who, int index), void* who) noexcept = 0;
};

class Engine
{
public:
    static constexpr double kMinBeats = 64.0;    // a song is at least 16 bars of 4/4; it grows with what is on its tracks
    static constexpr int kMaxBlock = TrackShared::kMaxBlock;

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
    // Without helpers the tracks are made one after the other; with them, side by side. The sound is the same to the last bit.
    // Set while nothing is processing. (Not for instrument plugins: those share one list of MIDI events.)
    void setHelpers(Helpers* h) noexcept { helpers = h; }

    // ---- UI thread ----
    void setPlaying(bool p) noexcept { playing.store(p, std::memory_order_relaxed); }
    bool isPlaying() const noexcept { return playing.load(std::memory_order_relaxed); }
    void setVolume(float v) noexcept { volume.store(v, std::memory_order_relaxed); }
    float getVolume() const noexcept { return volume.load(std::memory_order_relaxed); }
    void setMetronome(bool on) noexcept { metronome.store(on, std::memory_order_relaxed); }
    bool getMetronome() const noexcept { return metronome.load(std::memory_order_relaxed); }
    void rewind() noexcept { rewindRequest.store(true, std::memory_order_relaxed); }
    void seek(double beats) noexcept { seekRequest.store(beats, std::memory_order_relaxed); }

    // The analog path. Give the engine its master strip before the audio starts.
    void setMasterStrip(std::unique_ptr<MasterStrip> m) noexcept { masterStrip = std::move(m); }
    bool hasMasterStrip() const noexcept { return masterStrip != nullptr; }
    std::atomic<bool> analog { true };            // console and tape on (off: a clean digital mix, for comparing)
    std::atomic<float> masterTape { 0.3f };       // 0..1
    std::atomic<float> masterDrive { 0.0f };      // 0..1: the saturator on the whole mix
    // Loud: up to 12 dB pushed into a soft clipper after the master fader (Airwindows ClipOnly2), which also
    // catches any peak that would otherwise clip. takeLimited() says by how many dB the peaks were held back.
    std::atomic<float> masterLoud { 0.0f };       // 0..1
    float takeLimited() noexcept { return limited.exchange(0.0f, std::memory_order_relaxed); }
    float takeMasterHeat() noexcept { return masterStrip && masterStrip->drive ? masterStrip->drive->takeHeat() : 0.0f; }
    std::atomic<int> spacePreset { 7 };           // SpaceBrew factory preset for the shared reverb
    std::atomic<float> spaceReturn { 0.8f };      // fader-law level of the reverb in the mix
    std::atomic<bool> stopAtEnd { false };        // stop at the end of the song instead of cycling (used when exporting)
    // Live monitoring: the input is heard through the track whose TrackShared::monitor is set (and its effect).
    std::atomic<bool> monitorOn { false };

    // Recording. start: play with a count-in of `countInBeats` clicks, then capture the input until
    // stop or the end of the cycle. The capture stream hands its samples to captureInput(); the UI
    // thread drains them with readCaptured() and asks where the take started with recordStart().
    void startRecording(int countInBeats) noexcept
    {
        captureRead.store(captureWrite.load(std::memory_order_acquire), std::memory_order_release);   // drop anything stale
        recordStartPos.store(-1, std::memory_order_relaxed);
        captureFirst.store(-1, std::memory_order_relaxed);
        recordArmed.store(true, std::memory_order_relaxed);
        countInRequest.store(countInBeats, std::memory_order_relaxed);
        playing.store(true, std::memory_order_relaxed);
    }
    // Punch: with a range set, a take is only captured between these song positions (in samples), and the
    // song stops shortly after the range ends. -1: no range.
    std::atomic<int64_t> punchFrom { -1 }, punchTo { -1 };
    void stopRecording() noexcept { recordArmed.store(false, std::memory_order_relaxed); countInRequest.store(0, std::memory_order_relaxed); }
    bool isRecording() const noexcept { return recordActive.load(std::memory_order_relaxed); }
    bool isRecordArmed() const noexcept { return recordArmed.load(std::memory_order_relaxed); }
    bool isCountingIn() const noexcept { return countingIn.load(std::memory_order_relaxed); }
    int64_t recordStart() const noexcept { return recordStartPos.load(std::memory_order_relaxed); }   // samples; -1: not started
    double samplesPerBeat() const noexcept { return uiSamplesPerBeat.load(std::memory_order_relaxed); }
    float takeInputPeak() noexcept { return inputPeak.exchange(0.0f, std::memory_order_relaxed); }
    // `first`, where the input numbers its samples: the number of l[0]. captureFirst is then where the take began.
    std::atomic<int64_t> captureFirst { -1 };
    void captureInput(const float* l, const float* r, int n, int64_t first = -1) noexcept     // capture thread
    {
        float pk = 0.0f;
        for (int i = 0; i < n; ++i) pk = std::fmax(pk, std::fmax(std::fabs(l[i]), std::fabs(r[i])));
        raise(inputPeak, pk);
        if (monitorOn.load(std::memory_order_relaxed))
        {
            size_t mw = monWrite.load(std::memory_order_relaxed);
            for (int i = 0; i < n; ++i, ++mw) { monL[mw % kMon] = l[i]; monR[mw % kMon] = r[i]; }
            monWrite.store(mw, std::memory_order_release);
        }
        if (!recordActive.load(std::memory_order_relaxed)) return;
        if (captureFirst.load(std::memory_order_relaxed) < 0) captureFirst.store(first, std::memory_order_relaxed);
        size_t w = captureWrite.load(std::memory_order_relaxed);
        const size_t rd = captureRead.load(std::memory_order_acquire);
        for (int i = 0; i < n && w - rd < kCapture; ++i, ++w) { captureL[w % kCapture] = l[i]; captureR[w % kCapture] = r[i]; }
        captureWrite.store(w, std::memory_order_release);
    }
    size_t readCaptured(float* l, float* r, size_t max) noexcept          // UI thread
    {
        size_t rd = captureRead.load(std::memory_order_relaxed), n = 0;
        const size_t w = captureWrite.load(std::memory_order_acquire);
        for (; rd != w && n < max; ++rd, ++n) { l[n] = captureL[rd % kCapture]; r[n] = captureR[rd % kCapture]; }
        captureRead.store(rd, std::memory_order_release);
        return n;
    }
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
    void setAudioRunning(bool on) noexcept
    {
        audioRunning.store(on, std::memory_order_relaxed);
        if (!on) { recordActive.store(false, std::memory_order_relaxed); countingIn.store(false, std::memory_order_relaxed); }      // process() may not run again to say that a take has ended
    }

    // ---- audio thread ----
    void process(float* left, float* right, int frames) noexcept
    {
        const AudioThread calm;
        adoptPending();
        const Snapshot& s = *current;
        if (rewindRequest.exchange(false, std::memory_order_relaxed)) { pos = 0; clickAge = -1; lastBeat = -1; }
        const double seekTo = seekRequest.exchange(-1.0, std::memory_order_relaxed);
        if (seekTo >= 0.0) { pos = std::min<int64_t>(s.loopLength - 1, (int64_t) std::llround(seekTo * s.samplesPerBeat)); lastBeat = -1; }
        const bool run = playing.load(std::memory_order_relaxed);
        for (float* b : { busL, busR, cleanL, cleanR, sendL, sendR }) std::fill(b, b + frames, 0.0f);
        analogNow = masterStrip != nullptr && analog.load(std::memory_order_relaxed);

        // The live input for this block. If the input runs ahead, skip to its newest samples so the delay stays short.
        monitorNow = monitorOn.load(std::memory_order_relaxed);
        if (monitorNow)
        {
            const size_t w = monWrite.load(std::memory_order_acquire);
            if (w - monRead > (size_t) frames * 3 + 2048 || w < monRead) monRead = w > (size_t) frames ? w - (size_t) frames : 0;
            double eL = 0.0, eR = 0.0;
            for (int i = 0; i < frames; ++i)
            {
                if (monRead != w) { monInL[i] = monL[monRead % kMon]; monInR[i] = monR[monRead % kMon]; ++monRead; }
                else monInL[i] = monInR[i] = 0.0f;
                eL += (double) monInL[i] * monInL[i]; eR += (double) monInR[i] * monInR[i];
            }
            monoL += 0.05 * (eL - monoL); monoR += 0.05 * (eR - monoR);
            if (monoR < monoL * 0.01) std::copy(monInL, monInL + frames, monInR);          // a microphone on one input: both sides
            else if (monoL < monoR * 0.01) std::copy(monInR, monInR + frames, monInL);
        }

        bool anySolo = false;
        for (const auto& t : s.tracks) anySolo = anySolo || t.shared->solo.load(std::memory_order_relaxed);

        // A count-in holds the song still for a few clicks before it starts.
        const int request = countInRequest.exchange(0, std::memory_order_relaxed);
        if (request > 0 && run) { countInLeft = (int64_t) std::llround(request * s.samplesPerBeat); countInDone = 0; }
        if (!run) countInLeft = 0;
        int done = 0;
        if (countInLeft > 0)
        {
            const int n = (int) std::min<int64_t>(frames, countInLeft);
            // The clicks run on the song's grid, as if the song had been playing before its start.
            const int64_t from = pos - countInLeft;
            const int64_t beat = (int64_t) std::ceil(((double) from - s.gridOffset) / s.samplesPerBeat - 1e-9);
            const int64_t at = (int64_t) std::llround(s.gridOffset + (double) beat * s.samplesPerBeat);
            if (at >= from && at < from + n) { clickHz = ((beat % 4) + 4) % 4 == 0 ? 1760.0 : 880.0; clickAge = 0; clickDelay = (int) (at - from); }
            mixTracks(s, anySolo, 0, n, false);
            countInDone += n; countInLeft -= n; done = n;
        }
        countingIn.store(countInLeft > 0, std::memory_order_relaxed);

        if (run && countInLeft == 0)
        {
            const int64_t from = punchFrom.load(std::memory_order_relaxed), to = punchTo.load(std::memory_order_relaxed);
            if (done < frames && recordArmed.load(std::memory_order_relaxed) && !recordActive.load(std::memory_order_relaxed)
                && (from < 0 || pos + (frames - done) > from))
            {
                recordStartPos.store(pos, std::memory_order_relaxed);
                recordActive.store(true, std::memory_order_relaxed);
            }
            // Split the block wherever the cycle wraps, so regions stay sample-accurate across the loop.
            while (done < frames)
            {
                const int n = (int) std::min<int64_t>(frames - done, s.loopLength - pos);
                mixTracks(s, anySolo, done, n, true);
                if (metronome.load(std::memory_order_relaxed)) startClicks(s, n, done);
                pos += n; done += n;
                // A punched take ends a quarter of a second after its range (the input arrives late, so it must run on a little).
                if (to >= 0 && recordActive.load(std::memory_order_relaxed) && pos >= to + (int64_t) (0.25 * sr))
                {
                    recordArmed.store(false, std::memory_order_relaxed);
                    playing.store(false, std::memory_order_relaxed);
                    if (done < frames) mixTracks(s, anySolo, done, frames - done, false);
                    break;
                }
                if (pos >= s.loopLength)
                {
                    pos = 0; lastBeat = -1;
                    if (recordActive.load(std::memory_order_relaxed) || stopAtEnd.load(std::memory_order_relaxed))     // a take ends with the song
                    {
                        recordArmed.store(false, std::memory_order_relaxed);
                        playing.store(false, std::memory_order_relaxed);
                        if (done < frames) mixTracks(s, anySolo, done, frames - done, false);
                        break;
                    }
                }
            }
        }
        else if (done < frames)
        {
            lastBeat = -1;
            mixTracks(s, anySolo, done, frames - done, false);          // drums that were hit keep ringing after stop
        }
        if (recordActive.load(std::memory_order_relaxed) && !(playing.load(std::memory_order_relaxed) && recordArmed.load(std::memory_order_relaxed)))
            recordActive.store(false, std::memory_order_relaxed);

        // ---- master: Space reverb, the console's summing bus, tape ----
        if (masterStrip)
        {
            MasterStrip& m = *masterStrip;
            const int preset = spacePreset.load(std::memory_order_relaxed);
            if (preset != m.presetSet) { m.space.selectPreset(preset); m.presetSet = preset; }
            std::copy(sendL, sendL + frames, scratchL); std::copy(sendR, sendR + frames, scratchR);
            float* io[2] = { scratchL, scratchR };
            const bool fed = loudest(sendL, sendR, frames) > 0.0f;
            if (fed) spaceQuiet = 0;
            if (spaceQuiet < rest())
            {
                m.space.process(io, frames);                             // adds the reverb to its input
                if (!fed) spaceQuiet = loudest(scratchL, scratchR, frames) > kNothing ? 0 : spaceQuiet + frames;
            }
            const float ret = TrackShared::faderToGain(spaceReturn.load(std::memory_order_relaxed));
            for (int i = 0; i < frames; ++i) { scratchL[i] = (scratchL[i] - sendL[i]) * ret; scratchR[i] = (scratchR[i] - sendR[i]) * ret; }
            float* bus[2] = { busL, busR };
            if (analogNow) m.busIn->process(bus, bus, frames);
            for (int i = 0; i < frames; ++i) { left[i] = busL[i] + cleanL[i] + scratchL[i]; right[i] = busR[i] + cleanR[i] + scratchR[i]; }
            if (analogNow)
            {
                float* out[2] = { left, right };
                const float drive = masterDrive.load(std::memory_order_relaxed);
                if (drive > 0.001f) m.drive->process(left, right, frames, drive, sr);
                const float tape = masterTape.load(std::memory_order_relaxed);
                if (tape > 0.001f)
                {
                    if (tape != m.tapeSet) { setTapeAmount(*m.tape, tape, true); m.tapeSet = tape; }
                    m.tape->process(out, out, frames);
                }
                m.busOut->process(out, out, frames);
            }
        }
        else
            for (int i = 0; i < frames; ++i) { left[i] = busL[i] + cleanL[i]; right[i] = busR[i] + cleanR[i]; }
        for (const auto& f : s.masterPlugins) if (f && f->enabled.load(std::memory_order_relaxed)) f->process(left, right, frames);
        renderClick(left, right, frames);
        if (s.chordVoice && s.chordKeys && s.chordKeys->sounding())
        {
            std::fill(scratchL, scratchL + frames, 0.0f); std::fill(scratchR, scratchR + frames, 0.0f);
            s.chordKeys->playNotes(*s.chordVoice, noNotes, noArp, pos, frames, false, s.samplesPerBeat, s.gridOffset);
            s.chordKeys->sound(*s.chordVoice, scratchL, scratchR, frames, sr);
            for (int i = 0; i < frames; ++i) { left[i] += 0.7f * scratchL[i]; right[i] += 0.7f * scratchR[i]; }
        }

        const float target = TrackShared::faderToGain(volume.load(std::memory_order_relaxed));   // 0.8 is unity, like the track faders
        float pkL = 0.0f, pkR = 0.0f;
        const float push = std::pow(10.0f, 12.0f * std::clamp(masterLoud.load(std::memory_order_relaxed), 0.0f, 1.0f) / 20.0f);
        float before = 0.0f;
        for (int i = 0; i < frames; ++i)
        {
            master += 0.002f * (target - master); loud += 0.002f * (push - loud);
            left[i] *= master * loud; right[i] *= master * loud;
            before = std::fmax(before, std::fmax(std::fabs(left[i]), std::fabs(right[i])));
        }
        if (masterStrip)
        {
            float* out[2] = { left, right };
            masterStrip->clipper->process(out, out, frames);
            if (before > 0.955f) raise(limited, 20.0f * std::log10(before / 0.955f));        // 0.955 is where ClipOnly2 holds the peaks
        }
        for (int i = 0; i < frames; ++i)
        {
            left[i] = clip(left[i]); right[i] = clip(right[i]);
            pkL = std::fmax(pkL, std::fabs(left[i])); pkR = std::fmax(pkR, std::fabs(right[i]));
        }
        uiBeats.store((double) pos / s.samplesPerBeat, std::memory_order_relaxed);
        uiSamplesPerBeat.store(s.samplesPerBeat, std::memory_order_relaxed);
        raise(peak[0], pkL); raise(peak[1], pkR);
    }

private:
    static constexpr float kNothing = 1e-6f;                                       // -120 dB
    int64_t rest() const noexcept { return (int64_t) (8.0 * sr); }                 // longer than any echo leaves between two repeats
    static float loudest(const float* l, const float* r, int n) noexcept
    {
        float m = 0.0f;
        for (int i = 0; i < n; ++i) m = std::fmax(m, std::fmax(std::fabs(l[i]), std::fabs(r[i])));
        return m;
    }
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

    // `running` false: the transport is stopped, so nothing new starts; only drum tails are mixed.
    // The tracks' output goes to the console bus (analog channels), the clean bus, and the Space send,
    // each `offset` samples into the block.
    void mixTracks(const Snapshot& s, bool anySolo, int offset, int n, bool running) noexcept
    {
        struct Work { Engine* e; const Snapshot* s; bool anySolo; int offset, n; bool running; } w { this, &s, anySolo, offset, n, running };
        const auto job = [](void* who, int i) { Work& k = *static_cast<Work*>(who); k.e->makeTrack(k.s->tracks[(size_t) i], k.anySolo, k.offset, k.n, k.running); };
        const int count = (int) s.tracks.size();
        if (helpers != nullptr && count > 1) helpers->share(count, job, &w); else for (int i = 0; i < count; ++i) job(&w, i);
        // Added up in the order of the tracks, whoever was done first.
        for (const auto& t : s.tracks)
        {
            const TrackShared& sh = *t.shared;
            if (!sh.sounding) continue;
            const float* m = sh.made.get(); const float* l = m; const float* r = m + kMaxBlock; const float* sl = r + kMaxBlock; const float* sr2 = sl + kMaxBlock;
            const bool strip = analogNow && sh.strip;
            float* outL = (strip ? busL : cleanL) + offset; float* outR = (strip ? busR : cleanR) + offset;
            for (int i = 0; i < n; ++i) { outL[i] += l[i]; outR[i] += r[i]; }
            if (sh.sending) for (int i = 0; i < n; ++i) { sendL[offset + i] += sl[i]; sendR[offset + i] += sr2[i]; }
        }
    }

    // One track's block, into its own buffers. Touches nothing that belongs to another track.
    void makeTrack(const TrackRT& t, bool anySolo, int offset, int n, bool running) noexcept
    {
            TrackShared& sh = *t.shared;
            float* const madeL = sh.made.get(); float* const madeR = madeL + kMaxBlock;
            sh.sounding = sh.sending = false;
            // Automation: each automated control is put where its line is at the playhead, once a block
            // (the controls glide by themselves). Playing or stopped, so a control always shows its line.
            for (const auto& a : t.automation)
            {
                const float v = a.at(pos);
                if (a.chain == AutoRT::kVolume) sh.gain.store(v, std::memory_order_relaxed);
                else if (a.chain == AutoRT::kPan) sh.pan.store(v * 2.0f - 1.0f, std::memory_order_relaxed);
                else if (a.chain == AutoRT::kSend) sh.send.store(v, std::memory_order_relaxed);
                else if (a.chain >= 0 && a.chain < 7 && t.chain[a.chain]) t.chain[a.chain]->setParam(a.param, a.min + v * (a.max - a.min));
            }
            Insert* fxs[7 + TrackRT::kPlugins]; int fxCount = 0; int64_t fxLatency = 0;
            for (const auto& f : t.chain) if (f && f->enabled.load(std::memory_order_relaxed)) { fxs[fxCount++] = f.get(); fxLatency += f->latency(); }
            const bool fx = fxCount > 0;
            const bool live = monitorNow && sh.monitor.load(std::memory_order_relaxed);
            if (!running && !t.drums && !t.synth && !fx && !live) { sh.smoothed = 0.0f; return; }   // audio tracks fade in again on the next play
            const bool audible = !sh.mute.load(std::memory_order_relaxed) && (!anySolo || sh.solo.load(std::memory_order_relaxed));
            const float target = audible ? TrackShared::faderToGain(sh.gain.load(std::memory_order_relaxed)) : 0.0f;
            float g = sh.smoothed, pk = 0.0f;
            if (target == 0.0f && g < 1e-5f) { sh.smoothed = 0.0f; if (t.drums) t.drums->silence(); if (t.synth) t.synth->silence(); return; }
            for (int i = 0; i < n; ++i) madeL[i] = madeR[i] = 0.0f;
            if (t.drums) renderDrums(t, madeL, madeR, n, running);
            if (t.synth && t.instrument) renderInstrument(t, madeL, madeR, n, running);
            // An effect with latency gets its audio that much early, so what comes out is on time.
            const int64_t from = pos + fxLatency;
            if (running) for (const auto& r : t.regions)
            {
                const int64_t a = std::max<int64_t>(from, r.start), b = std::min<int64_t>(from + n, r.start + r.length);
                if (b <= a) continue;
                const float* cl = r.clip->left.data() + r.offset + (a - r.start);
                const float* cr = r.clip->right.data() + r.offset + (a - r.start);
                float* dl = madeL + (a - from); float* dr = madeR + (a - from);
                const int64_t at = a - r.start;       // where in the region this block starts
                if (at >= r.fadeIn && at + (b - a) <= r.length - r.fadeOut)
                    for (int64_t i = 0; i < b - a; ++i) { dl[i] += cl[i]; dr[i] += cr[i]; }
                else for (int64_t i = 0; i < b - a; ++i)      // inside a fade
                {
                    const int64_t p = at + i;
                    float g = 1.0f;
                    if (p < r.fadeIn) g = (float) p / (float) r.fadeIn;
                    if (r.length - p <= r.fadeOut) g = std::min(g, (float) (r.length - p) / (float) r.fadeOut);
                    dl[i] += cl[i] * g; dr[i] += cr[i] * g;
                }
            }
            if (live) for (int i = 0; i < n; ++i) { madeL[i] += monInL[offset + i]; madeR[i] += monInR[offset + i]; }
            // Nothing went in and nothing has come out for a while: its effects, console and tape can rest.
            const bool fed = loudest(madeL, madeR, n) > 0.0f;
            if (fed) sh.quietFor = 0;
            if (sh.quietFor >= rest()) { sh.smoothed = target; return; }
            int64_t fxAt = from;                       // each effect is told where its block sits in the song
            for (int f = 0; f < fxCount; ++f) { fxs[f]->locate(fxAt, running); fxs[f]->process(madeL, madeR, n); fxAt -= fxs[f]->latency(); }
            // Drive sits before the fader, so the fader does not change how hard the saturator is pushed.
            if (analogNow && sh.strip)
            {
                const float drive = sh.drive.load(std::memory_order_relaxed);
                if (drive > 0.001f) sh.strip->drive->process(madeL, madeR, n, drive, sr);
            }
            const float angle = (std::clamp(sh.pan.load(std::memory_order_relaxed), -1.0f, 1.0f) + 1.0f) * 0.25f * (float) M_PI;
            const float panLt = std::cos(angle) * (float) M_SQRT2, panRt = std::sin(angle) * (float) M_SQRT2;   // equal power, unity in the centre
            const float send = TrackShared::faderToGain(sh.send.load(std::memory_order_relaxed));
            float pl = sh.panL, pr = sh.panR;
            for (int i = 0; i < n; ++i)
            {
                g += 0.002f * (target - g);            // click-free fader, mute and solo
                pl += 0.002f * (panLt - pl); pr += 0.002f * (panRt - pr);
                const float l = madeL[i] * g * pl, r = madeR[i] * g * pr;
                madeL[i] = l; madeR[i] = r;
                pk = std::fmax(pk, std::fmax(std::fabs(l), std::fabs(r)));
            }
            sh.smoothed = g; sh.panL = pl; sh.panR = pr;
            raise(sh.peak, pk);
            sh.sounding = true; sh.sending = send > 0.0f;
            float* const sentL = madeR + kMaxBlock; float* const sentR = sentL + kMaxBlock;
            if (sh.sending) for (int i = 0; i < n; ++i) { sentL[i] = madeL[i] * send; sentR[i] = madeR[i] * send; }
            if (analogNow && sh.strip)                  // console channel in, tape, console channel out
            {
                ChannelStrip& st = *sh.strip;
                float* io[2] = { madeL, madeR };
                st.in->process(io, io, n);
                const float tape = sh.tape.load(std::memory_order_relaxed);
                if (tape > 0.001f)
                {
                    if (tape != st.tapeSet) { setTapeAmount(*st.tape, tape, false); st.tapeSet = tape; }
                    st.tape->process(io, io, n);
                }
                st.out->process(io, io, n);
            }
            if (!fed) sh.quietFor = loudest(madeL, madeR, n) > kNothing ? 0 : sh.quietFor + n;
    }

    // Starts the written notes that fall inside [pos, pos + n), takes what the keyboard sent, and adds every sounding voice.
    void renderInstrument(const TrackRT& t, float* left, float* right, int n, bool running) noexcept
    {
        InstrumentShared& d = *t.synth;
        if (t.player)            // a plugin: it is handed the notes as MIDI and adds its own sound
        {
            const int count = d.midiFor(t.notes, pos, n, running, midiEvents, kMidiEvents);
            t.player->play(midiEvents, count, left, right, n);
            return;
        }
        d.playNotes(*t.instrument, t.notes, t.arp, pos, n, running, current->samplesPerBeat, current->gridOffset);
        d.sound(*t.instrument, left, right, n, sr);
    }

    // Starts the hits that fall inside [pos, pos + n) and adds every sounding voice to the scratch buffers.
    void renderDrums(const TrackRT& t, float* left, float* right, int n, bool running) noexcept
    {
        DrumShared& d = *t.drums;
        const uint64_t kitId = t.kit ? t.kit->id : 0;
        if (d.kitId != kitId) { d.silence(); d.kitId = kitId; }      // the old kit's samples may be gone
        const int fadeLen = std::max(1, (int) (0.03 * sr));
        auto strike = [&](const HitRT& hit, int delay)
        {
            // Closing the hi-hat chokes an open one; a shaker, cabasa or tambourine stroke stops the one before.
            const int group = chokeGroupOf(hit.piece);
            const bool closesHat = hit.piece == HatClosed || hit.piece == HatHard || hit.piece == HatPedal;
            if (group > 0 || closesHat)
                for (auto& v : d.voices)
                    if (v.clip != nullptr && v.choke < 0 && chokeGroupOf(v.piece) == group && (group > 0 || v.piece == HatOpen))
                        { v.choke = delay; v.fade = fadeLen; }
            DrumShared::Voice* use = nullptr;
            for (auto& v : d.voices) if (v.clip == nullptr) { use = &v; break; }
            if (use == nullptr)                                    // all busy: take over the oldest
            {
                use = &d.voices[0];
                for (auto& v : d.voices) if ((int32_t) (v.born - use->born) < 0) use = &v;
            }
            use->clip = hit.clip; use->at = 0; use->delay = delay; use->choke = -1; use->fade = 0;
            use->gl = hit.gl; use->gr = hit.gr; use->piece = hit.piece; use->bus = hit.bus; use->born = d.counter++;
        };
        if (const uint32_t k = d.tapped.exchange(0, std::memory_order_relaxed); k != 0 && t.kit)
        {
            HitRT hit;
            if (soundOf(*t.kit, (int) (k >> 8) - 1, (float) (k & 255) / 255.0f, (int) (d.counter & 0xffff), hit)) strike(hit, 0);
        }
        if (running)
        {
            auto it = std::lower_bound(t.hits.begin(), t.hits.end(), pos, [](const HitRT& h, int64_t p) { return h.start < p; });
            for (; it != t.hits.end() && it->start < pos + n; ++it) strike(*it, (int) (it->start - pos));
        }
        float g0[kBuses], step[kBuses], pk[kBuses];
        const float k = 1.0f - std::pow(0.998f, (float) n);
        for (int b = 0; b < kBuses; ++b)
        {
            const float target = d.mute[b].load(std::memory_order_relaxed) ? 0.0f : TrackShared::faderToGain(d.gain[b].load(std::memory_order_relaxed));
            g0[b] = d.smoothed[b];
            d.smoothed[b] = g0[b] + k * (target - g0[b]);
            step[b] = (d.smoothed[b] - g0[b]) / (float) n;
            pk[b] = 0.0f;
        }
        for (auto& v : d.voices)
        {
            if (v.clip == nullptr) continue;
            const float* src = v.clip->left.data();
            const long len = v.clip->frames();
            const int b = v.bus;
            int i = std::min(v.delay, n);
            v.delay -= i;
            float peakV = 0.0f;
            for (; i < n; ++i)
            {
                if (v.at >= len) { v.clip = nullptr; break; }
                float a = 1.0f;
                if (v.choke > 0) --v.choke;
                else if (v.choke == 0)
                {
                    a = (float) v.fade / (float) fadeLen;
                    if (--v.fade <= 0) { v.clip = nullptr; break; }
                }
                const float x = src[v.at++] * (g0[b] + step[b] * (float) i) * a;
                left[i] += x * v.gl; right[i] += x * v.gr;
                peakV = std::fmax(peakV, std::fabs(x));
            }
            pk[b] = std::fmax(pk[b], peakV);
        }
        for (int b = 0; b < kBuses; ++b) raise(d.peak[b], pk[b]);
    }

    // Finds beats that start inside [pos, pos + n) and schedules the click (at most one per block segment).
    void startClicks(const Snapshot& s, int n, int offsetInBlock) noexcept
    {
        const int64_t firstBeat = (int64_t) std::ceil(((double) pos - s.gridOffset) / s.samplesPerBeat - 1e-9);
        const int64_t at = (int64_t) std::llround(s.gridOffset + (double) firstBeat * s.samplesPerBeat);
        if (at >= pos && at < pos + n && firstBeat != lastBeat)
        {
            lastBeat = firstBeat;
            clickHz = (((firstBeat % 4) + 4) % 4 == 0) ? 1760.0 : 880.0;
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
    const std::vector<NoteRT> noNotes {};
    const Arp noArp {};
    double sr = 48000.0, clickHz = 880.0;
    int64_t pos = 0, lastBeat = -1;
    long clickAge = -1;
    int clickDelay = 0;
    float master = 0.0f, loud = 1.0f;
    std::atomic<float> limited { 0.0f };
    float scratchL[kMaxBlock], scratchR[kMaxBlock];
    static constexpr int kMidiEvents = 1024;          // the most MIDI messages one block hands a plugin instrument
    Helpers* helpers = nullptr;
    int64_t spaceQuiet = 0;
    PluginInstrument::Event midiEvents[kMidiEvents];
    float busL[kMaxBlock], busR[kMaxBlock], cleanL[kMaxBlock], cleanR[kMaxBlock], sendL[kMaxBlock], sendR[kMaxBlock];
    std::unique_ptr<MasterStrip> masterStrip;
    bool analogNow = false, monitorNow = false;
    static constexpr size_t kMon = 1u << 16;
    std::vector<float> monL = std::vector<float>(kMon), monR = std::vector<float>(kMon);
    std::atomic<size_t> monWrite { 0 };
    size_t monRead = 0;
    float monInL[kMaxBlock], monInR[kMaxBlock];
    double monoL = 0.0, monoR = 0.0;
    int64_t countInLeft = 0, countInDone = 0;
    std::atomic<double> seekRequest { -1.0 }, uiSamplesPerBeat { 24000.0 };
    std::atomic<int> countInRequest { 0 };
    std::atomic<bool> recordArmed { false }, recordActive { false }, countingIn { false };
    std::atomic<int64_t> recordStartPos { -1 };
    std::atomic<float> inputPeak { 0.0f };
    static constexpr size_t kCapture = 1u << 20;      // about 21 seconds: the UI thread drains it 30 times a second
    std::vector<float> captureL = std::vector<float>(kCapture), captureR = std::vector<float>(kCapture);
    std::atomic<size_t> captureWrite { 0 }, captureRead { 0 };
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
