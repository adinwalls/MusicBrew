// MusicBrew - stereo output through PipeWire.
#pragma once

#include "../engine/Engine.hpp"
#include <atomic>
#include <string>

namespace musicbrew
{

class PipeWireOutput
{
public:
    explicit PipeWireOutput(Engine& engine);
    ~PipeWireOutput();

    // Starts the stream. Returns false (with error()) if PipeWire is not available.
    bool start(int sampleRate = 48000, int bufferFrames = 256);
    void stop();

    // The input (microphone or interface), opened only while it is needed so the system does not show
    // MusicBrew as listening the rest of the time. Its samples go to Engine::captureInput().
    bool startInput();
    void stopInput();
    bool inputRunning() const { return inputOn.load(); }
    // How late a recording arrives compared with what was heard while playing along: the output's
    // delay plus the input's, as PipeWire reports them. In seconds; 0 if unknown.
    double roundTripLatency() const;

    bool running() const { return isRunning.load(); }
    int sampleRate() const { return rate; }
    int bufferFrames() const { return lastFrames.load(); }   // what PipeWire actually asks for
    int dropouts() const { return lateCallbacks.load(); }     // callbacks that arrived late
    std::string state() const;                                 // "streaming", "connecting", ...
    const std::string& error() const { return err; }

private:
    struct Impl;
    Impl* impl = nullptr;
    Engine& engine;
    int rate = 48000;
    std::atomic<bool> isRunning { false }, inputOn { false };
    std::atomic<int> lastFrames { 0 }, lateCallbacks { 0 }, streamState { 0 };
    std::string err;
    friend struct Impl;
};

} // namespace musicbrew
