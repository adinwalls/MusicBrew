// The tablet's microphone, or an interface plugged into it. On Android this is AAudio; anywhere else a stand-in that
// hears what AudioOut plays, a little later, as a microphone next to the speaker would. Tests line takes up with that.
#pragma once
#include <cstdint>
#include <functional>
#include <memory>

class AudioIn
{
public:
    // Called on the capture thread. `first` numbers the first of these samples, counted from when the input opened.
    using Take = std::function<void(const float* l, const float* r, int frames, int64_t first)>;
    explicit AudioIn(Take take);
    ~AudioIn();
    bool start();                                       // false: no input could be opened (or Android does not allow it)
    void stop();
    bool running() const;
    bool lost() const;                                  // it was unplugged: stop() it
    bool caughtAt(int64_t frame, double& seconds) const;     // when that sample was in the air, on the same clock as AudioOut::heardAt
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
