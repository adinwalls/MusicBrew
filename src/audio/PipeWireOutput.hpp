// MusicBrew - stereo output through PipeWire.
#pragma once

#include "../engine/Engine.hpp"
#include <atomic>
#include <string>
#include <utility>
#include <vector>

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
    // The inputs the system offers (microphones, interfaces): {name PipeWire knows it by, name to show}.
    std::vector<std::pair<std::string, std::string>> inputs() const;
    // Which one to record from; an empty name is the system's default. Takes effect the next time the input opens.
    void setInputTarget(const std::string& nodeName) { target = nodeName; }
    const std::string& inputTarget() const { return target; }
    // How late a recording arrives compared with what was heard while playing along: the output's
    // delay plus the input's, as PipeWire reports them. In seconds; 0 if unknown.
    double roundTripLatency() const;
    double outputLatency() const;        // seconds from the engine making a sound to it being heard

    double heardBeats() const;           // the song's position at what is sent out now, for the playhead (a tablet makes the song a little ahead)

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
    int rate = 48000, asked = 256;
    std::atomic<bool> isRunning { false }, inputOn { false };
    std::atomic<int> lastFrames { 0 }, lateCallbacks { 0 }, streamState { 0 };
    std::string err, target;
    friend struct Impl;
};

} // namespace musicbrew
