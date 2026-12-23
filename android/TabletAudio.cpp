#include "TabletAudio.hpp"
#include "AudioIn.hpp"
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

void TabletAudio::look() { if (looking) looking(); }
AudioOut* TabletAudio::out() { return theOut.load(); }
int TabletAudio::busy() { return (int) (100.0f * load.load() + 0.5f); }
uint32_t TabletAudio::blocks() { return times.load(); }
void TabletAudio::setExtra(Extra play, void* who) { extra = nullptr; extraOf = who; extra = play; }

namespace musicbrew
{

struct PipeWireOutput::Impl
{
    Engine& engine;
    std::atomic<int>& frames;
    float l[1024], r[1024], mix[2048];
    std::atomic<int64_t> began { -1 };           // the output's number for the first sample of the song that a take covers
    std::atomic<uint32_t> take { 0 };            // goes up with every take
    bool wasTaking = false;                      // audio thread
    uint32_t measuredTake = 0;
    std::vector<double> measured;                // UI thread: how late the take arrives, asked several times
    AudioOut out { [this](float* io, int n) { render(io, n); } };
    AudioIn in { [this](const float* l, const float* r, int n, int64_t first) { engine.captureInput(l, r, n, first); } };
    Impl(Engine& e, std::atomic<int>& f) : engine(e), frames(f) {}

    void render(float* io, int total) noexcept
    {
        const AudioThread calm;
        const auto from = std::chrono::steady_clock::now();
        for (int at = 0; at < total; at += 1024)
        {
            const int n = std::min(1024, total - at);
            engine.process(l, r, n);
            const bool taking = engine.isRecording();
            if (taking && !wasTaking)
            {
                const int64_t since = (int64_t) std::llround(engine.positionBeats() * engine.samplesPerBeat()) - engine.recordStart();
                began.store(out.written() + at + n - since); take.fetch_add(1);
            }
            wasTaking = taking;
            float* to = io + 2 * at;
            for (int i = 0; i < n; ++i) { to[2 * i] = l[i]; to[2 * i + 1] = r[i]; }
            if (const auto play = extra.load()) { play(extraOf.load(), mix, n); for (int i = 0; i < 2 * n; ++i) to[i] += mix[i]; }
        }
        frames.store(total, std::memory_order_relaxed);
        times.fetch_add(1, std::memory_order_relaxed);
        const float took = (float) (std::chrono::duration<double>(std::chrono::steady_clock::now() - from).count() * AudioOut::kRate / std::max(1, total));
        const float was = load.load(std::memory_order_relaxed);
        load.store(took > was ? 0.8f * was + 0.2f * took : was + 0.002f * (took - was), std::memory_order_relaxed);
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
        compare();
    }
};

PipeWireOutput::PipeWireOutput(Engine& e) : engine(e) {}
PipeWireOutput::~PipeWireOutput() { stop(); theOut = nullptr; looking = nullptr; delete impl; }

bool PipeWireOutput::start(int, int)
{
    if (!impl) impl = new Impl(engine, lastFrames);
    impl->out.stop();
    rate = (int) AudioOut::kRate;
    engine.prepare(rate);
    theOut = &impl->out;
    looking = [this] { if (isRunning.load()) impl->look(inputOn); };
    if (impl->out.start()) err.clear(); else err = "Android gave MusicBrew no sound output";      // look() keeps trying
    isRunning.store(true);
    engine.setAudioRunning(true);
    return true;
}
void PipeWireOutput::stop()
{
    if (!impl) return;
    stopInput();
    impl->out.stop();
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
double PipeWireOutput::outputLatency() const { return impl ? std::clamp(impl->out.delayMs() / 1000.0, 0.0, 0.25) : 0.0; }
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
