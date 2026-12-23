#include "TabletAudio.hpp"
#include "AudioIn.hpp"
#include "Crew.hpp"
#include "Microphone.hpp"
#include "../src/audio/MidiInput.hpp"
#include "../src/audio/PipeWireOutput.hpp"
#include "AudioThread.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <vector>

static std::atomic<AudioOut*> theOut { nullptr };
static std::atomic<TabletAudio::Extra> extra { nullptr };
static std::atomic<void*> extraOf { nullptr };
static std::atomic<float> load { 0.0f };
static std::atomic<uint32_t> times { 0 };
static std::function<void()> looking;
static std::atomic<bool> keysInSong { false };
static std::atomic<int> gaps { 0 };

void TabletAudio::look() { if (looking) looking(); }
AudioOut* TabletAudio::out() { return theOut.load(); }
int TabletAudio::busy() { return (int) (100.0f * load.load() + 0.5f); }
void TabletAudio::setKeysInSong(bool on) { keysInSong = on; }
int TabletAudio::dropouts() { return gaps.load(); }
uint32_t TabletAudio::blocks() { return times.load(); }
void TabletAudio::setExtra(Extra play, void* who) { extra = nullptr; extraOf = who; extra = play; }

namespace musicbrew
{

// The song is made a little ahead of time by a thread of its own, with the crew to help, and Android's sound thread only
// picks it up. A moment that takes long then eats into what is ready instead of being heard as a crackle. The instrument on
// the screen is not in this: it is made at the last moment, as before, so the keys answer at once.
struct PipeWireOutput::Impl
{
    static constexpr int64_t kRing = 1 << 15, kStep = 64;       // samples; the song's position is kept for every step
    Engine& engine;
    std::atomic<int>& frames;
    std::atomic<int>& late;                              // every gap that was heard, whoever caused it
    std::atomic<int> ranOut { 0 };
    std::atomic<float> kept { 0.0f };                    // samples that were ready, on the whole, while the song played
    std::vector<float> ringL = std::vector<float>(kRing), ringR = std::vector<float>(kRing);
    std::vector<std::atomic<double>> beatsAt = std::vector<std::atomic<double>>(kRing / kStep);
    std::atomic<int64_t> made { 0 }, used { 0 };         // samples put in and taken out since the start
    std::atomic<int64_t> takeFrom { -1 };                // the one a take begins with
    std::atomic<double> heard { 0.0 };                   // beats: the song's position at what goes out now
    std::atomic<int> reserve { 0 };                      // samples added to what is kept ready, after running out
    std::atomic<bool> going { false };
    Signal wanted;
    std::thread maker;
    std::unique_ptr<Crew> crew;
    float mix[2048];
    float making = 0.0f, playing = 0.0f;                 // how busy the maker and Android's thread are (each its own thread's)
    std::atomic<float> makerLoad { 0.0f };
    std::atomic<int64_t> began { -1 };           // the output's number for the first sample of the song that a take covers
    std::atomic<uint32_t> take { 0 };            // goes up with every take
    uint32_t measuredTake = 0;
    std::vector<double> measured;                // UI thread: how late the take arrives, asked several times
    AudioOut out { [this](float* io, int n) { render(io, n); } };
    AudioIn in { [this](const float* l, const float* r, int n, int64_t first) { engine.captureInput(l, r, n, first); } };
    Impl(Engine& e, std::atomic<int>& f, std::atomic<int>& d) : engine(e), frames(f), late(d)
    {
        crew = std::make_unique<Crew>(std::clamp((int) std::thread::hardware_concurrency() - 2, 1, 3));
        engine.setHelpers(crew.get());
    }
    ~Impl() { halt(); engine.setHelpers(nullptr); }

    // How much to keep ready. Little while the song has to answer to fingers or the microphone, and while it stands still
    // (so that it starts at once).
    int64_t ahead() const noexcept
    {
        const int more = reserve.load(std::memory_order_relaxed);
        if (keysInSong.load(std::memory_order_relaxed) || engine.monitorOn.load(std::memory_order_relaxed)) return 512 + std::min(more, 1536);
        if (!engine.isPlaying()) return 1024 + std::min(more, 1024);
        return (engine.isRecordArmed() ? 2400 : 4800) + more;
    }

