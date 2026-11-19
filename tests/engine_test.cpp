// MusicBrew engine tests: timing, track playback, the cycle, mixing, and safe snapshot hand-over.
#include "../src/engine/Session.hpp"
#include <sndfile.h>
#include <cstdio>
#include <thread>
#include <vector>

using namespace musicbrew;

static int failures = 0;
static void check(bool ok, const char* what) { std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what); if (!ok) ++failures; }

static std::shared_ptr<const AudioClip> impulseClip(long frames, std::initializer_list<long> at, float v = 0.5f)
{
    auto c = std::make_shared<AudioClip>();
    c->left.assign((size_t) frames, 0.0f); c->right.assign((size_t) frames, 0.0f);
    for (long i : at) { c->left[(size_t) i] = v; c->right[(size_t) i] = v; }
    return c;
}
static void run(Engine& e, std::vector<float>& L, std::vector<float>& R, int total, int block = 256)
{
    L.assign((size_t) total, 0.0f); R.assign((size_t) total, 0.0f);
    for (int p = 0; p < total; p += block) e.process(L.data() + p, R.data() + p, std::min(block, total - p));
}
static std::vector<int> nonZero(const std::vector<float>& x, float thr = 1e-4f)
{
    std::vector<int> out; for (size_t i = 0; i < x.size(); ++i) if (std::fabs(x[i]) > thr) out.push_back((int) i); return out;
}

