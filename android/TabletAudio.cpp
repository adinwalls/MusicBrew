#include "TabletAudio.hpp"
#include "../src/audio/MidiInput.hpp"
#include "../src/audio/PipeWireOutput.hpp"
#include "AudioThread.hpp"
#include <algorithm>
#include <chrono>

static std::atomic<AudioOut*> theOut { nullptr };
static std::atomic<TabletAudio::Extra> extra { nullptr };
static std::atomic<void*> extraOf { nullptr };
static std::atomic<float> load { 0.0f };
static std::atomic<uint32_t> times { 0 };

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
    AudioOut out { [this](float* io, int n) { render(io, n); } };
    Impl(Engine& e, std::atomic<int>& f) : engine(e), frames(f) {}

    void render(float* io, int total) noexcept
    {
        const AudioThread calm;
        const auto began = std::chrono::steady_clock::now();
        for (int at = 0; at < total; at += 1024)
        {
            const int n = std::min(1024, total - at);
            engine.process(l, r, n);
            float* to = io + 2 * at;
            for (int i = 0; i < n; ++i) { to[2 * i] = l[i]; to[2 * i + 1] = r[i]; }
            if (const auto play = extra.load()) { play(extraOf.load(), mix, n); for (int i = 0; i < 2 * n; ++i) to[i] += mix[i]; }
        }
        frames.store(total, std::memory_order_relaxed);
        times.fetch_add(1, std::memory_order_relaxed);
        const float took = (float) (std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count() * AudioOut::kRate / std::max(1, total));
        const float was = load.load(std::memory_order_relaxed);
        load.store(took > was ? 0.8f * was + 0.2f * took : was + 0.002f * (took - was), std::memory_order_relaxed);
    }
};

PipeWireOutput::PipeWireOutput(Engine& e) : engine(e) {}
PipeWireOutput::~PipeWireOutput() { stop(); theOut = nullptr; delete impl; }

bool PipeWireOutput::start(int, int)
{
    if (!impl) impl = new Impl(engine, lastFrames);
    impl->out.stop();
    rate = (int) AudioOut::kRate;
    engine.prepare(rate);
    theOut = &impl->out;
    if (impl->out.start()) err.clear(); else err = "Android gave MusicBrew no sound output";      // look() keeps trying
    isRunning.store(true);
    engine.setAudioRunning(true);
    return true;
}
void PipeWireOutput::stop()
{
    if (!impl) return;
    impl->out.stop();
    engine.setAudioRunning(false);
    isRunning.store(false);
}
bool PipeWireOutput::startInput() { return false; }          // recording comes later
void PipeWireOutput::stopInput() {}
double PipeWireOutput::outputLatency() const { return impl ? std::clamp(impl->out.delayMs() / 1000.0, 0.0, 0.25) : 0.0; }
double PipeWireOutput::roundTripLatency() const { return outputLatency(); }
std::string PipeWireOutput::state() const { return impl && impl->out.running() ? "playing" : "no sound"; }
std::vector<std::pair<std::string, std::string>> PipeWireOutput::inputs() const { return {}; }

// MIDI keyboards plugged into the tablet come later.
bool MidiInput::start(Handler) { return false; }
void MidiInput::stop() {}
std::vector<std::string> MidiInput::keyboards() const { return {}; }

} // namespace musicbrew
