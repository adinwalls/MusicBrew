#include "AudioIn.hpp"
#include "AudioOut.hpp"
#include <cstdlib>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <thread>

#if defined(__ANDROID__)
#include <aaudio/AAudio.h>
#include <time.h>

struct AudioIn::Impl
{
    Take take;
    AAudioStream* stream = nullptr;
    std::atomic<bool> gone { false };
    int channels = 1;

    static aaudio_data_callback_result_t data(AAudioStream* s, void* me, void* from, int32_t frames)
    {
        auto& i = *static_cast<Impl*>(me);
        const float* x = static_cast<const float*>(from);
        const int64_t first = AAudioStream_getFramesRead(s) - frames;      // the count already includes this block
        float l[512], r[512];
        for (int at = 0; at < frames; at += 512)
        {
            const int n = std::min(512, frames - at), c = i.channels, other = c > 1 ? 1 : 0;
            for (int k = 0; k < n; ++k) { l[k] = x[(at + k) * c]; r[k] = x[(at + k) * c + other]; }
            i.take(l, r, n, first + at);
        }
        return AAUDIO_CALLBACK_RESULT_CONTINUE;
    }
    static void error(AAudioStream*, void* me, aaudio_result_t) { static_cast<Impl*>(me)->gone = true; }

    bool open(aaudio_sharing_mode_t sharing)
    {
        AAudioStreamBuilder* b = nullptr;
        if (AAudio_createStreamBuilder(&b) != AAUDIO_OK) return false;
        AAudioStreamBuilder_setDirection(b, AAUDIO_DIRECTION_INPUT);
        AAudioStreamBuilder_setPerformanceMode(b, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
        AAudioStreamBuilder_setSharingMode(b, sharing);
        AAudioStreamBuilder_setFormat(b, AAUDIO_FORMAT_PCM_FLOAT);
        AAudioStreamBuilder_setSampleRate(b, (int32_t) AudioOut::kRate);
        // The one kind of input every Android device must leave alone: no noise removal and no automatic level.
        AAudioStreamBuilder_setInputPreset(b, AAUDIO_INPUT_PRESET_VOICE_RECOGNITION);
        AAudioStreamBuilder_setDataCallback(b, data, this);
        AAudioStreamBuilder_setErrorCallback(b, error, this);
        const auto ok = AAudioStreamBuilder_openStream(b, &stream);
        AAudioStreamBuilder_delete(b);
        if (ok != AAUDIO_OK) { stream = nullptr; return false; }
        channels = std::max(1, (int) AAudioStream_getChannelCount(stream));
        if (AAudioStream_requestStart(stream) != AAUDIO_OK) { close(); return false; }
        return true;
    }
    void close()
    {
        if (!stream) return;
        AAudioStream_requestStop(stream);
        AAudioStream_close(stream);
        stream = nullptr;
    }
};

bool AudioIn::start()
{
    if (impl->stream && !impl->gone) return true;
    impl->close();
    impl->gone = false;
    return impl->open(AAUDIO_SHARING_MODE_EXCLUSIVE) || impl->open(AAUDIO_SHARING_MODE_SHARED);
}
void AudioIn::stop() { impl->close(); }
bool AudioIn::running() const { return impl->stream != nullptr && !impl->gone; }
bool AudioIn::lost() const { return impl->stream != nullptr && impl->gone; }
bool AudioIn::caughtAt(int64_t frame, double& seconds) const
{
    int64_t at = 0, when = 0;
    if (!running() || AAudioStream_getTimestamp(impl->stream, CLOCK_MONOTONIC, &at, &when) != AAUDIO_OK) return false;
    seconds = (double) when * 1e-9 + (double) (frame - at) / AudioOut::kRate;
    return true;
}

#else

struct AudioIn::Impl
{
    Take take;
    std::atomic<bool> on { false };
    std::thread thread;
    double began = 0.0;
};
bool AudioIn::start()
{
    if (impl->on.exchange(true)) return true;
    impl->began = AudioOut::clock();
    impl->thread = std::thread([this] {
        float x[96];
        const char* u = std::getenv("MB_TEST_UNSEEN_MS");         // a delay that the device does not own up to
        const double unseen = u ? std::atof(u) * 0.001 : 0.0;
        for (int64_t frame = 0; impl->on; frame += 96)
        {
            const double caught = impl->began + (double) frame / AudioOut::kRate;
            std::this_thread::sleep_for(std::chrono::duration<double>(std::max(0.0, caught + 0.012 - AudioOut::clock())));      // 12 ms from the air to here
            for (int i = 0; i < 96; ++i) x[i] = AudioOut::inTheAir(caught - unseen + i / AudioOut::kRate);
            impl->take(x, x, 96, frame);
        }
    });
    return true;
}
void AudioIn::stop() { impl->on = false; if (impl->thread.joinable()) impl->thread.join(); }
bool AudioIn::running() const { return impl->on; }
bool AudioIn::lost() const { return false; }
bool AudioIn::caughtAt(int64_t frame, double& seconds) const { seconds = impl->began + (double) frame / AudioOut::kRate; return running(); }

#endif

AudioIn::AudioIn(Take take) : impl(std::make_unique<Impl>()) { impl->take = std::move(take); }
AudioIn::~AudioIn() { stop(); }
