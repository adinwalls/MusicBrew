#include "AudioOut.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <thread>
#include <vector>

#if defined(__ANDROID__)
#include <aaudio/AAudio.h>
#include <time.h>

struct AudioOut::Impl
{
    Render render;
    AAudioStream* stream = nullptr;
    std::atomic<bool> lost { false };       // the device went away (headphones, Bluetooth)
    bool wanted = false;
    int burst = 0, seen = 0, before = 0;

    static aaudio_data_callback_result_t data(AAudioStream*, void* me, void* out, int32_t frames)
    {
        static_cast<Impl*>(me)->render(static_cast<float*>(out), frames);
        return AAUDIO_CALLBACK_RESULT_CONTINUE;
    }
    // A stream may not be closed from its own callback, so this only leaves a note for look().
    static void error(AAudioStream*, void* me, aaudio_result_t) { static_cast<Impl*>(me)->lost = true; }

    bool open()
    {
        AAudioStreamBuilder* b = nullptr;
        if (AAudio_createStreamBuilder(&b) != AAUDIO_OK) return false;
        AAudioStreamBuilder_setPerformanceMode(b, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
        AAudioStreamBuilder_setSharingMode(b, AAUDIO_SHARING_MODE_EXCLUSIVE);        // Android shares it if that is not to be had
        AAudioStreamBuilder_setFormat(b, AAUDIO_FORMAT_PCM_FLOAT);
        AAudioStreamBuilder_setChannelCount(b, 2);
        AAudioStreamBuilder_setSampleRate(b, (int32_t) kRate);
        AAudioStreamBuilder_setUsage(b, AAUDIO_USAGE_MEDIA);
        AAudioStreamBuilder_setContentType(b, AAUDIO_CONTENT_TYPE_MUSIC);
        AAudioStreamBuilder_setDataCallback(b, data, this);
        AAudioStreamBuilder_setErrorCallback(b, error, this);
        const auto ok = AAudioStreamBuilder_openStream(b, &stream);
        AAudioStreamBuilder_delete(b);
        if (ok != AAUDIO_OK) { stream = nullptr; return false; }
        burst = std::max(1, (int) AAudioStream_getFramesPerBurst(stream));
        AAudioStream_setBufferSizeInFrames(stream, burst * 2);
        seen = 0;
        if (AAudioStream_requestStart(stream) != AAUDIO_OK) { close(); return false; }
        return true;
    }
    void close()
    {
        if (!stream) return;
        before += seen; seen = 0;
        AAudioStream_requestStop(stream);
        AAudioStream_close(stream);           // waits for the callback to be done
        stream = nullptr;
    }
};

bool AudioOut::start()
{
    impl->wanted = true;
    if (impl->stream) return true;
    impl->lost = false;
    return impl->open();
}
void AudioOut::stop() { impl->wanted = false; impl->close(); delay = 0.0; }
bool AudioOut::running() const { return impl->stream != nullptr && !impl->lost; }

int64_t AudioOut::written() const { return impl->stream ? AAudioStream_getFramesWritten(impl->stream) : 0; }
bool AudioOut::lost() const { return impl->lost; }
bool AudioOut::heardAt(int64_t frame, double& seconds) const
{
    int64_t at = 0, when = 0;
    if (!running() || AAudioStream_getTimestamp(impl->stream, CLOCK_MONOTONIC, &at, &when) != AAUDIO_OK) return false;
    seconds = (double) when * 1e-9 + (double) (frame - at) / kRate;
    return true;
}

void AudioOut::look()
{
    if (!impl->wanted) return;
    if (impl->lost.exchange(false)) impl->close();
    if (!impl->stream) { delay = 0.0; if (!impl->open()) return; }
    const int dry = std::max(0, (int) AAudioStream_getXRunCount(impl->stream));
    if (dry > impl->seen)
    {
        impl->seen = dry;
        const int size = AAudioStream_getBufferSizeInFrames(impl->stream), most = AAudioStream_getBufferCapacityInFrames(impl->stream);
        AAudioStream_setBufferSizeInFrames(impl->stream, std::min({ size + impl->burst, most, (int) (0.06 * kRate) }));
    }
    missed = impl->before + impl->seen;
    // How long until what is written now is heard: the frame coming out of the speaker, against the frame going in.
    int64_t frame = 0, when = 0; timespec t {};
    if (AAudioStream_getTimestamp(impl->stream, CLOCK_MONOTONIC, &frame, &when) == AAUDIO_OK)
    {
        const int64_t in = AAudioStream_getFramesWritten(impl->stream);
        clock_gettime(CLOCK_MONOTONIC, &t);
        const double now = (double) t.tv_sec * 1e3 + (double) t.tv_nsec * 1e-6;
        const double d = (double) (in - frame) * 1000.0 / kRate - (now - (double) when * 1e-6);
        if (d > 0.0 && d < 1000.0) delay = delay > 0.0 ? 0.7 * delay + 0.3 * d : d;
    }
}

#else

struct AudioOut::Impl
{
    Render render;
    std::atomic<bool> on { false };
    std::thread thread;
    double began = 0.0;
    std::atomic<int64_t> count { 0 };
};
static constexpr double kToSpeaker = 0.030;
static constexpr int kAir = 1 << 18;
static std::vector<std::atomic<float>> air(kAir);
static std::atomic<double> airFrom { 0.0 };
static std::atomic<int64_t> airTo { 0 };
double AudioOut::clock() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
float AudioOut::inTheAir(double seconds)
{
    const int64_t f = (int64_t) std::llround((seconds - airFrom - kToSpeaker) * kRate), to = airTo;
    return f >= 0 && f < to && f > to - kAir ? air[(size_t) (f % kAir)].load() : 0.0f;
}
int64_t AudioOut::written() const { return impl->count; }
bool AudioOut::lost() const { return false; }
bool AudioOut::heardAt(int64_t frame, double& seconds) const { seconds = impl->began + (double) frame / kRate + kToSpeaker; return running(); }
bool AudioOut::start()
{
    if (impl->on.exchange(true)) return true;
    impl->began = clock(); impl->count = 0; airTo = 0; airFrom = impl->began;
    impl->thread = std::thread([this] {
        std::vector<float> buffer(2 * 240);
        auto next = std::chrono::steady_clock::now();
        while (impl->on) { impl->render(buffer.data(), 240); for (int i = 0; i < 240; ++i) air[(size_t) ((impl->count + i) % kAir)] = buffer[(size_t) (2 * i)]; airTo = impl->count += 240; next += std::chrono::milliseconds(5); std::this_thread::sleep_until(next); }
    });
    return true;
}
void AudioOut::stop() { impl->on = false; if (impl->thread.joinable()) impl->thread.join(); }
bool AudioOut::running() const { return impl->on; }
void AudioOut::look() {}

#endif

AudioOut::AudioOut(Render render) : impl(std::make_unique<Impl>()) { impl->render = std::move(render); }
AudioOut::~AudioOut() { stop(); }
