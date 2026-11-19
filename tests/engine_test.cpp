// MusicBrew engine test: the transport keeps time and the click lands on the beat.
#include "../src/engine/Engine.hpp"
#include <cstdio>
#include <vector>

int main()
{
    using musicbrew::Engine;
    int failures = 0;
    auto check = [&](bool ok, const char* what) { std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what); if (!ok) ++failures; };

    const double sr = 48000.0; const int block = 256, total = (int) (4 * sr);
    Engine e; e.prepare(sr); e.setTempo(120.0); e.setVolume(1.0f);
    std::vector<float> L((size_t) total), R((size_t) total);

    // Stopped: silence and no movement.
    for (int p = 0; p < 4096; p += block) e.process(L.data() + p, R.data() + p, block);
    bool silent = true; for (int i = 0; i < 4096; ++i) if (L[(size_t) i] != 0.0f) silent = false;
    check(silent, "stopped transport is silent");
    check(e.positionBeats() == 0.0, "stopped transport does not move");

    // Playing: 4 seconds at 120 BPM is 8 beats; clicks start every 24000 samples.
    e.setPlaying(true);
    for (int p = 0; p < total; p += block) e.process(L.data() + p, R.data() + p, block);
    check(std::fabs(e.positionBeats() - 8.0) < 0.01, "8 beats pass in 4 seconds at 120 BPM");
    std::vector<int> onsets; int quiet = 99999;
    for (int i = 0; i < total; ++i)
    {
        if (std::fabs(L[(size_t) i]) > 0.02f) { if (quiet > 4800) onsets.push_back(i); quiet = 0; } else ++quiet;
    }
    check(onsets.size() == 8, "8 clicks in 4 seconds");
    bool onGrid = onsets.size() == 8;
    for (size_t k = 0; k < onsets.size() && onGrid; ++k) if (std::abs(onsets[k] - (int) (k * 24000)) > 24) onGrid = false;
    check(onGrid, "each click starts within half a millisecond of its beat");
    float peak = 0; for (float v : L) peak = std::fmax(peak, std::fabs(v));
    check(peak > 0.2f && peak <= 1.0f, "click level is sensible and never clips");
    check(e.takePeak(0) > 0.0f && e.takePeak(0) == 0.0f, "meter peak reads once and clears");

    // The position cycles after 16 bars.
    e.rewind(); e.setTempo(240.0);
    std::vector<float> tmp((size_t) block), tmp2((size_t) block);
    for (int p = 0; p < (int) (17.0 * sr); p += block) e.process(tmp.data(), tmp2.data(), block);
    check(e.positionBeats() < Engine::kLoopBeats && e.positionBeats() >= 0.0, "position wraps at the end of the 16-bar cycle");

    std::printf(failures ? "%d FAILED\n" : "all passed\n", failures);
    return failures ? 1 : 0;
}