    void begin()
    {
        halt();
        made = 0; used = 0; takeFrom = -1; making = 0.0f; reserve = 0;
        going = true;
        maker = std::thread([this] { hurry(); const AudioThread calm; make(); });
    }
    void halt() { going = false; wanted.give(); if (maker.joinable()) maker.join(); }

    void make() noexcept
    {
        float l[512], r[512];
        bool wasTaking = false;
        while (going)
        {
            const int64_t at = made.load(std::memory_order_relaxed), ready = at - used.load(std::memory_order_acquire), most = ahead();
            if (ready >= most) { wanted.takeWithin(20); continue; }
            const int n = most - ready >= 512 && most > 2400 ? 512 : 128;       // larger pieces are cheaper to make
            const auto from = std::chrono::steady_clock::now();
            const double before = engine.positionBeats();
            engine.process(l, r, n);
            const double after = engine.positionBeats(), perBeat = engine.samplesPerBeat();
            const bool taking = engine.isRecording();
            if (taking && !wasTaking) takeFrom.store(at + n - ((int64_t) std::llround(after * perBeat) - engine.recordStart()));
            wasTaking = taking;
            for (int i = 0; i < n; ++i) { ringL[(size_t) ((at + i) % kRing)] = l[i]; ringR[(size_t) ((at + i) % kRing)] = r[i]; }
            const bool on = after > before && after - before < 2.0 * n / perBeat;
            for (int64_t i = 0; i < n; i += kStep) beatsAt[(size_t) ((at + i) % kRing / kStep)].store(on ? std::max(0.0, after - (double) (n - i) / perBeat) : after, std::memory_order_relaxed);
            made.store(at + n, std::memory_order_release);
            const float took = (float) (std::chrono::duration<double>(std::chrono::steady_clock::now() - from).count() * AudioOut::kRate / n);
            making += (took > making ? 0.05f : 0.005f) * (took - making);
            makerLoad.store(making, std::memory_order_relaxed);
        }
    }

    // Android's thread.
    void render(float* io, int total) noexcept
    {
        const AudioThread calm;
        const auto from = std::chrono::steady_clock::now();
        const int64_t at = used.load(std::memory_order_relaxed), ready = made.load(std::memory_order_acquire) - at;
        const int n = (int) std::min<int64_t>(ready, total);
        if (const int64_t t = takeFrom.load(); t >= 0 && t < at + n) { began.store(out.written() + (t - at)); take.fetch_add(1); takeFrom.store(-1); }
        for (int i = 0; i < n; ++i) { io[2 * i] = ringL[(size_t) ((at + i) % kRing)]; io[2 * i + 1] = ringR[(size_t) ((at + i) % kRing)]; }
        for (int i = 2 * n; i < 2 * total; ++i) io[i] = 0.0f;
        if (n > 0) heard.store(beatsAt[(size_t) (at % kRing / kStep)].load(std::memory_order_relaxed), std::memory_order_relaxed);
        used.store(at + n, std::memory_order_release);
        if (engine.isPlaying()) { const float k = kept.load(std::memory_order_relaxed); kept.store(k + 0.05f * ((float) ready - k), std::memory_order_relaxed); }
        wanted.give();
        if (n < total && at > 0)                  // nothing was ready: keep more from now on
        {
            ranOut.fetch_add(1, std::memory_order_relaxed);
            reserve.store(std::min(reserve.load(std::memory_order_relaxed) + 1200, 9600), std::memory_order_relaxed);
        }
        if (const auto play = extra.load())
            for (int k = 0; k < total; k += 1024)
            {
                const int c = std::min(1024, total - k);
                play(extraOf.load(), mix, c);
                for (int i = 0; i < 2 * c; ++i) io[2 * k + i] += mix[i];
            }
        frames.store(total, std::memory_order_relaxed);
        times.fetch_add(1, std::memory_order_relaxed);
        const float took = (float) (std::chrono::duration<double>(std::chrono::steady_clock::now() - from).count() * AudioOut::kRate / std::max(1, total));
        playing = took > playing ? 0.8f * playing + 0.2f * took : playing + 0.002f * (took - playing);
        load.store(std::max(playing, makerLoad.load(std::memory_order_relaxed)), std::memory_order_relaxed);
    }