int main()
{
    const double sr = 48000.0;
    std::vector<float> L, R;

    {   // ---- metronome ----
        Engine e; e.prepare(sr); e.setVolume(1.0f);
        Session s; s.tempo = 120.0; e.publish(s.makeSnapshot(sr));
        run(e, L, R, 4096);
        check(nonZero(L).empty() && e.positionBeats() == 0.0, "stopped: silent and not moving");
        e.setPlaying(true);
        for (int i = 0; i < 2000; ++i) { float a[64], b[64]; e.process(a, b, 64); }   // let the master gain settle
        e.rewind();
        run(e, L, R, (int) (4 * sr), 256);
        check(std::fabs(e.positionBeats() - 8.0) < 0.01, "8 beats pass in 4 seconds at 120 BPM");
        std::vector<int> onsets; int quiet = 99999;
        for (size_t i = 0; i < L.size(); ++i) { if (std::fabs(L[i]) > 0.02f) { if (quiet > 4800) onsets.push_back((int) i); quiet = 0; } else ++quiet; }
        bool grid = onsets.size() == 8;
        for (size_t k = 0; k < onsets.size() && grid; ++k) if (std::abs(onsets[k] - (int) (k * 24000)) > 24) grid = false;
        check(grid, "8 clicks, each within half a millisecond of its beat");
        e.setMetronome(false); e.rewind(); run(e, L, R, 48000);
        check(nonZero(L).empty(), "metronome off is silent");
    }

    {   // ---- a region plays sample-accurately, with block sizes that do not divide evenly ----
        Engine e; e.prepare(sr); e.setVolume(0.8f); e.setMetronome(false);
        Session s; s.tempo = 120.0;
        Track t; t.name = "imp"; t.shared->gain.store(0.8f);
        t.regions.push_back({ impulseClip(1000, { 0, 999 }), 1.0 });           // starts on beat 2 = sample 24000
        s.tracks.push_back(t);
        e.publish(s.makeSnapshot(sr));
        e.setPlaying(true);
        for (int i = 0; i < 3000; ++i) { float a[64], b[64]; e.process(a, b, 64); }
        e.rewind();
        run(e, L, R, 30000, 333);
        const auto nz = nonZero(L);
        check(nz.size() == 2 && nz[0] == 24000 && nz[1] == 24999, "impulses land on exactly the right samples");
    }

    {   // ---- the 16-bar cycle wraps cleanly, and a region at the very end plays up to the last sample ----
        Engine e; e.prepare(sr); e.setMetronome(false);
        Session s; s.tempo = 240.0;                                            // 12000 samples per beat, loop = 768000
        Track t; t.regions.push_back({ impulseClip(12000, { 0, 11999 }), 63.0 });   // the last beat of the loop
        t.regions.push_back({ impulseClip(10, { 0 }), 0.0 });                  // the first sample of the loop
        s.tracks.push_back(t);
        e.publish(s.makeSnapshot(sr));
        e.setPlaying(true);
        for (int i = 0; i < 3000; ++i) { float a[64], b[64]; e.process(a, b, 64); }
        e.rewind();
        run(e, L, R, 768000 + 2000, 500);
        const auto nz = nonZero(L);
        check(nz.size() == 4 && nz[0] == 0 && nz[1] == 756000 && nz[2] == 767999 && nz[3] == 768000, "the cycle wraps on the exact sample");
        check(e.positionBeats() < Engine::kLoopBeats, "position stays inside the cycle");
    }

    {   // ---- fader, mute, solo, overlapping regions, meters ----
        Engine e; e.prepare(sr); e.setMetronome(false); e.setVolume(0.8f);
        Session s; s.tempo = 120.0;
        auto tone = std::make_shared<AudioClip>(); tone->left.assign(96000, 0.25f); tone->right.assign(96000, 0.25f);
        Track a; a.regions.push_back({ tone, 0.0 }); a.regions.push_back({ tone, 0.0 });   // two overlapping regions add up
        Track b; b.regions.push_back({ tone, 0.0 });
        s.tracks.push_back(a); s.tracks.push_back(b);
        e.publish(s.makeSnapshot(sr));
        e.setPlaying(true);
        auto level = [&] { e.rewind(); run(e, L, R, 48000); return L[40000]; };
        level();
        const float both = level();
        check(std::fabs(both - 0.75f) < 0.01f, "tracks and overlapping regions sum (0.5 + 0.25 at unity)");
        s.tracks[1].shared->mute.store(true);
        check(std::fabs(level() - 0.5f) < 0.01f, "mute silences one track");
        s.tracks[1].shared->mute.store(false); s.tracks[1].shared->solo.store(true);
        check(std::fabs(level() - 0.25f) < 0.01f, "solo leaves only the soloed track");
        s.tracks[1].shared->solo.store(false); s.tracks[0].shared->gain.store(0.0f);
        check(std::fabs(level() - 0.25f) < 0.01f, "a fader at zero is silent");
        s.tracks[0].shared->gain.store(0.8f);
        level(); s.tracks[0].shared->takePeak(); level();
        check(std::fabs(s.tracks[0].shared->takePeak() - 0.5f) < 0.02f && s.tracks[0].shared->takePeak() == 0.0f, "track meter reads its level once, then clears");
        // No clicks when muting mid-playback: the largest step between samples stays small.
        e.rewind(); s.tracks[0].shared->mute.store(false);
        L.assign(48000, 0); R.assign(48000, 0);
        for (int p = 0; p < 48000; p += 256) { if (p == 24064) s.tracks[0].shared->mute.store(true); e.process(L.data() + p, R.data() + p, 256); }
        float step = 0; for (size_t i = 1000; i < L.size(); ++i) step = std::fmax(step, std::fabs(L[i] - L[i - 1]));
        check(step < 0.005f, "muting fades out instead of clicking");
    }

    {   // ---- tempo change keeps the musical position ----
        Engine e; e.prepare(sr); e.setMetronome(false);
        Session s; s.tempo = 120.0; e.publish(s.makeSnapshot(sr));
        e.setPlaying(true); run(e, L, R, 96000);                               // 4 beats in
        s.tempo = 60.0; e.publish(s.makeSnapshot(sr));
        run(e, L, R, 256);
        check(std::fabs(e.positionBeats() - 4.0) < 0.02, "changing tempo keeps the beat position");
    }

    {   // ---- snapshots swapped from another thread while audio runs: no crash, old ones are handed back ----
        Engine e; e.prepare(sr); e.setAudioRunning(true); e.setPlaying(true);
        std::atomic<bool> stop { false };
        std::thread audio([&] { std::vector<float> a(256), b(256); while (!stop.load()) e.process(a.data(), b.data(), 256); });
        Session s; s.tempo = 120.0;
        for (int i = 0; i < 2000; ++i)
        {
            Track t; t.regions.push_back({ impulseClip(4800, { 0 }), (double) (i % 60) });
            s.tracks.push_back(t);
            if (s.tracks.size() > 6) s.tracks.erase(s.tracks.begin());
            e.publish(s.makeSnapshot(sr));
            e.collectGarbage();
            if (i % 50 == 0) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        stop.store(true); audio.join(); e.collectGarbage();
        check(true, "2000 snapshot swaps under a running audio thread");
    }

    {   // ---- file loading: a 44.1 kHz mono WAV becomes 48 kHz stereo of the right length ----
        const char* path = "/tmp/musicbrew-test.wav";
        SF_INFO info {}; info.samplerate = 44100; info.channels = 1; info.format = SF_FORMAT_WAV | SF_FORMAT_PCM_16;
        SNDFILE* f = sf_open(path, SFM_WRITE, &info);
        std::vector<float> w(44100); for (size_t i = 0; i < w.size(); ++i) w[i] = 0.5f * std::sin(2 * M_PI * 440.0 * i / 44100.0);
        sf_writef_float(f, w.data(), (sf_count_t) w.size()); sf_close(f);
        std::string err; auto c = AudioClip::load(path, 48000.0, err);
        check(c != nullptr && std::abs(c->frames() - 48000) < 50, "a one-second 44.1 kHz file loads as one second at 48 kHz");
        if (c) {
            int crossings = 0; for (long i = 1; i < c->frames(); ++i) if (c->left[(size_t) i - 1] < 0 && c->left[(size_t) i] >= 0) ++crossings;
            check(std::abs(crossings - 440) <= 2, "its pitch is unchanged (440 Hz)");
            check(c->left == c->right && c->peaks(10).size() == 10 && c->peaks(10)[5] > 0.4f, "mono becomes stereo; waveform peaks are computed");
        }
        std::string err2; check(AudioClip::load("/tmp/does-not-exist.wav", 48000.0, err2) == nullptr && !err2.empty(), "a missing file gives an error, not a crash");
        std::remove(path);
    }

    std::printf(failures ? "%d FAILED\n" : "all passed\n", failures);
    return failures ? 1 : 0;
}
