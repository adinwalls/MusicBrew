// MusicBrew - notes from MIDI keyboards, through the ALSA sequencer.
// Every keyboard plugged in is listened to, including ones plugged in later: there is nothing to set up.
#pragma once

#include <atomic>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace musicbrew
{

class MidiInput
{
public:
    // Called on the MIDI thread: (note 0..127, velocity 0..127; 0 lets the key go).
    // Note 255 is the sustain pedal: velocity 1 down, 0 up.
    using Handler = std::function<void(int note, int velocity)>;

    ~MidiInput() { stop(); }
    bool start(Handler onNote);                 // false: this computer has no MIDI system to open
    void stop();
    bool running() const { return thread.joinable(); }
    std::vector<std::string> keyboards() const; // the names of the keyboards being listened to
#if defined(MB_TABLET)
    int changes() const;                        // goes up whenever a keyboard comes or goes
#else
    int changes() const { return changed.load(); }
#endif

private:
    void run();
    void connectAll();
    void* seq = nullptr;       // snd_seq_t
    int port = -1;
    Handler handler;
    std::thread thread;
    std::atomic<bool> quit { false };
    std::atomic<int> changed { 0 };
    mutable std::mutex lock;
    std::vector<std::string> names;
};

} // namespace musicbrew
