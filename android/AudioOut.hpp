// The tablet's speaker or headphones. On Android this is AAudio, asked for its shortest delay; anywhere else a stand-in
// that keeps time without making a sound, so the app can be opened and tested on a computer.
#pragma once
#include <atomic>
#include <functional>
#include <memory>

class AudioOut
{
public:
    static constexpr double kRate = 48000.0;                         // Android converts if the tablet runs at another rate
    using Render = std::function<void(float* interleaved, int frames)>;      // called on the audio thread
    explicit AudioOut(Render render);
    ~AudioOut();
    bool start();                 // false: no sound could be opened
    void stop();
    // Call now and then from the thread that calls start(): reopens after headphones are plugged in or out, and gives
    // the sound a little more room if it has been breaking up.
    void look();
    bool running() const;
    double delayMs() const { return delay; }                // from the app to the speaker; 0: not known yet
    int dropouts() const { return missed; }                 // times the sound ran dry since the app opened
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
    double delay = 0.0;
    int missed = 0;
};