    // A take is late by the time the song needs to be heard and the time the sound needs to come in. Both streams say when
    // a sample was, or will be, in the air; so the first sample of the song and the first of the take can be compared exactly.
    void compare()
    {
        if (measuredTake != take.load()) { measuredTake = take.load(); measured.clear(); }
        const int64_t o = began.load(), i = engine.captureFirst.load();
        double heard = 0.0, caught = 0.0;
        if (!engine.isRecording() || measured.size() >= 10 || o < 0 || i < 0 || !out.heardAt(o, heard) || !in.caughtAt(i, caught)) return;
        if (const double late = heard - caught; late > 0.0 && late < 1.0) measured.push_back(late);
    }
    void look(std::atomic<bool>& inputOn)
    {
        // Something was unplugged. What was recorded up to here is kept: stopping the song ends the take.
        if ((in.lost() || out.lost()) && engine.isRecordArmed()) { engine.setPlaying(false); return; }
        if (in.lost()) { in.stop(); inputOn.store(in.start()); }
        out.look();
        late.store(ranOut.load() + out.dropouts()); gaps.store(late.load());
        compare();
    }
};

PipeWireOutput::PipeWireOutput(Engine& e) : engine(e) {}
PipeWireOutput::~PipeWireOutput() { stop(); theOut = nullptr; looking = nullptr; delete impl; }

bool PipeWireOutput::start(int, int)
{
    if (!impl) impl = new Impl(engine, lastFrames, lateCallbacks);
    impl->out.stop();
    impl->halt();
    rate = (int) AudioOut::kRate;
    engine.prepare(rate);
    theOut = &impl->out;
    looking = [this] { if (isRunning.load()) impl->look(inputOn); };
    engine.setAudioRunning(true);
    impl->begin();
    if (impl->out.start()) err.clear(); else err = "Android gave MusicBrew no sound output";      // look() keeps trying
    isRunning.store(true);
    return true;
}
void PipeWireOutput::stop()
{
    if (!impl) return;
    stopInput();
    impl->out.stop();
    impl->halt();
    engine.setAudioRunning(false);
    isRunning.store(false);
}
bool PipeWireOutput::startInput()
{
    if (!impl || !Microphone::allowed()) return false;
    inputOn.store(impl->in.start());
    return inputOn.load();
}
void PipeWireOutput::stopInput() { if (impl) impl->in.stop(); inputOn.store(false); }
double PipeWireOutput::outputLatency() const { return impl ? std::clamp(impl->out.delayMs() / 1000.0 + (double) impl->kept.load() / AudioOut::kRate, 0.0, 0.5) : 0.0; }
double PipeWireOutput::heardBeats() const { return impl && isRunning.load() && impl->used.load() > 0 ? impl->heard.load() : engine.positionBeats(); }
double PipeWireOutput::roundTripLatency() const 
{
    if (!impl) return 0.0;
    impl->compare();
    auto m = impl->measured;
    if (m.empty() || impl->measuredTake != impl->take.load()) return outputLatency() + 0.02;      // Android would not say: a usual figure
    std::nth_element(m.begin(), m.begin() + (long) (m.size() / 2), m.end());
    return m[m.size() / 2];
}
std::string PipeWireOutput::state() const { return impl && impl->out.running() ? "playing" : "no sound"; }
std::vector<std::pair<std::string, std::string>> PipeWireOutput::inputs() const { return {}; }

// MIDI keyboards plugged into the tablet come later.
bool MidiInput::start(Handler) { return false; }
void MidiInput::stop() {}
std::vector<std::string> MidiInput::keyboards() const { return {}; }

} // namespace musicbrew
