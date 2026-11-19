// MusicBrew - stereo output through PipeWire (pw_stream on a pw_thread_loop).
#include "PipeWireOutput.hpp"

#include <pipewire/pipewire.h>
#include <spa/param/audio/format-utils.h>
#include <algorithm>
#include <ctime>
#include <vector>

namespace musicbrew
{

struct PipeWireOutput::Impl
{
    PipeWireOutput* owner = nullptr;
    pw_thread_loop* loop = nullptr;
    pw_stream* stream = nullptr;
    spa_hook listener {};
    std::vector<float> left, right;          // sized once in start(); never resized on the audio thread
    double lastCallback = 0.0, lastDuration = 0.0;
    int settled = 0;   // callbacks since the stream (re)started; the first few are not judged

    static double now()
    {
        timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts);
        return (double) ts.tv_sec + (double) ts.tv_nsec * 1e-9;
    }

    static void onProcess(void* data)
    {
        auto* self = static_cast<Impl*>(data);
        pw_buffer* b = pw_stream_dequeue_buffer(self->stream);
        if (b == nullptr) return;
        spa_buffer* buf = b->buffer;
        auto* dst = static_cast<float*>(buf->datas[0].data);
        if (dst == nullptr) { pw_stream_queue_buffer(self->stream, b); return; }

        const uint32_t stride = sizeof(float) * 2;
        uint32_t frames = buf->datas[0].maxsize / stride;
        if (b->requested > 0) frames = std::min<uint32_t>(frames, (uint32_t) b->requested);
        frames = std::min<uint32_t>(frames, (uint32_t) self->left.size());

        // A callback that arrives much later than the last block lasted means the audio dropped out.
        const double t = now();
        if (++self->settled > 20 && self->lastCallback > 0.0 && t - self->lastCallback > self->lastDuration * 2.0 + 0.002)
            self->owner->lateCallbacks.fetch_add(1, std::memory_order_relaxed);
        self->lastCallback = t;
        self->lastDuration = (double) frames / (double) self->owner->rate;
        self->owner->lastFrames.store((int) frames, std::memory_order_relaxed);

        self->owner->engine.process(self->left.data(), self->right.data(), (int) frames);
        for (uint32_t i = 0; i < frames; ++i) { dst[2 * i] = self->left[i]; dst[2 * i + 1] = self->right[i]; }

        buf->datas[0].chunk->offset = 0;
        buf->datas[0].chunk->stride = (int32_t) stride;
        buf->datas[0].chunk->size = frames * stride;
        pw_stream_queue_buffer(self->stream, b);
    }

    static void onStateChanged(void* data, pw_stream_state, pw_stream_state state, const char*)
    {
        auto* self = static_cast<Impl*>(data);
        self->owner->streamState.store((int) state, std::memory_order_relaxed);
        if (state != PW_STREAM_STATE_STREAMING) { self->lastCallback = 0.0; self->settled = 0; }   // pauses are not dropouts
    }
};

PipeWireOutput::PipeWireOutput(Engine& e) : engine(e) {}
PipeWireOutput::~PipeWireOutput() { stop(); }

bool PipeWireOutput::start(int sampleRate, int bufferFrames)
{
    stop();
    rate = sampleRate;
    engine.prepare(sampleRate);
    pw_init(nullptr, nullptr);

    impl = new Impl;
    impl->owner = this;
    impl->left.assign(8192, 0.0f);
    impl->right.assign(8192, 0.0f);
    impl->loop = pw_thread_loop_new("musicbrew-audio", nullptr);
    if (impl->loop == nullptr) { err = "Could not create the PipeWire loop."; stop(); return false; }

    const std::string latency = std::to_string(bufferFrames) + "/" + std::to_string(sampleRate);
    pw_properties* props = pw_properties_new(PW_KEY_MEDIA_TYPE, "Audio", PW_KEY_MEDIA_CATEGORY, "Playback",
                                             PW_KEY_MEDIA_ROLE, "Production", PW_KEY_APP_NAME, "MusicBrew",
                                             PW_KEY_NODE_NAME, "MusicBrew", PW_KEY_NODE_LATENCY, latency.c_str(), nullptr);
    static const pw_stream_events kStreamEvents = [] {
        pw_stream_events e {};
        e.version = PW_VERSION_STREAM_EVENTS;
        e.state_changed = Impl::onStateChanged;
        e.process = Impl::onProcess;
        return e;
    }();
    impl->stream = pw_stream_new_simple(pw_thread_loop_get_loop(impl->loop), "MusicBrew", props, &kStreamEvents, impl);
    if (impl->stream == nullptr) { err = "Could not create the PipeWire stream."; stop(); return false; }

    uint8_t buffer[1024];
    spa_pod_builder builder = SPA_POD_BUILDER_INIT(buffer, sizeof(buffer));
    spa_audio_info_raw info {};
    info.format = SPA_AUDIO_FORMAT_F32;
    info.channels = 2;
    info.rate = (uint32_t) sampleRate;
    info.position[0] = SPA_AUDIO_CHANNEL_FL;
    info.position[1] = SPA_AUDIO_CHANNEL_FR;
    const spa_pod* params[1] = { spa_format_audio_raw_build(&builder, SPA_PARAM_EnumFormat, &info) };

    const auto flags = (pw_stream_flags) (PW_STREAM_FLAG_AUTOCONNECT | PW_STREAM_FLAG_MAP_BUFFERS | PW_STREAM_FLAG_RT_PROCESS);
    if (pw_stream_connect(impl->stream, PW_DIRECTION_OUTPUT, PW_ID_ANY, flags, params, 1) < 0)
    { err = "Could not connect to PipeWire. Is it running?"; stop(); return false; }
    if (pw_thread_loop_start(impl->loop) < 0) { err = "Could not start the PipeWire loop."; stop(); return false; }
    isRunning.store(true);
    engine.setAudioRunning(true);
    err.clear();
    return true;
}

void PipeWireOutput::stop()
{
    if (impl == nullptr) return;
    if (impl->loop != nullptr) pw_thread_loop_stop(impl->loop);
    engine.setAudioRunning(false);
    if (impl->stream != nullptr) pw_stream_destroy(impl->stream);
    if (impl->loop != nullptr) pw_thread_loop_destroy(impl->loop);
    delete impl;
    impl = nullptr;
    isRunning.store(false);
    streamState.store(0);
}

std::string PipeWireOutput::state() const
{
    if (!isRunning.load()) return err.empty() ? "stopped" : "error";
    return pw_stream_state_as_string((pw_stream_state) streamState.load());
}

} // namespace musicbrew
