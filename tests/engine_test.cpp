// MusicBrew engine tests: timing, track playback, the cycle, mixing, and safe snapshot hand-over.
#include "../src/engine/Session.hpp"
#include "../src/engine/Drummer.hpp"
#include "../src/engine/VoxInsert.hpp"
#include "../src/engine/Tempo.hpp"
#include "../src/engine/TrackEffects.hpp"
#include "../src/engine/Align.hpp"
#include "../src/engine/Amp.hpp"
#include "../src/engine/Guess.hpp"
#include "../src/engine/MidiFile.hpp"
#include <fstream>
#include <sndfile.h>
#include <cstdio>
#include <map>
#include <set>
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

    {   // ---- automation: a control follows its line ----
        Engine e; e.prepare(sr); e.setVolume(0.8f); e.setMetronome(false);
        Session s; s.tempo = 120.0;                                            // 24000 samples per beat
        Track t; t.name = "steady"; t.shared->gain.store(0.8f);
        auto c = std::make_shared<AudioClip>();
        c->left.assign(8 * 24000, 0.5f); c->right.assign(8 * 24000, 0.5f);     // a steady level for 8 beats
        t.regions.push_back({ c, 0.0 });
        AutoLane vol; vol.id = "volume"; vol.chain = AutoRT::kVolume;
        vol.points = { { 2.0, 0.8f }, { 4.0, 0.0f }, { 6.0, 0.4f } };          // full until beat 2, down to silence at 4, half the fader's travel at 6
        AutoLane pan; pan.id = "pan"; pan.chain = AutoRT::kPan; pan.points = { { 6.0, 0.5f }, { 7.0, 1.0f } };   // centre, then hard right by beat 7
        AutoLane none; none.id = "space"; none.chain = AutoRT::kSend;          // a line with no points does nothing
        t.automation = { vol, pan, none };
        s.tracks.push_back(t);
        e.publish(s.makeSnapshot(sr));
        e.setPlaying(true);
        for (int i = 0; i < 3000; ++i) { float a[64], b[64]; e.process(a, b, 64); }
        e.rewind();
        run(e, L, R, 8 * 24000, 256);
        auto level = [&](const std::vector<float>& x, double beat) { double sum = 0.0; const size_t at = (size_t) (beat * 24000); for (size_t i = at; i < at + 480; ++i) sum += std::fabs(x[i]); return sum / 480.0; };
        const double full = level(L, 1.5);
        std::printf("   level at beat 1.5: %.3f, 3: %.3f, 4.2: %.4f, 5.9: %.3f; at 7.5 left %.4f right %.3f\n", full, level(L, 3.0), level(L, 4.2), level(L, 5.9), level(L, 7.5), level(R, 7.5));
        check(full > 0.1, "before the first point the track plays at the first point's level");
        check(level(L, 3.0) < 0.5 * full && level(L, 3.0) > 0.02 * full, "halfway down the slope it is quieter but not silent");
        check(level(L, 4.2) < 0.02 * full, "at the bottom of the line it is silent");
        check(level(L, 5.9) > 0.05 * full && level(L, 5.9) < 0.3 * full, "and it comes back up to the next point (half the fader's travel is 18 dB down)");
        check(level(L, 7.5) < 0.05 * level(R, 7.5), "the pan line takes it to the right");
        check(std::fabs(t.shared->gain.load() - 0.4f) < 0.01f && t.shared->send.load() == 0.0f, "the fader itself ends where the line ends; a line with no points leaves its control alone");
        s.tempo = 60.0;                                                         // points are in beats: at half the tempo they come twice as late
        e.publish(s.makeSnapshot(sr)); e.rewind();
        run(e, L, R, 8 * 24000, 256);
        check(level(L, 3.5) > 0.9 * full && level(L, 7.9) < 0.02 * full, "the line follows the tempo (1.75 s in is now before the slope; just under 4 s is its bottom)");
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
        check(e.positionBeats() < Engine::kMinBeats, "position stays inside the cycle");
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

    {   // ---- drum sampler ----
        // A tiny kit made in memory: every sample is a constant level so the output says which one played.
        auto flat = [](long frames, float v) { auto c = std::make_shared<AudioClip>(); c->left.assign((size_t) frames, v); return std::shared_ptr<const AudioClip>(c); };
        auto kit = std::make_shared<DrumKit>(); kit->id = 9001;
        kit->pieces[Kick].layers = { { flat(100, 0.1f), flat(100, 0.11f) }, { flat(100, 0.2f) } };   // soft layer has two round robins
        kit->pieces[Snare].layers = { { flat(100, 0.3f) } }; kit->pieces[Snare].pan = 1.0f;          // hard right
        kit->pieces[HatOpen].layers = { { flat(48000, 0.25f) } };
        kit->pieces[HatClosed].layers = { { flat(10, 0.05f) } };
        auto pattern = [](std::initializer_list<DrumHit> hits, double beats = 16.0) { auto p = std::make_shared<DrumPattern>(); p->hits = hits; p->lengthBeats = beats; return std::shared_ptr<const DrumPattern>(p); };
        auto drumTrack = [&](std::shared_ptr<const DrumPattern> p, double length = 64.0) {
            Track t; t.kind = "drums"; t.kit = kit; t.drums = std::make_shared<DrumShared>(); t.drumRegions.push_back({ p, 0.0, length }); return t; };
        auto play = [&](Session& s, int total, std::vector<float>& L, std::vector<float>& R, bool warm = true) {
            Engine e; e.prepare(sr); e.setMetronome(false); e.setVolume(0.8f); e.publish(s.makeSnapshot(sr));
            if (warm) { std::vector<float> a, b; run(e, a, b, 48000); }      // let the faders settle while stopped
            e.setPlaying(true); run(e, L, R, total); };
        std::vector<float> L, R;

        {   // kick: soft, soft, hard on beats 1, 2, 3
            Session s; s.tempo = 120.0;
            s.tracks.push_back(drumTrack(pattern({ { 0.0, Kick, 0.5f }, { 1.0, Kick, 0.5f }, { 2.0, Kick, 1.0f } })));
            play(s, 72000, L, R);
            auto nz = nonZero(L);
            check(nz.size() == 300 && nz[0] == 0 && nz[100] == 24000 && nz[200] == 48000, "drum hits start on exactly the right samples");
            check(std::fabs(L[50] - 0.1f) < 0.002f && std::fabs(L[24050] - 0.11f) < 0.002f, "repeated hits step through the round robins");
            check(std::fabs(L[48050] - 0.2f) < 0.003f, "a hard hit plays the hard layer at full level");
            check(std::fabs(L[50] - R[50]) < 1e-6f, "a centred piece is equal left and right, at unity");
            s.tempo = 60.0; play(s, 72000, L, R);
            check(nonZero(L).size() == 200 && nonZero(L)[100] == 48000, "drum patterns follow the tempo");
        }
        {   // panning and the kit mixer
            Session s; s.tempo = 120.0;
            s.tracks.push_back(drumTrack(pattern({ { 0.0, Snare, 1.0f }, { 1.0, Kick, 1.0f } })));
            play(s, 48000, L, R);
            check(std::fabs(L[50]) < 1e-5f && std::fabs(R[50] - 0.3f * (float) M_SQRT2) < 0.005f, "a piece panned right plays on the right only");
            s.tracks[0].drums->mute[BusSnare].store(true);
            play(s, 48000, L, R);
            check(std::fabs(R[50]) < 1e-4f && std::fabs(L[24050] - 0.2f) < 0.003f, "muting the snare channel leaves the kick");
            s.tracks[0].drums->mute[BusSnare].store(false); s.tracks[0].drums->gain[BusKick].store(0.4f);
            play(s, 48000, L, R);
            check(std::fabs(L[24050] - 0.2f * 0.125f) < 0.002f, "a kit channel fader changes just that channel");
            check(s.tracks[0].drums->takePeak(BusSnare) > 0.25f, "kit channels have meters");
        }
        {   // hi-hat choke, and tails ringing on after stop
            Session s; s.tempo = 120.0;
            s.tracks.push_back(drumTrack(pattern({ { 0.0, HatOpen, 1.0f }, { 0.25, HatClosed, 1.0f } })));
            play(s, 24000, L, R);
            const float before = std::fabs(L[5990]), after = std::fabs(L[6000 + 1440 + 20]);
            float step = 0.0f; for (int i = 5990; i < 7500; ++i) step = std::fmax(step, std::fabs(L[(size_t) i] - L[(size_t) i - 1]));
            check(before > 0.2f && after < 1e-5f && step < 0.06f, "closing the hi-hat fades the open one out in 30 ms");

            Session t; t.tempo = 120.0;
            t.tracks.push_back(drumTrack(pattern({ { 0.0, HatOpen, 1.0f } })));
            Engine e; e.prepare(sr); e.setMetronome(false); e.publish(t.makeSnapshot(sr));
            std::vector<float> a, b; run(e, a, b, 48000);
            e.setPlaying(true); run(e, L, R, 4800); e.setPlaying(false);
            const double stoppedAt = e.positionBeats();
            run(e, L, R, 24000);
            check(std::fabs(L[12000]) > 0.2f && e.positionBeats() == stoppedAt, "after stop, a ringing drum finishes its tail while the song stands still");
            run(e, L, R, 48000);
            check(std::fabs(L[40000]) < 1e-6f, "and then it is silent");
        }
        {   // more hits than voices, and kits swapped under a running audio thread
            Session s; s.tempo = 120.0;
            auto many = std::make_shared<DrumPattern>(); many->lengthBeats = 4.0;
            for (int i = 0; i < 200; ++i) many->hits.push_back({ i * 0.001, HatOpen, 1.0f });
            s.tracks.push_back(drumTrack(many));
            play(s, 48000, L, R);
            bool finite = true; for (float v : L) finite = finite && std::isfinite(v);
            check(finite, "200 hits at once do not break anything (the oldest voices are reused)");

            Engine e; e.prepare(sr); e.setAudioRunning(true); e.setPlaying(true);
            std::atomic<bool> stop { false };
            std::thread audio([&] { std::vector<float> a(256), b(256); while (!stop.load()) e.process(a.data(), b.data(), 256); });
            auto shared = std::make_shared<DrumShared>();
            for (int i = 0; i < 500; ++i)
            {
                auto k = std::make_shared<DrumKit>(); k->id = 10000 + (uint64_t) i;
                k->pieces[Kick].layers = { { flat(20000, 0.1f) } };
                Session x; x.tempo = 240.0;
                Track t; t.kit = k; t.drums = shared; t.drumRegions.push_back({ pattern({ { 0.0, Kick, 1.0f }, { 0.01, Kick, 1.0f }, { 0.02, Kick, 1.0f } }, 0.05), 0.0, 64.0 });
                x.tracks.push_back(t);
                e.publish(x.makeSnapshot(sr)); e.collectGarbage();
                if (i % 10 == 0) std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            stop.store(true); audio.join(); e.collectGarbage();
            check(true, "500 kit changes under a running audio thread");
        }
        {   // the real kit and the demo pattern from the repository
            std::string err;
            auto real = DrumKit::load(std::vector<std::string> { MB_SOURCE_DIR "/resources/kits/big-rusty", MB_SOURCE_DIR "/resources/kits/percussion" }, sr, err);
            auto pat = DrumPattern::load(MB_SOURCE_DIR "/resources/demo/rock_groove.txt", err);
            check(real != nullptr && pat != nullptr, "Big Rusty Drums and the demo groove load");
            if (real && pat)
            {
                int pieces = 0; for (const auto& p : real->pieces) pieces += p.layers.empty() ? 0 : 1;
                check(pieces == kPieces && real->name == "Big Rusty Drums", "the kit has all 20 pieces (15 drums, 5 percussion)");
                check(real->pieces[ShakerDown].lead > 0.04f && real->pieces[Tambourine].linearVelocity && !real->pieces[Snare].linearVelocity, "percussion strokes carry their run-up and play with linear velocity");
                check(pat->hits.size() > 80 && pat->lengthBeats == 32.0 && pat->tempo == 125.0, "the groove has its hits, length and tempo");
                Session s; s.tempo = pat->tempo;
                Track t; t.kit = real; t.drums = std::make_shared<DrumShared>(); t.drumRegions.push_back({ pat, 0.0, 64.0 });
                s.tracks.push_back(t);
                play(s, (int) (32 * 60.0 / 125.0 * sr), L, R);
                float pk = 0.0f; double sum = 0.0; bool finite = true;
                for (size_t i = 0; i < L.size(); ++i) { finite = finite && std::isfinite(L[i]) && std::isfinite(R[i]); pk = std::fmax(pk, std::fmax(std::fabs(L[i]), std::fabs(R[i]))); sum += (double) L[i] * L[i]; }
                std::printf("      8 bars of the demo groove: peak %.3f, rms %.4f, kit %.1f s of samples\n", pk, std::sqrt(sum / (double) L.size()), (double) real->totalFrames / sr);
                check(finite && pk > 0.2f && pk < 1.0f, "8 bars render at a healthy level without clipping");
            }
            std::string err2;
            check(DrumKit::load("/tmp/no-such-kit", sr, err2) == nullptr && DrumPattern::load("/tmp/no-such-pattern.txt", err2) == nullptr, "a missing kit or pattern gives an error, not a crash");
        }
    }

    {   // ---- the Drummer: Adin's groove library, graded live ----
        std::string err;
        auto lib = DrummerLibrary::load(MB_SOURCE_DIR "/resources/drummer/rock.txt", err);
        check(lib != nullptr, "the Drummer's rock library loads");
        if (lib)
        {
            bool fills = true; for (const auto& d : lib->drummers) fills = fills && !d.fill.empty();
            check(lib->drummers.size() == 8 && lib->grooves.size() == 218 && fills, "8 drummers, 218 kept grooves, every drummer has a fill");
            check(lib->moods.size() == 21 && lib->moods.front() == "Steady on", "21 moods, most used first");
            int inMood = 0; for (size_t d = 0; d < lib->drummers.size(); ++d) inMood += (int) lib->groovesOf((int) d, "Jazzy swing").size();
            check(inMood == 12, "the mood filter works across drummers (12 Jazzy swing grooves)");
            const int g = lib->groovesOf(0, {}).front();
            auto count = [&](double loud, double cx) { return lib->perform(g, loud, cx)->hits.size(); };
            check(count(0.5, 0.0) < count(0.5, 0.5) && count(0.5, 0.5) < count(0.5, 1.0), "more complexity, more hits");
            auto meanVel = [&](double loud) { auto p = lib->perform(g, loud, 0.5); double s = 0; for (auto& h : p->hits) s += h.velocity; return s / (double) p->hits.size(); };
            check(meanVel(0.1) < meanVel(0.5) && meanVel(0.5) < meanVel(0.9), "more loudness, harder hits");
            auto has = [](const std::shared_ptr<DrumPattern>& p, int piece, double from, double to) { for (auto& h : p->hits) if (h.piece == piece && h.beat >= from && h.beat < to) return true; return false; };
            auto loud = lib->perform(g, 0.9, 0.2), soft = lib->perform(g, 0.3, 0.2);
            check(has(loud, Crash, 0, 0.01) && has(loud, Crash, 32, 32.01) && !has(soft, Crash, 0, 0.01), "loud: a crash on bar 1 and after the fill at bar 9");
            auto toms = [&](const std::shared_ptr<DrumPattern>& p, double from, double to) { return has(p, TomHi, from, to) || has(p, TomMid, from, to) || has(p, TomLo, from, to); };
            int dex = 0; for (size_t i = 0; i < lib->drummers.size(); ++i) if (lib->drummers[i].name == "Dex") dex = (int) i;
            const int dg = lib->groovesOf(dex, "Steady on").front();
            using Style = DrummerLibrary::Style;
            auto fillsAt = [&](double f) { Style st; st.fills = f; return lib->perform(dg, 0.5, 0.5, 16, false, st); };
            auto simple = fillsAt(0.0), half = fillsAt(0.4), busy = fillsAt(0.7), often = fillsAt(0.9);
            check(!toms(simple, 0, 64) && toms(half, 30, 32) && !toms(half, 28, 30) && toms(busy, 28, 30) && toms(busy, 60, 64), "the Fills knob: none, the last two beats, the whole bar, at bars 8 and 16");
            check(!toms(busy, 12, 16) && toms(often, 12, 16) && toms(often, 44, 48), "turned right up, a fill every 4 bars");
            auto normal = lib->perform(dg, 0.5, 0.5, 16, false, {});
            Style halfT; halfT.time = -1; Style dbl; dbl.time = 1;
            auto halfTime = lib->perform(dg, 0.5, 0.5, 16, false, halfT), doubleTime = lib->perform(dg, 0.5, 0.5, 16, false, dbl);
            auto snareBeats = [](const std::shared_ptr<DrumPattern>& p, double to) { std::vector<double> o; for (auto& h : p->hits) if ((h.piece == Snare || h.piece == Rimshot) && h.velocity > 0.45 && h.beat < to) o.push_back(h.beat); return o; };
            const auto ns = snareBeats(normal, 4), hs = snareBeats(halfTime, 8), ds = snareBeats(doubleTime, 2);
            check(!ns.empty() && hs.size() == ns.size() && ds.size() == ns.size() && std::fabs(hs[0] - 2 * ns[0]) < 1e-6 && std::fabs(ds[0] - ns[0] / 2) < 1e-6, "half time stretches the groove to twice the length, double time halves it");
            check(halfTime->hits.size() < normal->hits.size() * 0.6 && doubleTime->hits.size() > normal->hits.size() * 1.6 && halfTime->lengthBeats == 64 && doubleTime->lengthBeats == 64, "both still fill the 16-bar cycle");
            check(toms(halfTime, 56, 64) && toms(doubleTime, 30, 32) && toms(doubleTime, 62, 64), "fills still land at the end of bars 8 and 16");
            {   // kit pieces per section: one section with the whole kit, the next without snare and cymbals
                auto full = lib->perform(dg, 0.9, 0.6);
                auto partial = lib->perform(dg, 0.9, 0.6);
                keepBuses(*partial, (uint8_t) ~((1u << BusSnare) | (1u << BusCymbals)));
                bool none = true; for (auto& h : partial->hits) none = none && busOf(h.piece) != BusSnare && busOf(h.piece) != BusCymbals;
                int kicks = 0, kicksLeft = 0; for (auto& h : full->hits) kicks += h.piece == Kick; for (auto& h : partial->hits) kicksLeft += h.piece == Kick;
                check(none && kicks > 0 && kicks == kicksLeft && partial->hits.size() < full->hits.size(), "a section can leave out the snare and cymbals and keep the rest");
            }
            Style sw; sw.swing = 1.0;
            const double ownSwing = std::clamp(lib->swingOf(dg), 0.45, 0.70);
            auto swingAnds = [&](const std::shared_ptr<DrumPattern>& p) { double s = 0; int n = 0; for (auto& h : p->hits) { const double f = h.beat - std::floor(h.beat); if ((h.piece == HatClosed || h.piece == HatHard || h.piece == Ride) && f > 0.4 && f < 0.85) { s += f; ++n; } } return n ? s / n : 0.0; };
            auto swungP = lib->perform(dg, 0.5, 0.5, 16, false, sw);
            check(normal->hits.size() == swungP->hits.size() && swingAnds(swungP) > swingAnds(normal) + 0.08 && swingAnds(swungP) < 0.75, "the Swing knob moves the 'and' late towards a shuffle, same hits");
            auto onBeats = [](const std::shared_ptr<DrumPattern>& p) { std::multiset<std::pair<double, int>> o; for (auto& h : p->hits) if (h.beat - std::floor(h.beat) < 1e-9) o.insert({ h.beat, h.piece }); return o; };
            const bool downbeats = onBeats(normal) == onBeats(swungP);
            check(downbeats && ownSwing > 0, "beats themselves stay put");
            check(simple->lengthBeats == 64.0 && simple->tempo == lib->grooves[(size_t) dg].bpm, "a performance covers the 16-bar cycle and knows its tempo");
            bool sorted = true; for (size_t i = 1; i < busy->hits.size(); ++i) sorted = sorted && busy->hits[i - 1].beat <= busy->hits[i].beat;
            check(sorted, "hits come out in time order");
            // ---- the drummer's own shaken percussion ----
            auto percOf = [](const std::shared_ptr<DrumPattern>& p) { std::vector<DrumHit> o; for (auto& h : p->hits) if (busOf(h.piece) == BusPercussion) o.push_back(h); return o; };
            check(percOf(lib->perform(dg, 0.5, 0.5)).empty(), "no percussion unless it is switched on");
            std::map<std::string, int> kinds; for (const auto& d : lib->drummers) ++kinds[d.percussion];
            check(kinds["shaker"] == 3 && kinds["tambourine"] == 3 && kinds["cabasa"] == 2, "every drummer brings a shaker, tambourine or cabasa");
            int maya = 0, rio = 0; for (size_t i = 0; i < lib->drummers.size(); ++i) { if (lib->drummers[i].name == "Maya") maya = (int) i; if (lib->drummers[i].name == "Rio") rio = (int) i; }
            int straight = -1; for (int gg : lib->groovesOf(maya, {})) if (lib->swingOf(gg) < 0.55) { straight = gg; break; }
            auto eighths = percOf(lib->perform(straight, 0.5, 0.2, 16, true)), sixteenths = percOf(lib->perform(straight, 0.5, 0.8, 16, true));
            check(eighths.size() == 128 && sixteenths.size() == 256, "eighth notes when simple, sixteenths when busy (16 bars)");
            bool alternates = true; for (size_t i = 1; i < eighths.size(); ++i) alternates = alternates && eighths[i].piece != eighths[i - 1].piece && (eighths[i].piece == ShakerDown || eighths[i].piece == ShakerUp);
            check(alternates, "Maya's shaker alternates down and up strokes");
            bool onGrid = true; for (size_t i = 0; i < eighths.size(); ++i) { const double want = i * 0.5; onGrid = onGrid && std::fabs(eighths[i].beat - (std::floor(want) + (i % 2 ? std::clamp(lib->swingOf(straight), 0.48, 0.70) : 0.0))) < 0.01; }
            check(onGrid, "strokes sit on the beat and on the groove's own 'and', within a few milliseconds");
            double accent = 0, weak = 0; for (size_t i = 0; i < sixteenths.size(); ++i) (i % 4 == 2 ? accent : weak) += sixteenths[i].velocity;
            check(accent / 64.0 > weak / 192.0 * 1.6, "the 'and' is the strong stroke");
            check(percOf(lib->perform(lib->groovesOf(rio, {}).front(), 0.5, 0.5, 16, true)).front().piece == Tambourine, "Rio plays tambourine");
            auto softP = percOf(lib->perform(straight, 0.2, 0.5, 16, true)), loudP = percOf(lib->perform(straight, 0.9, 0.5, 16, true));
            double sv = 0, lv = 0; for (auto& h : softP) sv += h.velocity; for (auto& h : loudP) lv += h.velocity;
            check(lv > sv * 2.0, "percussion follows the loudness");
            int shuffled = -1; for (size_t gg = 0; gg < lib->grooves.size(); ++gg) if (lib->swingOf((int) gg) > 0.62) { shuffled = (int) gg; break; }
            if (shuffled >= 0)
            {
                auto trip = percOf(lib->perform(shuffled, 0.5, 0.8, 16, true));
                const double frac = trip.size() > 2 ? trip[1].beat - std::floor(trip[1].beat) : 0;
                check(trip.size() == 192 && std::fabs(frac - 1.0 / 3) < 0.01, "in a shuffle it plays triplets instead of straight sixteenths");
            }
        }
        std::string err2; check(DrummerLibrary::load("/tmp/no-such-library.txt", err2) == nullptr && !err2.empty(), "a missing library gives an error, not a crash");
    }

    {   // ---- percussion strokes stop the one before; their run-up starts early ----
        auto flatS = [](long frames, float v) { auto c = std::make_shared<AudioClip>(); c->left.assign((size_t) frames, v); return std::shared_ptr<const AudioClip>(c); };
        auto kit = std::make_shared<DrumKit>(); kit->id = 7777;
        kit->pieces[ShakerDown].layers = { { flatS(24000, 0.4f) } }; kit->pieces[ShakerDown].linearVelocity = true; kit->pieces[ShakerDown].lead = 0.01f;
        kit->pieces[ShakerUp].layers = { { flatS(24000, 0.4f) } }; kit->pieces[ShakerUp].linearVelocity = true; kit->pieces[ShakerUp].lead = 0.01f;
        auto pat = std::make_shared<DrumPattern>(); pat->lengthBeats = 4; pat->hits = { { 1.0, ShakerDown, 0.5f }, { 1.5, ShakerUp, 0.25f } };
        Session s; s.tempo = 120.0;
        Track t; t.kit = kit; t.drums = std::make_shared<DrumShared>(); t.drumRegions.push_back({ pat, 0.0, 4.0 }); s.tracks.push_back(t);
        Engine e; e.prepare(sr); e.setMetronome(false); e.publish(s.makeSnapshot(sr));
        std::vector<float> L, R; run(e, L, R, 48000); e.setPlaying(true); run(e, L, R, 60000);
        auto nz = nonZero(L);
        check(!nz.empty() && nz.front() == 24000 - 480, "a stroke starts its run-up early (10 ms before the beat)");
        check(std::fabs(L[24000 + 100] - 0.4f * 0.5f) < 0.003f, "percussion level follows velocity directly");
        check(std::fabs(L[36000 + 3000]) > 0.09f && std::fabs(L[36000 + 3000]) < 0.11f, "the next stroke stops the one before (only the second is heard)");
    }

    {   // ---- pan, seek, count-in and recording ----
        Session s; s.tempo = 120.0;
        Track t; t.regions.push_back({ impulseClip(48000, { 0, 24000 }), 0.0 }); s.tracks.push_back(t);
        Engine e; e.prepare(sr); e.setMetronome(false); e.setVolume(0.8f);
        s.tracks[0].shared->pan.store(1.0f);
        e.publish(s.makeSnapshot(sr));
        std::vector<float> L, R; run(e, L, R, 48000);                     // settle the pan while stopped
        e.setPlaying(true); run(e, L, R, 36000);
        check(std::fabs(L[24000]) < 1e-4f && std::fabs(R[24000] - 0.5f * (float) M_SQRT2) < 0.01f, "pan right: the track plays on the right only");
        e.setPlaying(false); run(e, L, R, 256);
        e.seek(1.0); e.setPlaying(true); run(e, L, R, 256);
        check(std::fabs(e.positionBeats() - (1.0 + 256.0 / 24000.0)) < 1e-6, "seek: playing carries on from the chosen beat");
        e.setPlaying(false); run(e, L, R, 256); e.rewind(); run(e, L, R, 256);

        // record with a one-bar count-in; the "input" is a ramp so we can see which samples were kept
        e.setMetronome(true);
        e.startRecording(4);
        std::vector<float> in(256), out1(256), out2(256); long fed = 0; int clicks = 0; long quiet = 100000;
        for (int b = 0; b < 600; ++b)                                     // 600 blocks = 3.2 s: 2 s count-in, 1.2 s recording
        {
            e.process(out1.data(), out2.data(), 256);
            for (int i = 0; i < 256; ++i) in[(size_t) i] = (float) (fed + i);
            e.captureInput(in.data(), in.data(), 256); fed += 256;
            for (float v : out1) { if (std::fabs(v) > 0.05f) { if (quiet > 6000 && b < 375) ++clicks; quiet = 0; } else ++quiet; }
            if (b == 100) check(e.isCountingIn() && !e.isRecording() && e.positionBeats() == 0.0, "count-in: the song waits and nothing is recorded yet");
        }
        check(clicks == 4, "count-in: four clicks before the song starts");
        check(e.isRecording() && e.recordStart() == 0 && std::fabs(e.positionBeats() - 2.4) < 0.01, "then recording starts exactly at the song position");
        std::vector<float> gotL(200000), gotR(200000);
        const size_t got = e.readCaptured(gotL.data(), gotR.data(), gotL.size());
        if (!(got == 225u * 256u && gotL[0] == 96000.0f)) std::printf("      got %zu samples, first %.0f, last %.0f\n", got, gotL[0], got ? gotL[got - 1] : 0.0f);
        check(got == 225u * 256u && gotL[0] == 96000.0f && gotL[1] == 96001.0f && gotL[got - 1] == (float) (fed - 1), "the captured audio starts with the block the song started in, with nothing lost");
        e.setPlaying(false); e.process(out1.data(), out2.data(), 256);
        check(!e.isRecording(), "stop ends the take");
        e.stopRecording();
    }
    {   // ---- the analog path: console, tape and the Space reverb ----
        auto tone = std::make_shared<AudioClip>(); tone->left.resize(96000); tone->right.resize(96000);
        for (size_t i = 0; i < 96000; ++i) tone->left[i] = tone->right[i] = 0.25f * std::sin(2 * M_PI * 220.0 * i / sr);
        auto level = [&](bool analog, float tape, float send, float masterTape, std::vector<float>* tail = nullptr) {
            Session s; s.tempo = 120.0;
            Track t; t.regions.push_back({ tone, 0.0 }); t.shared->strip = makeChannelStrip(sr); t.shared->tape.store(tape); t.shared->send.store(send);
            s.tracks.push_back(std::move(t));
            auto e = std::make_unique<Engine>(); e->prepare(sr); e->setMetronome(false); e->setMasterStrip(makeMasterStrip(sr, Engine::kMaxBlock));
            e->analog.store(analog); e->masterTape.store(masterTape);
            e->publish(s.makeSnapshot(sr));
            std::vector<float> L, R; run(*e, L, R, 4800); e->setPlaying(true); run(*e, L, R, 72000);
            double sum = 0; bool finite = true; for (size_t i = 24000; i < 72000; ++i) { sum += (double) L[i] * L[i]; finite = finite && std::isfinite(L[i]); }
            if (tail) { e->setPlaying(false); run(*e, *tail, R, 24000); }
            return finite ? std::sqrt(sum / 48000.0) : -1.0;
        };
        const double clean = level(false, 0, 0, 0), console = level(true, 0, 0, 0), taped = level(true, 0.6f, 0, 0.5f);
        check(std::fabs(clean - 0.25 / std::sqrt(2.0)) < 0.002, "analog off: the mix is still clean and exact");
        check(console > 0 && std::fabs(20 * std::log10(console / clean)) < 1.0, "console on: a single quiet track keeps its level (within 1 dB)");
        check(taped > 0 && std::fabs(20 * std::log10(taped / clean)) < 4.0, "tape on the channel and the master stays within 4 dB");
        // Drive: colour without a level jump, and a light that reads how hard it is pushed
        {
            auto driven = [&](float drive, float* heat) {
                Session s; s.tempo = 120.0;
                Track t; t.regions.push_back({ tone, 0.0 }); t.shared->strip = makeChannelStrip(sr); t.shared->drive.store(drive);
                s.tracks.push_back(std::move(t));
                auto e = std::make_unique<Engine>(); e->prepare(sr); e->setMetronome(false); e->setMasterStrip(makeMasterStrip(sr, Engine::kMaxBlock));
                e->masterTape.store(0.0f);
                e->publish(s.makeSnapshot(sr));
                std::vector<float> L, R; run(*e, L, R, 4800); e->setPlaying(true); run(*e, L, R, 90000);
                double sum = 0, a = 0, b = 0; const double w = 2 * M_PI * 220.0 / sr;
                for (size_t i = 42000; i < 90000; ++i) { sum += (double) L[i] * L[i]; a += L[i] * std::sin(w * i); b += L[i] * std::cos(w * i); }
                const double fund = 2.0 * (a * a + b * b) / 48000.0;
                if (heat) *heat = s.tracks[0].shared->strip->drive->takeHeat();
                return std::pair<double, double> { std::sqrt(sum / 48000.0), 100.0 * std::sqrt(std::max(0.0, sum - fund) / sum) };
            };
            float heatLow = 0, heatHigh = 0;
            const auto off = driven(0.0f, nullptr), low = driven(0.3f, &heatLow), high = driven(1.0f, &heatHigh);
            check(std::fabs(20 * std::log10(low.first / off.first)) < 1.0 && std::fabs(20 * std::log10(high.first / off.first)) < 1.5, "Drive keeps the level (within 1.5 dB) from off to full");
            std::printf("      drive off/0.3/1.0: distortion %.2f%% / %.2f%% / %.2f%%, light %.2f / %.2f\n", off.second, low.second, high.second, heatLow, heatHigh);
            check(off.second < 1.0 && low.second > off.second && high.second > low.second * 2 && high.second > 3.0, "more Drive, more harmonics");
            check(heatLow > 0.2f && heatHigh > heatLow * 3, "the Drive light reads hotter as it is pushed");
        }
        std::vector<float> tail, dryTail;
        const double wet = level(false, 0, 0.8f, 0, &tail); level(false, 0, 0, 0, &dryTail);
        double tailEnergy = 0, dryEnergy = 0; for (size_t i = 4800; i < 24000; ++i) { tailEnergy += (double) tail[i] * tail[i]; dryEnergy += (double) dryTail[i] * dryTail[i]; }
        check(wet > clean && tailEnergy > 1e-3 && dryEnergy < 1e-9, "the Space send adds reverb that rings on after stop");
    }

    {   // ---- VoxBrew as a track effect ----
        // a sung-like tone: a sawtooth at A3 with a little vibrato, two seconds
        auto voice = std::make_shared<AudioClip>(); voice->left.assign(144000, 0.0f); voice->right.assign(144000, 0.0f);   // starts after a quarter second of silence
        double ph = 0; for (size_t i = 12000; i < 144000; ++i) { const double f = 220.0 * (1.0 + 0.004 * std::sin(2 * M_PI * 5.0 * i / sr)); ph += f / sr; ph -= std::floor(ph); voice->left[i] = voice->right[i] = (float) (0.3 * (2.0 * ph - 1.0)); }
        auto energyAt = [&](const std::vector<float>& x, double hz) { double a = 0, b = 0; for (size_t i = 48000; i < 86400; ++i) { a += x[i] * std::sin(2 * M_PI * hz * i / sr); b += x[i] * std::cos(2 * M_PI * hz * i / sr); } return std::sqrt(a * a + b * b) / 38400.0; };
        auto render = [&](std::shared_ptr<VoxInsert> fx, std::vector<float>& L, std::vector<float>& R) {
            Session s; s.tempo = 120.0;
            Track t; t.regions.push_back({ voice, 0.0 }); t.insert = fx; s.tracks.push_back(std::move(t));
            Engine e; e.prepare(sr); e.setMetronome(false); e.publish(s.makeSnapshot(sr));
            std::vector<float> a, b; run(e, a, b, 4800); e.setPlaying(true); run(e, L, R, 96000); };
        std::vector<float> L, R, dryL, dryR;
        render(nullptr, dryL, dryR);
        auto fx = std::make_shared<VoxInsert>(sr);
        fx->setParam(voxbrew::pKey, 9); fx->setParam(voxbrew::pScale, voxbrew::kMajor);          // A major
        fx->setParam(voxbrew::pAutoVoices, 2); fx->setParam(voxbrew::pAuto1, 2); fx->setParam(voxbrew::pAuto2, 4);   // a third and a fifth up
        render(fx, L, R);
        bool finite = true; for (float v : L) finite = finite && std::isfinite(v);
        const double third = 220.0 * std::pow(2.0, 4.0 / 12.0), fifth = 220.0 * std::pow(2.0, 7.0 / 12.0);
        check(finite && fx->latency() > 0, "VoxBrew runs on a track and reports its latency");
        check(energyAt(L, third) > 8 * energyAt(dryL, third) && energyAt(L, fifth) > 8 * energyAt(dryL, fifth), "singing A3 in A major, it adds the third (C#4) and the fifth (E4)");
        check(energyAt(L, 220.0) > 0.3 * energyAt(dryL, 220.0), "and keeps the lead");
        check(fx->inputNote() > 56.5f && fx->inputNote() < 57.5f, "it reads the sung note as A3");
        // the latency is made up: the lead comes out in time with the untouched track
        auto onset = [](const std::vector<float>& x) { for (size_t i = 0; i < x.size(); ++i) if (std::fabs(x[i]) > 0.03f) return (long) i; return -1L; };
        if (std::labs(onset(L) - onset(dryL)) > 480) std::printf("      onset: original %ld, VoxBrew %ld (latency %d)\n", onset(dryL), onset(L), fx->latency());
        check(std::labs(onset(L) - onset(dryL)) <= 480, "its delay is compensated: the voice starts in time with the original (within 10 ms)");
        fx->enabled.store(false); render(fx, L, R);
        double diff = 0; for (size_t i = 24000; i < 90000; ++i) diff = std::fmax(diff, std::fabs(L[i] - dryL[i]));
        check(diff < 1e-6, "switched off, the track is untouched");
        fx->loadPreset(1);
        check(fx->param(voxbrew::pMode) == (float) voxbrew::kModeAuto && fx->param(voxbrew::pKey) == 9.0f, "a preset keeps the song's key, and the voices follow the singer (no MIDI yet)");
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

    {   // ---- bar lines moved off the start of the song: the click follows them ----
        Engine e; e.prepare(sr); e.setVolume(1.0f);
        Session s; s.tempo = 120.0; s.gridOffset = 0.25; e.publish(s.makeSnapshot(sr));    // a quarter of a beat = 6000 samples
        e.setPlaying(true);
        for (int i = 0; i < 2000; ++i) { float a[64], b[64]; e.process(a, b, 64); }
        e.rewind();
        run(e, L, R, (int) (2 * sr), 256);
        std::vector<int> onsets; int quiet = 99999;
        for (size_t i = 0; i < L.size(); ++i) { if (std::fabs(L[i]) > 0.02f) { if (quiet > 4800) onsets.push_back((int) i); quiet = 0; } else ++quiet; }
        bool grid = onsets.size() == 4;
        for (size_t k = 0; k < onsets.size() && grid; ++k) if (std::abs(onsets[k] - (int) (6000 + k * 24000)) > 24) grid = false;
        check(grid, "with the grid moved a quarter beat, the clicks move with it");
    }

    {   // ---- a trimmed region plays only its part of the clip, from the right place ----
        Engine e; e.prepare(sr); e.setMetronome(false); e.setVolume(0.8f);
        Session s; s.tempo = 120.0;
        Track t; t.shared->gain.store(0.8f);
        Region r { impulseClip(1000, { 0, 300, 600, 999 }), 1.0 }; r.offset = 200; r.length = 500;   // keeps the impulses at 300 and 600
        t.regions.push_back(r); s.tracks.push_back(t);
        e.publish(s.makeSnapshot(sr));
        e.setPlaying(true);
        for (int i = 0; i < 3000; ++i) { float a[64], b[64]; e.process(a, b, 64); }
        e.rewind();
        run(e, L, R, 30000, 333);
        const auto nz = nonZero(L);
        check(nz.size() == 2 && nz[0] == 24100 && nz[1] == 24400, "a trimmed region plays only what is inside it, on the right samples");
    }

    {   // ---- sections: a stretch that leads into the next section ends with a fill, whatever its length ----
        std::string err;
        auto lib = DrummerLibrary::load(MB_SOURCE_DIR "/resources/drummer/rock.txt", err);
        check(lib != nullptr, "the groove library loads");
        if (lib)
        {
            auto tomsInLastBar = [&](int bars, bool endFill)
            {
                DrummerStyle style; style.fills = 0.7; style.endFill = endFill;
                const auto pat = lib->perform(lib->groovesOf(0, {}).front(), 0.6, 0.6, bars, false, style);
                int toms = 0;
                for (const auto& h : pat->hits) if (h.beat >= (bars - 1) * 4.0 && (h.piece == TomHi || h.piece == TomMid || h.piece == TomLo)) ++toms;
                return std::pair<int, double>(toms, pat->lengthBeats);
            };
            const auto plain = tomsInLastBar(6, false), lead = tomsInLastBar(6, true), three = tomsInLastBar(3, true);
            check(lead.first > plain.first && lead.second == 24.0, "a six-bar section ends with a fill when another section follows");
            check(three.first > 0 && three.second == 12.0, "so does a three-bar one");
        }
    }

    {   // ---- fades: a clip fades in and out over the lengths asked for, and a cut edge never clicks ----
        Engine e; e.prepare(sr); e.setMetronome(false); e.setVolume(0.8f);
        Session s; s.tempo = 120.0;
        auto flat = std::make_shared<AudioClip>(); flat->sampleRate = sr; flat->left.assign(48000, 0.5f); flat->right.assign(48000, 0.5f);
        Track t; t.shared->gain.store(0.8f);
        Region r { flat, 1.0 }; r.fadeIn = 0.1; r.fadeOut = 0.2;                 // starts at sample 24000; one second long
        t.regions.push_back(r); s.tracks.push_back(t);
        e.publish(s.makeSnapshot(sr));
        e.setPlaying(true);
        for (int i = 0; i < 3000; ++i) { float a[64], b[64]; e.process(a, b, 64); }
        e.rewind();
        run(e, L, R, 80000, 333);
        const float full = L[24000 + 24000];
        check(std::fabs(L[24000 + 2400] / full - 0.5f) < 0.01f && std::fabs(L[24000 + 4800] / full - 1.0f) < 0.01f, "a 100 ms fade in is half way up after 50 ms and done at 100 ms");
        check(std::fabs(L[72000 - 4800] / full - 0.5f) < 0.01f && L[72000 - 9700] == full && std::fabs(L[72000 - 1]) < 0.001f, "a 200 ms fade out starts 200 ms before the end and reaches silence");
        Session cutS; cutS.tempo = 120.0;
        Track ct; ct.shared->gain.store(0.8f);
        Region whole { flat, 1.0 }, trimmed { flat, 1.0 }; trimmed.offset = 1000; trimmed.length = 20000;
        ct.regions.push_back(trimmed); cutS.tracks.push_back(ct);
        e.publish(cutS.makeSnapshot(sr)); e.rewind();
        run(e, L, R, 60000, 256);
        float step = 0.0f; for (size_t i = 23990; i < 44100; ++i) step = std::max(step, std::fabs(L[i] - L[i - 1]));
        check(step < full * 0.02f, "the cut edges of a trimmed clip are faded (no step bigger than 2% of the level)");
    }

    {   // ---- tempo finding: a click track at a known tempo and start ----
        const double bpm = 93.5, off = 0.371;
        std::vector<float> x((size_t) (60 * sr), 0.0f);
        unsigned seed = 1; for (auto& v : x) { seed = seed * 1664525u + 1013904223u; v = ((float) (seed >> 8) / 16777216.0f - 0.5f) * 0.02f; }
        int k = 0;
        for (double tt = off; tt < 60.0; tt += 60.0 / bpm, ++k)
        {
            const long a = (long) std::llround(tt * sr);
            for (int i = 0; i < 2400 && a + i < (long) x.size(); ++i)
                x[(size_t) (a + i)] += (k % 4 == 0 ? 0.8f : 0.4f) * (float) std::sin(2 * M_PI * (k % 4 == 0 ? 60.0 : 1000.0) * i / sr) * std::exp(-(float) i / 500.0f);
        }
        const auto est = findTempo(x.data(), nullptr, (long) x.size(), sr);
        const double period = 60.0 / bpm, d = std::fmod(est.firstBeat - off + 100 * period + period / 2, period) - period / 2;
        check(std::fabs(est.bpm - bpm) < 0.02, "tempo of a 93.5 BPM recording is found within 0.02 BPM");
        check(std::fabs(d) < 0.004, "its beats are found within 4 ms");
        const int first = (int) std::lround((est.firstBeat - off) / period);       // which click the estimate landed on
        check(((first + est.downbeat) % 4 + 4) % 4 == 0, "the low-pitched beat is picked as the first of the bar");
    }

    {   // ---- key finding: F sharp minor (i-iv-v-i), and E flat major played 25 cents sharp ----
        auto song = [&](int root, std::vector<std::vector<int>> chords, double cents)
        {
            std::vector<float> x((size_t) (30 * sr));
            for (size_t i = 0; i < x.size(); ++i)
            {
                const double tt = (double) i / sr; double v = 0.0;
                for (int semi : chords[(size_t) (tt / 2.0) % chords.size()])
                {
                    const double f = 261.63 * std::pow(2.0, (root + semi + cents / 100.0) / 12.0);
                    for (int h = 1; h <= 4; ++h) v += std::sin(2 * M_PI * f * h * tt) / (h * h) * 0.1;
                }
                x[i] = (float) v;
            }
            return findKey(x.data(), nullptr, (long) x.size(), sr);
        };
        const auto a = song(6, { { 0, 3, 7 }, { 5, 8, 12 }, { 7, 10, 14 }, { 0, 3, 7 } }, 0.0);
        check(!a.candidates.empty() && a.candidates[0].root == 6 && a.candidates[0].minor, "F sharp minor is heard as F sharp minor");
        const auto b = song(3, { { 0, 4, 7 }, { 5, 9, 12 }, { 7, 11, 14 }, { 0, 4, 7 } }, 25.0);
        check(!b.candidates.empty() && b.candidates[0].root == 3 && !b.candidates[0].minor, "E flat major tuned 25 cents sharp is still E flat major");
        check(a.candidates.size() == 4, "three other likely keys are offered");
    }

    {   // ---- LevelBrew: a take with a quiet half and a loud half comes out more even ----
        const long n = (long) (20 * sr);
        auto take = std::make_shared<AudioClip>(); take->sampleRate = sr; take->left.resize((size_t) n); take->right.resize((size_t) n);
        unsigned seed = 7;
        for (long i = 0; i < n; ++i)
        {
            const double tt = (double) i / sr, phrase = std::fmod(tt, 2.0) < 1.5 ? 1.0 : 0.0;       // phrases with breaths between
            const float v = (float) (std::sin(2 * M_PI * 220.0 * tt) * (0.9 + 0.1 * std::sin(2 * M_PI * 3.0 * tt)) * phrase * (tt < 10.0 ? 0.05 : 0.4));   // 18 dB apart
            seed = seed * 1664525u + 1013904223u;                                       // a little room noise, as any real take has
            take->left[(size_t) i] = take->right[(size_t) i] = v + ((float) (seed >> 8) / 16777216.0f - 0.5f) * 0.001f;
        }
        auto rms = [&](const std::vector<float>& x, double from, double to)
        { double e = 0.0; long c = 0; for (long i = (long) (from * sr); i < (long) (to * sr) && i < (long) x.size(); ++i, ++c) e += (double) x[(size_t) i] * x[(size_t) i]; return 10.0 * std::log10(e / std::max<long>(1, c) + 1e-20); };
        auto rider = std::make_shared<LevelInsert>(sr);
        rider->setParam(LevelInsert::pStrength, 100.0f); rider->setParam(LevelInsert::pRange, 18.0f);
        std::vector<float> mono(take->left);
        rider->setAudio(mono, 1);
        Engine e; e.prepare(sr); e.setMetronome(false); e.setVolume(0.8f);
        Session s; s.tempo = 120.0;
        Track t; t.shared->gain.store(0.8f); t.regions.push_back({ take, 0.0 }); t.level = rider; s.tracks.push_back(t);
        e.publish(s.makeSnapshot(sr));
        e.setPlaying(true);
        run(e, L, R, (int) n, 256);
        const double before = rms(take->left, 12.0, 19.0) - rms(take->left, 2.0, 9.0), after = rms(L, 12.0, 19.0) - rms(L, 2.0, 9.0);
        check(std::fabs(before - 18.06) < 0.3, "the test take's halves are 18 dB apart");
        std::printf("   before %.2f after %.2f ride %.2f\n", before, after, rider->rideDb());
        check(after < 6.0 && after > -3.0, "LevelBrew brings the quiet half and the loud half within 6 dB");
        e.rewind(); run(e, L, R, (int) (5 * sr), 256);
        check(std::fabs(rider->rideDb()) > 3.0, "its meter shows it riding in the quiet half");
        e.rewind(); run(e, L, R, (int) n, 256);
        rider->enabled.store(false);
        e.rewind(); run(e, L, R, (int) n, 256);
        check(std::fabs((rms(L, 12.0, 19.0) - rms(L, 2.0, 9.0)) - before) < 0.3, "switched off, it leaves the take alone");
    }

    {   // ---- TuneBrew: a note sung 40 cents flat comes out in tune, and stays in time on a track ----
        const double flat = 220.0 * std::pow(2.0, -40.0 / 1200.0);
        const int n = (int) (4 * sr);
        auto voice = std::make_shared<AudioClip>(); voice->sampleRate = sr; voice->left.resize((size_t) n); voice->right.resize((size_t) n);
        for (int i = 0; i < n; ++i)
        {
            double v = 0.0;
            for (int h = 1; h <= 8; ++h) v += std::sin(2 * M_PI * flat * h * i / sr) / h;
            voice->left[(size_t) i] = voice->right[(size_t) i] = (float) (v * 0.2) * (i < 480 ? (float) i / 480.0f : 1.0f);
        }
        auto pitchOf = [&](const std::vector<float>& x)
        {   // the fundamental, from the spacing of upward zero crossings of the low-passed signal over the last two seconds
            double lp = 0.0, prev = 0.0, first = -1.0, last = -1.0; int count = 0;
            for (int i = (int) (1.5 * sr); i < (int) (3.5 * sr); ++i)
            {
                lp += 0.03 * (x[(size_t) i] - lp);
                if (prev < 0.0 && lp >= 0.0) { const double at = i - lp / (lp - prev); if (first < 0) first = at; last = at; ++count; }
                prev = lp;
            }
            return count > 1 ? (count - 1) * sr / (last - first) : 0.0;
        };
        auto tune = std::make_shared<TuneInsert>(sr);
        tune->setParam(TuneInsert::pRetune, 0.0f); tune->setParam(TuneInsert::pFlex, 0.0f); tune->setParam(TuneInsert::pHumanize, 0.0f);
        tune->setParam(TuneInsert::pKey, 9.0f); tune->setParam(TuneInsert::pScale, 2.0f);       // A minor
        Engine e; e.prepare(sr); e.setMetronome(false); e.setVolume(0.8f);
        Session s; s.tempo = 120.0;
        Track t; t.shared->gain.store(0.8f); t.regions.push_back({ voice, 1.0 }); t.tune = tune; s.tracks.push_back(t);   // the note starts on beat 2 = sample 24000
        e.publish(s.makeSnapshot(sr));
        e.setPlaying(true);
        run(e, L, R, n + 24000, 256);
        const double before = pitchOf(voice->left), after = pitchOf(L);
        std::printf("   sung %.2f Hz, tuned %.2f Hz (A is 220), latency %d samples\n", before, after, tune->latency());
        check(std::fabs(1200.0 * std::log2(before / 220.0) + 40.0) < 3.0, "the test note is 40 cents flat");
        check(std::fabs(1200.0 * std::log2(after / 220.0)) < 8.0, "TuneBrew brings it within 8 cents of A");
        int onset = 0; while (onset < n && std::fabs(L[(size_t) onset]) < 0.01f) ++onset;
        check(std::abs(onset - 24000) < (int) (0.01 * sr), "the tuned note still starts on time (its delay is made up, within 10 ms)");
    }

    {   // ---- TuneBrew's Tune knob: one knob moves the others, and more Tune means closer to pitch ----
        TuneInsert knob(sr);
        knob.setParam(TuneInsert::pTune, 50.0f);
        check(knob.param(TuneInsert::pRetune) == 20.0f && knob.param(TuneInsert::pAmount) == 100.0f && knob.param(TuneInsert::pFlex) == 20.0f && knob.param(TuneInsert::pHumanize) == 30.0f
              && knob.param(TuneInsert::pVibrato) == 100.0f && knob.param(TuneInsert::pTransition) == 40.0f && knob.param(TuneInsert::pPull) == 0.0f, "Tune at half way is TuneBrew's own starting point");
        bool steady = true;
        for (int tune = 1; tune <= 100; ++tune)
            for (int p : { TuneInsert::pRetune, TuneInsert::pFlex, TuneInsert::pHumanize, TuneInsert::pVibrato, TuneInsert::pTransition })
                steady = steady && TuneInsert::tuneSetting(p, (float) tune) <= TuneInsert::tuneSetting(p, (float) tune - 1) + 1e-4f
                                && TuneInsert::tuneSetting(TuneInsert::pPull, (float) tune) >= TuneInsert::tuneSetting(TuneInsert::pPull, (float) tune - 1) - 1e-4f
                                && TuneInsert::tuneSetting(TuneInsert::pAmount, (float) tune) >= TuneInsert::tuneSetting(TuneInsert::pAmount, (float) tune - 1) - 1e-4f;
        check(steady, "turning Tune up never makes any knob gentler");
        knob.setParam(TuneInsert::pTune, 100.0f);
        check(knob.param(TuneInsert::pRetune) == 0.0f && knob.param(TuneInsert::pPull) == 100.0f && knob.param(TuneInsert::pVibrato) == 0.0f, "Tune fully up: Retune 0, Pull 100, vibrato flattened");
        knob.setParam(TuneInsert::pHumanize, 44.0f);
        check(knob.param(TuneInsert::pHumanize) == 44.0f && knob.param(TuneInsert::pTune) == 100.0f, "a knob can still be set by hand afterwards");

        // A note 30 cents flat with a 40 cent vibrato: how far from A it wanders at three Tune settings.
        auto wander = [&](float tune)
        {
            TuneInsert t(sr); t.setParam(TuneInsert::pKey, 9.0f); t.setParam(TuneInsert::pScale, 2.0f); t.setParam(TuneInsert::pTune, tune);
            const int n = (int) (4 * sr); std::vector<float> l((size_t) n), r((size_t) n); double ph = 0.0;
            for (int i = 0; i < n; ++i)
            {
                const double tt = (double) i / sr, cents = -30.0 + 40.0 * std::sin(2 * M_PI * 5.5 * tt) * std::min(1.0, tt / 0.4);
                ph += 2 * M_PI * 220.0 * std::pow(2.0, cents / 1200.0) / sr;
                double v = 0.0; for (int h = 1; h <= 8; ++h) v += std::sin(h * ph) / h;
                l[(size_t) i] = r[(size_t) i] = (float) (0.2 * v);
            }
            for (int at = 0; at < n; at += 256) { t.locate(at, true); t.process(l.data() + at, r.data() + at, std::min(256, n - at)); }
            double lp = 0.0, prev = 0.0, last = -1.0, sum = 0.0; int count = 0;
            for (int i = t.latency() + (int) sr; i < n; ++i)
            {
                lp += 0.05 * (l[(size_t) i] - lp);
                if (prev < 0.0 && lp >= 0.0) { const double x = i - lp / (lp - prev); if (last > 0.0) { const double off = 1200.0 * std::log2(sr / (x - last) / 220.0); if (std::fabs(off) < 300.0) { sum += off * off; ++count; } } last = x; }
                prev = lp;
            }
            return std::sqrt(sum / std::max(1, count));
        };
        const double gentle = wander(0.0f), middle = wander(50.0f), hard = wander(100.0f);
        std::printf("   Tune 0 / 50 / 100: the note wanders %.1f / %.1f / %.1f cents from A\n", gentle, middle, hard);
        check(gentle > middle && middle > hard + 10.0 && hard < 3.0, "more Tune holds the note closer to pitch; fully up it is within 3 cents");
    }

    {   // ---- SpaceBrew on a track: dry when turned down, a tail with Reverb up, a repeat with Echo on ----
        const int n = (int) (2 * sr);
        auto render = [&](float mix, bool echo)
        {
            SpaceInsert space(sr);
            space.setParam(SpaceInsert::pMix, mix); space.setParam(SpaceInsert::pEchoOn, echo ? 1.0f : 0.0f);
            space.setParam(SpaceInsert::pTime, 500.0f); space.setParam(SpaceInsert::pEcho, 50.0f);
            std::vector<float> l((size_t) n, 0.0f), r((size_t) n, 0.0f);
            for (int i = 0; i < 480; ++i) l[(size_t) i] = r[(size_t) i] = (float) std::sin(2 * M_PI * 1000.0 * i / sr) * 0.5f;   // a 10 ms blip
            for (int at = 0; at < n; at += 256) space.process(l.data() + at, r.data() + at, std::min(256, n - at));
            return l;
        };
        auto energy = [&](const std::vector<float>& x, double from, double to) { double e = 0.0; for (int i = (int) (from * sr); i < (int) (to * sr); ++i) e += (double) x[(size_t) i] * x[(size_t) i]; return e; };
        const auto dry = render(0.0f, false), wet = render(50.0f, false), echoed = render(0.0f, true);
        check(energy(dry, 0.02, 2.0) < 1e-9, "SpaceBrew with Reverb at zero and Echo off adds nothing");
        check(energy(wet, 0.05, 1.0) > 1e-4, "with Reverb up, the blip rings on");
        {   // a held note through every space leaves the signal centred on zero (some of the halls used to push it to one side)
            double worst = 0.0;
            const int presets = (int) SpaceInsert::kKnobs[SpaceInsert::pPreset].max + 1;
            for (int preset = 0; preset < presets; ++preset)
            {
                SpaceInsert space(sr);
                space.setParam(SpaceInsert::pPreset, (float) preset); space.setParam(SpaceInsert::pMix, 100.0f);
                std::vector<float> l((size_t) n), r;
                for (int i = 0; i < n; ++i) l[(size_t) i] = (float) std::sin(2 * M_PI * 440.0 * i / sr) * 0.2f;
                r = l;
                for (int at = 0; at < n; at += 256) space.process(l.data() + at, r.data() + at, std::min(256, n - at));
                double mean = 0.0; for (int i = n / 2; i < n; ++i) mean += l[(size_t) i];
                worst = std::max(worst, std::fabs(mean / (n / 2)));
            }
            check(worst < 0.003, "no space pushes a held note off centre");
        }
        check(energy(echoed, 0.49, 0.53) > 1e-3 && energy(echoed, 0.2, 0.45) < 1e-6, "with Echo on at 500 ms, the repeat comes half a second later");
        {   // an echo set to a dotted eighth at 90 BPM repeats after 0.75 beat = 500 ms; at 180 BPM, after 250 ms
            auto synced = [&](double bpm)
            {
                SpaceInsert space(sr);
                space.setParam(SpaceInsert::pMix, 0.0f); space.setParam(SpaceInsert::pEchoOn, 1.0f); space.setParam(SpaceInsert::pEcho, 50.0f);
                space.setParam(SpaceInsert::pTime, 900.0f); space.setParam(SpaceInsert::pSync, 3.0f); space.setTempo(bpm);
                std::vector<float> l((size_t) n, 0.0f), r((size_t) n, 0.0f);
                for (int i = 0; i < 480; ++i) l[(size_t) i] = r[(size_t) i] = (float) std::sin(2 * M_PI * 1000.0 * i / sr) * 0.5f;
                for (int at = 0; at < n; at += 256) space.process(l.data() + at, r.data() + at, std::min(256, n - at));
                return l;
            };
            const auto slow = synced(90.0), fast = synced(180.0);
            check(energy(slow, 0.49, 0.53) > 1e-3 && energy(slow, 0.2, 0.45) < 1e-6, "an echo set to a dotted eighth lands on it at 90 BPM (500 ms), whatever the Time knob says");
            check(energy(fast, 0.24, 0.28) > 1e-3 && energy(fast, 0.05, 0.22) < 1e-6, "and follows the tempo: 250 ms at 180 BPM");
        }
    }

    {   // ---- doubles: a second take sung up to 90 ms early or late is pulled onto the lead ----
        struct Syl { double t, d, f0, formant; };
        auto sing = [&](const std::vector<Syl>& syl, double seconds, unsigned seed)
        {
            std::vector<float> x((size_t) (seconds * sr));
            for (auto& v : x) { seed = seed * 1664525u + 1013904223u; v = ((float) (seed >> 8) / 16777216.0f - 0.5f) * 0.004f; }
            for (const auto& y : syl)
                for (long i = 0; i < (long) (y.d * sr); ++i)
                {
                    const long at = (long) (y.t * sr) + i; if (at < 0 || at >= (long) x.size()) continue;
                    const double tt = (double) i / sr, env = std::min(1.0, std::min(tt / 0.012, (y.d - tt) / 0.04));
                    double v = 0.0;
                    for (int h = 1; h * y.f0 < 6000; ++h) { const double f = h * y.f0; v += (std::exp(-std::pow((f - y.formant) / 500.0, 2)) + 0.05) * std::sin(2 * M_PI * f * tt + h); }
                    x[(size_t) at] += (float) (0.12 * env * v);
                }
            return x;
        };
        std::vector<Syl> lead, dbl; unsigned seed = 5; double at = 0.4, drift = 0.0;
        auto rnd = [&seed] { seed = seed * 1664525u + 1013904223u; return (double) (seed >> 8) / 16777216.0; };
        while (at < 10.5)
        {
            const Syl sy { at, 0.15 + 0.25 * rnd(), 150 + 120 * rnd(), 500 + 1500 * rnd() };
            lead.push_back(sy);
            drift = std::clamp(drift * 0.6 + (rnd() - 0.5) * 0.14, -0.09, 0.09);
            Syl d = sy; d.t += drift; d.d *= 0.9 + 0.2 * rnd(); d.f0 *= 0.99 + 0.02 * rnd(); dbl.push_back(d);
            at += sy.d + (rnd() < 0.25 ? 0.6 : 0.08 + 0.1 * rnd());
        }
        std::vector<Syl> sung;                                   // the double misses syllables 8 to 10
        for (size_t k = 0; k < dbl.size(); ++k) if (k < 8 || k > 10) sung.push_back(dbl[k]);
        const auto a = sing(lead, 12.0, 1), b = sing(sung, 12.0, 2);
        const TimeMap map = alignTakes(a.data(), (long) a.size(), b.data(), (long) b.size(), sr);
        double before = 0.0, after = 0.0, worst = 0.0; int count = 0;
        for (size_t k = 0; k < lead.size(); ++k)
        {
            if (k >= 8 && k <= 10) continue;
            before += std::fabs(dbl[k].t - lead[k].t); after += std::fabs(dbl[k].t - map.at(lead[k].t)); worst = std::max(worst, std::fabs(dbl[k].t - map.at(lead[k].t))); ++count;
        }
        std::printf("   %d syllables: %.1f ms apart before, %.1f ms after (worst %.1f ms)\n", count, 1000 * before / count, 1000 * after / count, 1000 * worst);
        check(before / count > 0.025, "the test double starts out more than 25 ms off on average");
        check(after / count < 0.006 && worst < 0.02, "the map puts every syllable within 20 ms of the lead, 6 ms on average");
        double moved = 0.0;
        for (double tt = lead[8].t + 0.1; tt < lead[10].t; tt += 0.01) moved = std::max(moved, std::fabs(map.at(tt) - tt));
        const double sides = std::max(std::fabs(map.at(lead[7].t) - lead[7].t), std::fabs(map.at(lead[11].t) - lead[11].t));
        check(moved < sides + 0.02, "where the double missed a line, nothing is moved further than the lines either side of it");

        std::vector<float> oL, oR;
        stretchToMap(b.data(), b.data(), (long) b.size(), sr, map, 1.0, (long) a.size(), oL, oR);
        auto starts = [&](const std::vector<float>& x, double near)        // where the sound starts near a time
        {
            const int w = (int) (0.004 * sr);
            for (long i = (long) ((near - 0.15) * sr); i < (long) ((near + 0.15) * sr); i += w / 4)
            {
                if (i < 0 || i + w >= (long) x.size()) continue;
                double e = 0.0; for (int k = 0; k < w; ++k) e += (double) x[(size_t) (i + k)] * x[(size_t) (i + k)];
                if (std::sqrt(e / w) > 0.03) return (double) (i + w / 2) / sr;
            }
            return -1.0;
        };
        double audioOff = 0.0, audioWorst = 0.0; int heard = 0;
        for (size_t k = 0; k < lead.size(); ++k)
        {
            if ((k >= 8 && k <= 10) || (k > 0 && lead[k].t - lead[k - 1].t - lead[k - 1].d < 0.15)) continue;   // onsets after a clear gap
            const double x = starts(a, lead[k].t), y = starts(oL, lead[k].t);
            if (x < 0 || y < 0) continue;
            audioOff += std::fabs(y - x); audioWorst = std::max(audioWorst, std::fabs(y - x)); ++heard;
        }
        std::printf("   re-timed audio: %d clear onsets, %.1f ms off on average (worst %.1f ms)\n", heard, heard ? 1000 * audioOff / heard : -1.0, 1000 * audioWorst);
        check(heard >= 3 && audioOff / heard < 0.008 && audioWorst < 0.02, "the re-timed audio starts each phrase within 20 ms of the lead");

        // Pitch: a held note stretched to 80% of its length keeps its pitch.
        std::vector<float> tone((size_t) (3 * sr));
        for (size_t i = 0; i < tone.size(); ++i) tone[i] = (float) (0.3 * std::sin(2 * M_PI * 220.0 * i / sr));
        TimeMap fast; fast.source.resize(240); for (size_t i = 0; i < 240; ++i) fast.source[i] = (double) i * fast.hop * 1.25;
        stretchToMap(tone.data(), tone.data(), (long) tone.size(), sr, fast, 1.0, (long) (2.4 * sr), oL, oR);
        int crossings = 0;
        for (long i = (long) (0.5 * sr); i < (long) (1.5 * sr); ++i) if (oL[(size_t) i - 1] < 0.0f && oL[(size_t) i] >= 0.0f) ++crossings;
        check(std::abs(crossings - 220) <= 1, "stretching does not change the pitch (220 Hz stays 220 Hz)");
    }

    {   // ---- following the tempo: a take re-timed evenly lasts longer or shorter, with the pitch and the beat spacing right ----
        const double sr = 48000.0;
        std::vector<float> in((size_t) (8.0 * sr)), oL, oR;
        for (size_t i = 0; i < in.size(); ++i) { const double t = (double) i / sr; in[i] = (float) (0.4 * std::sin(2 * M_PI * 330.0 * t) * (std::fmod(t, 0.5) < 0.08 ? 1.0 : 0.15)); }   // a pulse every half second
        for (double rate : { 120.0 / 100.0, 120.0 / 140.0 })
        {
            stretchBy(in.data(), in.data(), (long) in.size(), sr, rate, oL, oR);
            int crossings = 0;
            for (long i = (long) (2.0 * sr); i < (long) (3.0 * sr); ++i) if (oL[(size_t) i - 1] < 0.0f && oL[(size_t) i] >= 0.0f) ++crossings;
            // The pulse spacing, from how well the loudness curve matches itself one step later.
            std::vector<double> env; for (size_t i = 0; i + 48 <= oL.size(); i += 48) { double e = 0.0; for (int k = 0; k < 48; ++k) e += std::fabs(oL[i + (size_t) k]); env.push_back(e / 48.0); }
            double mean = 0.0; for (double e : env) mean += e; mean /= (double) env.size();
            double best = -1e9, spacing = 0.0;
            for (int lag = 250; lag <= 750; ++lag)
            {
                double sum = 0.0; for (size_t i = 0; i + (size_t) lag < env.size(); ++i) sum += (env[i] - mean) * (env[i + (size_t) lag] - mean);
                sum /= (double) (env.size() - (size_t) lag);
                if (sum > best) { best = sum; spacing = lag / 1000.0; }
            }
            std::printf("      rate %.3f: %.3f s long (want %.3f), %d Hz, pulses %.4f s apart (want %.4f)\n", rate, (double) oL.size() / sr, 8.0 * rate, crossings, spacing, 0.5 * rate);
            check(std::abs((double) oL.size() / sr - 8.0 * rate) < 0.001, rate > 1 ? "slower tempo: the take lasts longer by exactly the tempo ratio" : "faster tempo: the take is shorter by exactly the tempo ratio");
            check(std::abs(crossings - 330) <= 1, "its pitch is unchanged");
            check(std::abs(spacing - 0.5 * rate) < 0.0025, "its beats land where the new tempo puts them");
        }
    }

    {   // ---- the EQ: flat when centred; the knobs move the bands they name ----
        auto level = [&](double hz, int knob, float value)
        {
            EqInsert eq(sr);
            if (knob >= 0) eq.setParam(knob, value);
            const int n = (int) sr;
            std::vector<float> l((size_t) n), r((size_t) n);
            for (int i = 0; i < n; ++i) l[(size_t) i] = r[(size_t) i] = (float) (0.25 * std::sin(2 * M_PI * hz * i / sr));
            for (int at = 0; at < n; at += 256) eq.process(l.data() + at, r.data() + at, std::min(256, n - at));
            double e = 0.0; for (int i = n / 2; i < n; ++i) e += (double) l[(size_t) i] * l[(size_t) i];
            return 10.0 * std::log10(e / (n / 2) / (0.25 * 0.25 / 2.0));       // dB against the tone as it went in
        };
        std::printf("   EQ flat: 80 Hz %.2f, 1 kHz %.2f, 10 kHz %.2f dB.  High +6 at 10 kHz: %.1f.  Low -6 at 80 Hz: %.1f.  Mid +6 at 1 kHz: %.1f.  Low cut 300 at 80 Hz: %.1f\n",
                    level(80, -1, 0), level(1000, -1, 0), level(10000, -1, 0), level(10000, EqInsert::pHigh, 6), level(80, EqInsert::pLow, -6), level(1000, EqInsert::pMid, 6), level(80, EqInsert::pLowCut, 300));
        check(std::fabs(level(80, -1, 0)) < 0.5 && std::fabs(level(1000, -1, 0)) < 0.5 && std::fabs(level(10000, -1, 0)) < 0.5, "the EQ with its knobs centred changes nothing (within half a dB)");
        check(level(10000, EqInsert::pHigh, 6) > 3.0 && std::fabs(level(80, EqInsert::pHigh, 6)) < 1.0, "High up lifts the top and leaves the bottom alone");
        check(level(80, EqInsert::pLow, -6) < -3.0 && std::fabs(level(10000, EqInsert::pLow, -6)) < 1.0, "Low down takes out the bottom and leaves the top alone");
        check(level(1000, EqInsert::pMid, 6) > 3.0, "Mid up lifts the middle");
        check(level(80, EqInsert::pLowCut, 300) < -6.0 && std::fabs(level(3000, EqInsert::pLowCut, 300)) < 1.0, "Low cut at 300 Hz removes an 80 Hz rumble and leaves 3 kHz alone");
    }

    {   // ---- the master limiter: Loud makes the mix louder but its peaks stop at the ceiling ----
        auto render = [&](float loudKnob, float level, float* held)
        {
            auto e = std::make_unique<Engine>(); e->prepare(sr); e->setMetronome(false); e->setVolume(0.8f); e->setMasterStrip(makeMasterStrip(sr, Engine::kMaxBlock));
            e->analog.store(false); e->masterLoud.store(loudKnob);
            auto tone = std::make_shared<AudioClip>(); tone->sampleRate = sr; tone->left.resize(96000); tone->right.resize(96000);
            for (size_t i = 0; i < 96000; ++i) tone->left[i] = tone->right[i] = level * (float) std::sin(2 * M_PI * 220.0 * (double) i / sr);
            Session s; s.tempo = 120.0; Track t; t.shared->gain.store(0.8f); t.regions.push_back({ tone, 0.0 }); s.tracks.push_back(t);
            e->publish(s.makeSnapshot(sr)); e->setPlaying(true);
            std::vector<float> l, r; run(*e, l, r, 96000, 256);
            if (held) *held = e->takeLimited();
            float pk = 0.0f; double sum = 0.0;
            for (size_t i = 48000; i < 96000; ++i) { pk = std::fmax(pk, std::fabs(l[i])); sum += (double) l[i] * l[i]; }
            return std::pair<float, double>(pk, 10.0 * std::log10(sum / 48000.0));
        };
        float held = 0.0f;
        const auto quiet = render(0.0f, 0.25f, &held);
        check(std::fabs(quiet.first - 0.25f) < 0.005f && held == 0.0f, "with Loud off, a mix under the ceiling passes untouched and the lamp stays dark");
        const auto pushed = render(1.0f, 0.5f, &held);         // 0.5 pushed 12 dB would peak at 2.0
        std::printf("   Loud at full on a half-scale tone: peak %.3f, %.1f dB louder, limiter holding %.1f dB\n", pushed.first, pushed.second - render(0.0f, 0.5f, nullptr).second, held);
        check(pushed.first <= 0.96f && pushed.second > render(0.0f, 0.5f, nullptr).second + 4.0, "with Loud up the mix is louder but its peaks stop at the ceiling");
        check(held > 5.0f, "the lamp reports how far the peaks were held back");
        check(render(0.0f, 1.5f, nullptr).first <= 0.96f, "a mix that would have clipped is caught even with Loud off");
    }

    {   // ---- the de-esser (in the EQ): an "s" comes down, the voice does not ----
        const int n = (int) (2 * sr);
        std::vector<float> x((size_t) n); unsigned seed = 1; double hp = 0.0, prev = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const double tt = (double) i / sr; seed = seed * 1664525u + 1013904223u; const double noise = (double) (seed >> 8) / 16777216.0 - 0.5;
            hp = 0.6 * (hp + noise - prev); prev = noise;                          // hiss: noise with its low end taken out
            double v = 0.0; for (int h = 1; h <= 6; ++h) v += std::sin(2 * M_PI * 200.0 * h * tt) / h;
            x[(size_t) i] = (float) (std::fmod(tt, 0.5) > 0.35 ? 0.5 * hp : 0.15 * v);      // "aaa-sss-aaa-sss"
        }
        auto part = [&](const std::vector<float>& y, bool ess)
        {
            double e = 0.0; long c = 0;
            for (int i = (int) sr; i < n; ++i) { const double ph = std::fmod((double) i / sr, 0.5); if (ess ? (ph > 0.38 && ph < 0.49) : (ph > 0.05 && ph < 0.33)) { e += (double) y[(size_t) i] * y[(size_t) i]; ++c; } }
            return 10.0 * std::log10(e / std::max<long>(1, c));
        };
        auto through = [&](float amount, float* meter = nullptr)
        {
            EqInsert eq(sr); eq.setParam(EqInsert::pDeEss, amount);
            auto l = x, r = x; float deepest = 0.0f;
            for (int at = 0; at < n; at += 256) { eq.process(l.data() + at, r.data() + at, std::min(256, n - at)); deepest = std::min(deepest, eq.takeDeEss()); }
            if (meter) *meter = deepest;
            return l;
        };
        float meter = 0.0f;
        const auto off = through(0.0f), half = through(50.0f), full = through(100.0f, &meter);
        std::printf("   de-esser off / 50 / 100: the s at %.1f / %.1f / %.1f dB, the voice at %.1f / %.1f / %.1f dB\n", part(off, true), part(half, true), part(full, true), part(off, false), part(half, false), part(full, false));
        check(std::fabs(part(off, true) - part(x, true)) < 0.05 && std::fabs(part(off, false) - part(x, false)) < 0.05, "the de-esser at zero changes nothing");
        check(part(full, true) < part(off, true) - 7.0 && part(half, true) < part(off, true) - 3.0 && part(half, true) > part(full, true) + 1.5, "turning De-ess up brings the s down, further the higher it goes");
        check(std::fabs(part(full, false) - part(off, false)) < 0.3, "the sung part of the voice is left alone (within 0.3 dB)");
        check(meter < -6.0f, "its meter shows how far the s was turned down");
    }

    {   // ---- the Drummer's three styles load as one library ----
        std::string why;
        const std::string dir = std::string(MB_SOURCE_DIR) + "/resources/drummer/";
        auto rock = DrummerLibrary::load(dir + "rock.txt", why);
        auto all = DrummerLibrary::loadAll({ dir + "rock.txt", dir + "hiphop.txt", dir + "pop.txt" }, why);
        check(rock && all, "rock, hip-hop and pop load together");
        if (rock && all)
        {
            int hip = 0, pop = 0, empty = 0; bool same = true;
            for (const auto& g : all->grooves) { hip += g.style == "hiphop"; pop += g.style == "pop"; empty += g.style != "rock" && (g.hits.empty() || g.mood.empty()); }
            for (size_t i = 0; i < rock->grooves.size(); ++i) same = same && all->grooves[i].id == rock->grooves[i].id && all->grooves[i].drummer == rock->grooves[i].drummer;
            std::printf("      hip-hop %d, pop %d, incomplete %d\n", hip, pop, empty);
            check(hip == 35 && pop == 15 && empty == 0, "35 hip-hop and 15 pop grooves, each with hits and a mood");
            check(all->drummers.size() == rock->drummers.size() && same, "no new drummer cards, and every rock groove keeps its place (saved songs still open)");
            bool fills = true; for (size_t i = 0; i < rock->drummers.size(); ++i) fills = fills && all->drummers[i].fill.size() == rock->drummers[i].fill.size();
            check(fills, "each drummer keeps their own fill");
            {
                // In a hip-hop or pop groove the drummer plays their fill from that style, not their rock one.
                int own = 0, total = 0; bool rockKept = true;
                for (const auto& d : all->drummers)
                {
                    rockKept = rockKept && d.fillFor("rock").size() == d.fill.size() && (d.fill.empty() || (d.fillFor("rock")[0].beat == d.fill[0].beat && d.fillFor("rock").back().beat == d.fill.back().beat));
                    for (const char* st : { "hiphop", "pop" })
                    {
                        bool plays = false; for (int gi : d.grooves) plays = plays || all->grooves[(size_t) gi].style == st;
                        if (!plays) continue;
                        ++total; own += d.styleFills.count(st) && !d.styleFills.at(st).empty();
                    }
                }
                std::printf("      %d of %d drummer and style pairs have their own fill\n", own, total);
                check(rockKept, "rock grooves keep the rock fill");
                check(own == total && total == 8, "every drummer who plays hip-hop or pop has a fill in that style");
                int hg = -1; for (size_t i = 0; i < all->grooves.size(); ++i) if (all->grooves[i].style == "hiphop" && !all->drummers[(size_t) all->grooves[i].drummer].fill.empty() && hg < 0) hg = (int) i;
                const auto& d = all->drummers[(size_t) all->grooves[(size_t) hg].drummer];
                musicbrew::DrummerLibrary::Style busy; busy.fills = 0.7;
                const auto with = all->perform(hg, 0.6, 0.6, 8, false, busy);
                // the last bar of 8 holds the style's fill: as many hits there as the fill has
                int inLast = 0; for (const auto& h : with->hits) inLast += h.beat >= 28.0;
                std::printf("      last bar %d hits, hip-hop fill %zu, rock fill %zu\n", inLast, d.fillFor("hiphop").size(), d.fill.size());
                check(inLast >= (int) d.fillFor("hiphop").size(), "the fill bar of a hip-hop groove holds the hip-hop fill");
            }
            int g = -1; for (size_t i = 0; i < all->grooves.size(); ++i) if (all->grooves[i].style == "hiphop" && g < 0) g = (int) i;
            const auto pattern = all->perform(g, 0.6, 0.6, 16);
            check(pattern && pattern->hits.size() > 100, "a hip-hop groove plays 16 bars");
        }
    }

    {   // ---- AmpBrew: two amps, one trailing the other ----
        const int n = (int) (4 * sr);
        std::vector<float> dry((size_t) n);
        for (int i = 0; i < n; ++i)      // a struck chord every half second, at the level of a guitar plugged straight in
        {
            const double tt = (double) i / sr, since = std::fmod(tt, 0.5);
            dry[(size_t) i] = tt < 0.5 ? 0.0f : (float) (0.12 * std::exp(-since * 5.0) * (std::sin(2 * M_PI * 110.0 * tt) + 0.7 * std::sin(2 * M_PI * 164.8 * tt) + 0.5 * std::sin(2 * M_PI * 220.0 * tt)));
        }
        struct Out { std::vector<float> l, r; };
        auto run = [&](float drive, float blend, float tension, float width)
        {
            AmpInsert amp(sr);
            amp.setParam(AmpInsert::pDrive, drive); amp.setParam(AmpInsert::pBlend, blend); amp.setParam(AmpInsert::pTension, tension); amp.setParam(AmpInsert::pWidth, width);
            Out o { dry, dry };
            for (int at = 0; at < n; at += 256) amp.process(o.l.data() + at, o.r.data() + at, std::min(256, n - at));
            return o;
        };
        auto loud = [&](const std::vector<float>& x) { double e = 0.0; for (int i = (int) sr; i < n; ++i) e += (double) x[(size_t) i] * x[(size_t) i]; return 10.0 * std::log10(e / (n - sr) + 1e-20); };
        auto crest = [&](const std::vector<float>& x) { double p = 0.0; for (int i = (int) sr; i < n; ++i) p = std::max(p, (double) std::fabs(x[(size_t) i])); return 20.0 * std::log10(p + 1e-20) - loud(x); };
        auto below = [&](const std::vector<float>& x, double hz)      // how much of the sound is under this frequency, in dB
        {
            const double k = 1.0 - std::exp(-2 * M_PI * hz / sr); double a = 0.0, b = 0.0, e = 0.0, all = 0.0;
            for (int i = (int) sr; i < n; ++i) { a += k * (x[(size_t) i] - a); b += k * (a - b); e += b * b; all += (double) x[(size_t) i] * x[(size_t) i]; }
            return 10.0 * std::log10(e / all + 1e-20);
        };
        auto onset = [&](const std::vector<float>& x) { for (int i = 0; i < n; ++i) if (std::fabs(x[(size_t) i]) > 0.01f) return i; return n; };
        const Out soft = run(20, 50, 0, 0), hard = run(90, 50, 0, 0);
        bool finite = true; for (float v : hard.l) finite = finite && std::isfinite(v);
        check(finite, "AmpBrew flat out stays finite");
        std::printf("      loudness at Drive 20: %.1f dB, at 90: %.1f dB\n", loud(soft.l), loud(hard.l));
        check(std::fabs(loud(soft.l) - loud(hard.l)) < 4.0, "Drive adds grit, not loudness (within 4 dB from 20 to 90; the dry signal rises 28 dB over that travel)");
        check(crest(hard.l) < crest(soft.l) - 3.0, "more Drive squashes the notes harder");
        const Out guitar = run(65, 0, 0, 0), bass = run(65, 100, 0, 0);
        std::printf("      under 150 Hz: bass amp %.1f dB, guitar amp %.1f dB of the whole\n", below(bass.l, 150.0), below(guitar.l, 150.0));
        check(below(bass.l, 150.0) > below(guitar.l, 150.0) + 3.0, "the bass amp carries more bottom than the guitar amp");
        const Out apart = run(65, 50, 60, 100);
        const int gap = onset(apart.r) - onset(apart.l);
        check(std::abs(gap - (int) (0.060 * sr)) < (int) (0.004 * sr), "at full Width the bass amp is on the right and trails by Tension");
        const Out mono = run(65, 50, 60, 0);
        double diff = 0.0; for (int i = 0; i < n; ++i) diff = std::max(diff, (double) std::fabs(mono.l[(size_t) i] - mono.r[(size_t) i]));
        check(diff < 1e-6, "at Width 0 both amps sit in the middle");
        AmpInsert quiet(sr); std::vector<float> zl((size_t) sr, 0.0f), zr = zl;
        for (int at = 0; at + 256 <= (int) sr; at += 256) quiet.process(zl.data() + at, zr.data() + at, 256);
        double hum = 0.0; for (float v : zl) hum = std::max(hum, (double) std::fabs(v));
        check(hum < 1e-6, "silence in, silence out");
    }

    {   // ---- the compressor: denser, not louder ----
        CompInsert comp(sr);
        comp.setParam(CompInsert::pSqueeze, 70.0f);
        const int n = (int) (8 * sr);
        std::vector<float> l((size_t) n), r((size_t) n);
        for (int i = 0; i < n; ++i)
        {
            const double tt = (double) i / sr;
            l[(size_t) i] = r[(size_t) i] = (float) (std::sin(2 * M_PI * 200.0 * tt) * (std::fmod(tt, 0.5) < 0.1 ? 0.8 : 0.08));   // loud hits over a quiet bed, 20 dB apart
        }
        const std::vector<float> dry = l;
        for (int at = 0; at < n; at += 256) comp.process(l.data() + at, r.data() + at, std::min(256, n - at));
        auto part = [&](const std::vector<float>& x, bool hits)
        {
            double e = 0.0; long c = 0;
            for (int i = (int) (4 * sr); i < n; ++i) { const bool hit = std::fmod((double) i / sr, 0.5) < 0.1; if (hit == hits) { e += (double) x[(size_t) i] * x[(size_t) i]; ++c; } }
            return 10.0 * std::log10(e / std::max<long>(1, c) + 1e-20);
        };
        auto whole = [&](const std::vector<float>& x) { double e = 0.0; for (int i = (int) (4 * sr); i < n; ++i) e += (double) x[(size_t) i] * x[(size_t) i]; return 10.0 * std::log10(e / (n - 4 * sr)); };
        const double rangeBefore = part(dry, true) - part(dry, false), rangeAfter = part(l, true) - part(l, false);
        std::printf("   range %.2f -> %.2f, loud %.2f -> %.2f\n", rangeBefore, rangeAfter, whole(dry), whole(l));
        check(rangeAfter < rangeBefore - 4.0, "the compressor brings loud hits and the quiet bed at least 4 dB closer");
        check(std::fabs(whole(l) - whole(dry)) < 1.5, "its loudness is matched to within 1.5 dB");
        check(comp.takeReduction() < -3.0f, "its meter shows the gain reduction");
    }

    {   // Guessing the instrument from the sound: made-up signals that behave like each one.
        const int n = (int) (8 * sr);
        auto tone = [&](double hz, double t, int harmonics) { double v = 0.0; for (int h = 1; h <= harmonics; ++h) v += std::sin(2.0 * M_PI * hz * h * t) / h; return v; };
        auto plucked = [&](std::initializer_list<double> notes, double each, double fadePerSecond, int harmonics) {
            std::vector<float> x((size_t) n);
            std::vector<double> list(notes);
            for (int i = 0; i < n; ++i)
            {
                const double t = (double) i / sr, in = std::fmod(t, each);
                const double hz = list[(size_t) (t / each) % list.size()];
                x[(size_t) i] = (float) (0.3 * tone(hz, in, harmonics) * std::pow(10.0, -fadePerSecond * in / 20.0) * std::min(1.0, in / 0.004));
            }
            return x;
        };
        const std::vector<float> none;
        // A bass: low notes, one at a time, ringing slowly.
        check(guessInstrument(plucked({ 55.0, 65.4, 73.4, 82.4 }, 0.5, 6.0, 6), none, sr).name == "Bass", "a low plucked line is called a bass");
        // A guitar: notes an octave or two higher that fade quickly after each pluck.
        check(guessInstrument(plucked({ 196.0, 246.9, 293.7, 329.6, 392.0 }, 0.4, 25.0, 8), none, sr).name == "Guitar", "plucked notes that ring out are called a guitar");
        // A synth: the same notes held dead level.
        check(guessInstrument(plucked({ 196.0, 246.9, 293.7, 329.6, 392.0 }, 0.5, 0.0, 12), none, sr).name == "Synth", "steady held notes are called a synth");
        // A voice: held notes whose pitch never sits still (vibrato and drift).
        {
            std::vector<float> x((size_t) n);
            double phase = 0.0;
            for (int i = 0; i < n; ++i)
            {
                const double t = (double) i / sr, in = std::fmod(t, 1.2);
                const double base = (int) (t / 1.2) % 2 ? 247.0 : 220.0;
                const double cents = 35.0 * std::sin(2.0 * M_PI * 5.5 * t) + 20.0 * std::sin(2.0 * M_PI * 0.7 * t);
                phase += 2.0 * M_PI * base * std::pow(2.0, cents / 1200.0) / sr;
                double v = 0.0;
                for (int h = 1; h <= 8; ++h) v += std::sin(phase * h) / h;
                x[(size_t) i] = (float) (0.3 * v * (in < 1.0 ? std::min(1.0, in / 0.05) * std::min(1.0, (1.0 - in) / 0.05) : 0.0));
            }
            check(guessInstrument(x, none, sr).name == "Vocal", "notes whose pitch wavers the way singing does are called a vocal");
        }
        // Drums: bursts of noise, three a second.
        {
            std::vector<float> x((size_t) n);
            unsigned seed = 12345u;
            for (int i = 0; i < n; ++i)
            {
                seed = seed * 1664525u + 1013904223u;
                const double in = std::fmod((double) i / sr, 1.0 / 3.0);
                x[(size_t) i] = (float) (0.5 * ((double) (seed >> 8) / 8388608.0 - 1.0) * std::pow(10.0, -150.0 * in / 20.0));
            }
            check(guessInstrument(x, none, sr).name == "Drums", "bursts of noise are called drums");
        }
        check(guessInstrument(std::vector<float>((size_t) n, 0.0f), none, sr).name.empty(), "silence is not called anything");
        // Something it has no business naming: steady noise.
        {
            std::vector<float> x((size_t) n);
            unsigned seed = 99u;
            for (auto& v : x) { seed = seed * 1664525u + 1013904223u; v = (float) (0.2 * ((double) (seed >> 8) / 8388608.0 - 1.0)); }
            check(guessInstrument(x, none, sr).name.empty(), "steady noise is left without a name");
        }
    }

    {   // ---- instruments: the right pitch for every key, notes that end when the key is let go, the pad ----
        using namespace musicbrew;
        const double sr = 48000.0;
        auto hzOf = [&](const std::vector<float>& x, double from, double to, double near)
        {
            // the pitch within half an octave of `near`, from how well the sound matches itself one period later
            const long a = (long) (from * sr), n = (long) ((to - from) * sr);
            auto match = [&](int l) { double sum = 0.0; for (long i = 0; i + l < n; ++i) sum += x[(size_t) (a + i)] * x[(size_t) (a + i + l)]; return sum / (double) (n - l); };
            double best = -1e30; int lag = 0;
            for (int l = (int) (sr / (near * 1.41)); l <= (int) (sr / (near / 1.41)); ++l) { const double m = match(l); if (m > best) { best = m; lag = l; } }
            const double y0 = match(lag - 1), y2 = match(lag + 1), bend = y0 - 2.0 * best + y2;
            return sr / ((double) lag + (bend < 0.0 ? 0.5 * (y0 - y2) / bend : 0.0));
        };
        auto play = [&](const Instrument& inst, int note, float velocity, double held, double total, std::vector<float>& l, std::vector<float>& r)
        {
            InstrumentShared sh;
            l.assign((size_t) (total * sr), 0.0f); r.assign(l.size(), 0.0f);
            sh.noteOn(inst, note, velocity, 0, (int64_t) (held * sr), false);
            for (size_t at = 0; at < l.size(); at += 256) sh.render(inst, l.data() + at, r.data() + at, (int) std::min<size_t>(256, l.size() - at), sr);
        };
        auto rms = [&](const std::vector<float>& x, double from, double to) { double e = 0.0; const long a = (long) (from * sr), b = (long) (to * sr); for (long i = a; i < b; ++i) e += x[(size_t) i] * x[(size_t) i]; return std::sqrt(e / (double) (b - a)); };
        std::string error;
        std::vector<float> l, r;
        for (const char* which : { "piano", "bass" })
        {
            const auto inst = Instrument::load(std::string(MB_SOURCE_DIR) + "/resources/instruments/" + which, sr, error);
            check(inst != nullptr, (std::string(which) + " loads").c_str());
            if (!inst) { std::printf("      %s\n", error.c_str()); continue; }
            int wrong = 0, tried = 0; bool finite = true;
            const int lo = std::string(which) == "bass" ? 28 : 36, hi = std::string(which) == "bass" ? 60 : 84;
            for (int note = lo; note <= hi; ++note)
            {
                play(*inst, note, 0.5f, 1.0, 1.2, l, r);      // played softly: a hard-plucked bass string really does start sharp
                for (float v : l) finite = finite && std::isfinite(v);
                const double want = 440.0 * std::pow(2.0, (note - 69) / 12.0), got = hzOf(l, 0.4, 0.95, want);
                const double cents = 1200.0 * std::log2(got / want);
                ++tried; if (std::abs(cents) > 30.0) { ++wrong; if (wrong <= 4) std::printf("      %s note %d: %.1f Hz, wanted %.1f (%.0f cents)\n", which, note, got, want, cents); }
            }
            check(finite, (std::string(which) + ": every key gives finite sound").c_str());
            check(wrong == 0 && tried > 20, (std::string(which) + ": every key plays its own pitch, whichever sample it is made from").c_str());
            play(*inst, 48, 0.8f, 0.5, 2.0, l, r);
            const double held = rms(l, 0.2, 0.45), after = rms(l, 1.5, 1.9);
            std::printf("      %s: held %.4f, a second after letting go %.6f\n", which, held, after);
            check(held > 0.005 && after < held * 0.01, (std::string(which) + ": the note dies away when the key is let go").c_str());
            play(*inst, 48, 0.3f, 1.0, 1.0, l, r); const double soft = rms(l, 0.05, 0.6);
            play(*inst, 48, 0.61f, 1.0, 1.0, l, r); const double below = rms(l, 0.05, 0.6);
            play(*inst, 48, 0.63f, 1.0, 1.0, l, r); const double above = rms(l, 0.05, 0.6);
            play(*inst, 48, 1.0f, 1.0, 1.0, l, r); const double hard = rms(l, 0.05, 0.6);
            std::printf("      %s loudness: soft %.4f, either side of the layer change %.4f / %.4f, hard %.4f\n", which, soft, below, above, hard);
            check(hard > soft * 3.0, (std::string(which) + ": hitting harder is louder").c_str());
            check(std::abs(20.0 * std::log10(above / below)) < 2.5, (std::string(which) + ": no jump in loudness where the hard samples take over").c_str());
        }
        {   // ---- the sampled sounds in sounds.txt: in tune, looped smoothly while held, silent afterwards, never too loud ----
            std::ifstream list(std::string(MB_SOURCE_DIR) + "/resources/instruments/sounds.txt");
            std::string row; int found = 0;
            while (std::getline(list, row))
            {
                const std::string id = row.substr(0, row.find(" | "));
                if (row.empty() || row[0] == '#' || id == "piano" || id == "bass" || id == "pad") continue;
                ++found;
                const auto inst = Instrument::load(std::string(MB_SOURCE_DIR) + "/resources/instruments/" + id, sr, error);
                check(inst != nullptr, (id + " loads").c_str());
                if (!inst) { std::printf("      %s\n", error.c_str()); continue; }
                auto finished = [&](int note, float velocity, double held, double total)
                {
                    InstrumentShared sh;
                    l.assign((size_t) (total * sr), 0.0f); r.assign(l.size(), 0.0f);
                    sh.noteOn(*inst, note, velocity, 0, (int64_t) (held * sr), false);
                    for (size_t at = 0; at < l.size(); at += 256)
                    {
                        const int n = (int) std::min<size_t>(256, l.size() - at);
                        sh.render(*inst, l.data() + at, r.data() + at, n, sr); sh.finish.process(inst->finish, inst->id, l.data() + at, r.data() + at, n, sr);
                    }
                };
                const int low = inst->zones.front().root, high = inst->zones.back().root;
                const bool octaveUp = id == "glockenspiel" || id == "wine-glasses";
                int wrong = 0; double worst = 0.0; bool finite = true; float top = 0.0f;
                for (int k = 0; k < 9; ++k)
                {
                    const int note = low + (high - low) * k / 8;
                    if (note > 84) continue;                      // too high to tell by this measure
                    finished(note, 0.55f, 1.0, 1.0);
                    const double want = 440.0 * std::pow(2.0, (note - 69) / 12.0) * (octaveUp ? 2.0 : id == "fold-growl" ? 0.5 : 1.0);      // Fold growl has a sub an octave down
                    std::vector<float> m(l.size()); for (size_t i = 0; i < m.size(); ++i) m[i] = l[i] + r[i];
                    const double cents = 1200.0 * std::log2(hzOf(m, 0.25, 0.65, want) / want);
                    if (std::fabs(cents) > std::fabs(worst)) worst = cents;
                    if (std::fabs(cents) > 35.0) { ++wrong; std::printf("      %s note %d is %.0f cents out\n", id.c_str(), note, cents); }
                    finished(note, 1.0f, 0.5, 0.6);
                    for (size_t i = 0; i < l.size(); ++i) { finite = finite && std::isfinite(l[i]) && std::isfinite(r[i]); top = std::max(top, std::max(std::fabs(l[i]), std::fabs(r[i]))); }
                }
                std::printf("      %s: furthest out of tune %.0f cents, loudest peak %.2f\n", id.c_str(), worst, top);
                check(wrong == 0, (id + " is in tune across its keys").c_str());
                check(finite && top < 1.0f && top > 0.03f, (id + " stays below full scale at its hardest").c_str());
                const int mid = std::clamp(60, low, high);
                finished(mid, 0.8f, 0.8, 11.0);
                check(rms(l, 10.0, 11.0) < 0.003 * rms(l, 0.3, 0.8) + 1e-6, (id + " is silent once its key is let go").c_str());
                if (inst->zones.front().loops[0].end > 0.0)
                {
                    int rough = 0;
                    for (const auto& z : inst->zones)
                    {
                        InstrumentShared sh; std::vector<float> a((size_t) (15 * sr), 0.0f), b(a.size(), 0.0f);
                        sh.noteOn(*inst, z.root, 0.6f, 0, (int64_t) (15 * sr), false);
                        for (size_t at = 0; at < a.size(); at += 256) sh.render(*inst, a.data() + at, b.data() + at, (int) std::min<size_t>(256, a.size() - at), sr);
                        double quiet = 1e9, loud = 0.0;
                        for (double t = 2.0; t < 14.5; t += 0.2) { const double e = rms(a, t, t + 0.3) + rms(b, t, t + 0.3); quiet = std::min(quiet, e); loud = std::max(loud, e); }
                        if (loud > 4.0 * quiet) { ++rough; std::printf("      %s: note %d swings %.1f dB while held\n", id.c_str(), z.root, 20.0 * std::log10(loud / quiet)); }
                    }
                    check(rough == 0, (id + " holds a note for 15 seconds at an even level").c_str());
                }
            }
            check(found >= 20, "the list of sounds has the sampled instruments in it");
        }
        {   // ---- one note at a time, sliding; the arpeggiator in time with the song; the strum under a chord ----
            const std::string home = std::string(MB_SOURCE_DIR) + "/resources/instruments/";
            auto song = [&](const Instrument& inst, const std::vector<NoteRT>& notes, const Arp& arp, double seconds, int block, bool running) {
                InstrumentShared sh; l.assign((size_t) (seconds * sr), 0.0f); r.assign(l.size(), 0.0f);
                for (size_t at = 0; at < l.size(); at += (size_t) block)
                {
                    const int n = (int) std::min<size_t>((size_t) block, l.size() - at);
                    sh.playNotes(inst, notes, arp, (int64_t) at, n, running, 24000.0, 0.0); sh.render(inst, l.data() + at, r.data() + at, n, sr);
                }
                int on = 0; for (auto& v : sh.voices) on += v.on; return on;
            };
            auto note = [&](double from, double to, int n) { return NoteRT { (int64_t) (from * sr), (int64_t) ((to - from) * sr), (uint8_t) n, 0.8f }; };
            const auto lead = Instrument::load(home + "glide-lead", sr, error), slap = Instrument::load(home + "fm-slap", sr, error), pluck = Instrument::load(home + "super-pluck", sr, error), strum = Instrument::load(home + "chords-strum", sr, error);
            check(lead && slap && pluck && strum, "the synths load");
            if (lead && slap && pluck && strum)
            {
                song(*lead, { note(0.0, 1.0, 60), note(1.0, 2.0, 67) }, Arp(), 2.0, 256, true);
                const double a = 1200.0 * std::log2(hzOf(l, 0.5, 0.95, 261.63) / 261.63), b = 1200.0 * std::log2(hzOf(l, 1.5, 1.95, 392.0) / 392.0);
                double jump = 0.0, usual = 0.0;
                for (size_t i = 1; i < l.size(); ++i) { const double d = std::fabs(l[i] - l[i - 1]); if (std::fabs((double) i - sr) < 480) jump = std::max(jump, d); else if (i > 9600) usual = std::max(usual, d); }
                std::printf("      glide lead: %.0f cents out before the slide, %.0f after; step at the slide %.4f, elsewhere %.4f\n", a, b, jump, usual);
                check(std::fabs(a) < 35 && std::fabs(b) < 35, "a lead slides to the next note and lands in tune");
                check(jump < 1.5 * usual, "the slide has no click");
                check(song(*slap, { note(0.0, 1.0, 36), note(0.5, 1.5, 40), note(1.0, 1.4, 43) }, Arp(), 1.2, 512, true) == 1, "a bass plays one note at a time");
                // A held A minor chord, one second in; the song runs at 120, so a sixteenth is 0.125 s.
                const std::vector<NoteRT> chord { note(1.0, 3.0, 57), note(1.0, 3.0, 60), note(1.0, 3.0, 64) };
                Arp arp; arp.pattern = Arp::Up;
                song(*pluck, chord, arp, 4.0, 256, true); const auto first = l;
                check(rms(first, 0.0, 0.99) == 0.0, "the arpeggiator waits for the chord");
                int right = 0; const int want[6] = { 57, 60, 64, 57, 60, 64 };
                for (int k = 0; k < 6; ++k)
                {
                    // Which chord note is newest: its own pitch stands out more than it did just before the step.
                    const double t = 1.0 + 0.125 * k; double best = 0.0; int heard = 0;
                    for (int n : { 57, 60, 64 })
                    {
                        const double f = 440.0 * std::pow(2.0, (n - 69) / 12.0);
                        auto level = [&](double from) { double c = 0, s = 0; const long a0 = (long) (from * sr); for (long i = 0; i < 4800; ++i) { const double w = 0.5 - 0.5 * std::cos(2 * M_PI * i / 4800.0); c += w * first[(size_t) (a0 + i)] * std::cos(2 * M_PI * f * i / sr); s += w * first[(size_t) (a0 + i)] * std::sin(2 * M_PI * f * i / sr); } return std::hypot(c, s); };
                        const double rise = level(t + 0.005) - (k ? level(t - 0.105) : 0.0); if (rise > best) { best = rise; heard = n; }
                    }
                    right += heard == want[k];
                }
                std::printf("      arpeggiator: %d of 6 steps are the note they should be\n", right);
                check(right == 6, "the arpeggiator plays the chord upwards on the sixteenths");
                check(rms(first, 3.7, 4.0) < 0.05 * rms(first, 1.0, 3.0), "it stops with the chord");
                for (int p = 1; p < Arp::kPatterns; ++p)
                {
                    arp.pattern = p; arp.octaves = 2; song(*pluck, chord, arp, 3.0, 256, true); const auto x = l; song(*pluck, chord, arp, 3.0, 441, true);
                    double off = 0.0; for (size_t i = 0; i < x.size(); ++i) off = std::max(off, (double) std::fabs(x[i] - l[i]));
                    check(rms(x, 1.0, 3.0) > 0.005 && off < 1e-3, ("pattern " + std::to_string(p) + " plays the same whatever the buffer").c_str());
                }
                {   // keys held on the keyboard while the song stands still
                    InstrumentShared sh; arp.pattern = Arp::Up; arp.octaves = 1; double heard = 0.0, late = 0.0; float a2[256], b2[256];
                    for (int k = 0; k < 600; ++k)
                    {
                        if (k == 100) { sh.push(60, 100); sh.push(64, 100); } if (k == 300) { sh.push(60, 0); sh.push(64, 0); }
                        std::fill(a2, a2 + 256, 0.0f); std::fill(b2, b2 + 256, 0.0f);
                        sh.playNotes(*pluck, {}, arp, 0, 256, false, 24000.0, 0.0); sh.render(*pluck, a2, b2, 256, sr);
                        for (float v : a2) (k < 101 || k > 560 ? late : heard) += v * v;
                    }
                    check(heard > 0.01 && late < 0.02 * heard, "held keys run the arpeggiator while the song is stopped, and letting go stops it");
                }
                song(*strum, chord, Arp(), 3.5, 256, true); const auto with = l;
                auto bare = std::make_shared<Instrument>(*strum); bare->strum.clear(); song(*bare, chord, Arp(), 3.5, 256, true);
                std::printf("      chords and strum: chord alone %.4f, with its strum %.4f\n", rms(l, 1.0, 2.5), rms(with, 1.0, 2.5));
                check(rms(with, 1.0, 2.5) > 1.1 * rms(l, 1.0, 2.5), "holding a chord strums it by itself");
            }
        }
        const auto pad = Instrument::makePad();
        play(*pad, 57, 0.8f, 2.0, 5.0, l, r);
        bool finite = true; float peak = 0.0f; for (float v : l) { finite = finite && std::isfinite(v); peak = std::max(peak, std::fabs(v)); }
        const double hz = hzOf(l, 1.0, 1.8, 220.0);
        std::printf("      pad: %.1f Hz (want 220), swell %.4f -> %.4f, tail %.6f, peak %.2f\n", hz, rms(l, 0.0, 0.05), rms(l, 1.0, 1.5), rms(l, 4.5, 5.0), peak);
        check(finite && peak < 1.0f, "the pad stays finite and below full scale on one note");
        check(std::abs(1200.0 * std::log2(hz / 220.0)) < 25.0, "the pad plays the right pitch");
        check(rms(l, 0.0, 0.05) < 0.3 * rms(l, 1.0, 1.5), "the pad swells in");
        check(rms(l, 4.5, 5.0) < 0.01 * rms(l, 1.0, 1.5), "the pad dies away after the key is let go");
        check(std::abs(rms(l, 1.0, 1.5) - rms(r, 1.0, 1.5)) < 0.3 * rms(l, 1.0, 1.5) && rms(l, 1.0, 1.5) > 0.0, "the pad is spread across both sides");
        {   // live notes: a key held from the keyboard rings until it is let go; the pedal keeps it ringing
            const auto inst = Instrument::load(std::string(MB_SOURCE_DIR) + "/resources/instruments/piano", sr, error);
            InstrumentShared sh; std::vector<float> bl(256), br(256);
            auto run = [&](double seconds) { double e = 0.0; long count = 0; for (long i = 0; i < (long) (seconds * sr); i += 256) { std::fill(bl.begin(), bl.end(), 0.0f); std::fill(br.begin(), br.end(), 0.0f); sh.takeLive(*inst); sh.render(*inst, bl.data(), br.data(), 256, sr); for (float v : bl) { e += v * v; ++count; } } return std::sqrt(e / (double) count); };
            sh.push(60, 100); const double on = run(0.5);
            sh.push(60, 0); run(1.5); const double off = run(0.2);
            sh.push(255, 1); sh.push(60, 100); run(0.3); sh.push(60, 0); run(1.0); const double pedalled = run(0.2);
            sh.push(255, 0); run(1.5); const double pedalUp = run(0.2);
            std::printf("      live: held %.4f, let go %.6f, let go with the pedal down %.4f, pedal up %.6f\n", on, off, pedalled, pedalUp);
            check(on > 0.005 && off < on * 0.01, "a key played live sounds, and stops when let go");
            check(pedalled > on * 0.05 && pedalUp < on * 0.01, "the sustain pedal keeps notes ringing until it comes up");
        }

        // ---- a take played on the keys becomes notes ----
        {
            using musicbrew::PlayedKey;
            auto notes = musicbrew::notesFromKeys({ { 0.0, 60, 100 }, { 1.0, 60, 0 }, { 1.0, 64, 50 }, { 1.5, 64, 90 }, { 2.0, 64, 0 }, { 3.0, 67, 80 } }, 4.0);
            check(notes.size() == 4, "four key presses make four notes");
            if (notes.size() == 4)
            {
                check(notes[0].pitch == 60 && std::abs(notes[0].beat) < 1e-9 && std::abs(notes[0].length - 1.0) < 1e-9, "a note lasts from the key going down to it coming up");
                check(std::abs(notes[0].velocity - 100.0f / 127.0f) < 1e-6f, "how hard the key was hit is kept");
                check(std::abs(notes[1].length - 0.5) < 1e-9 && std::abs(notes[2].beat - 1.5) < 1e-9, "a key struck again ends its earlier note there");
                check(notes[3].pitch == 67 && std::abs(notes[3].length - 1.0) < 1e-9, "a key still held when the take stops ends with it");
            }
            notes = musicbrew::notesFromKeys({ { 0.0, 255, 1 }, { 0.5, 60, 100 }, { 1.0, 60, 0 }, { 1.5, 62, 100 }, { 3.0, 255, 0 }, { 3.5, 62, 0 } }, 4.0);
            check(notes.size() == 2 && std::abs(notes[0].length - 2.5) < 1e-9, "a key let go with the pedal down lasts until the pedal comes up");
            check(notes.size() == 2 && std::abs(notes[1].length - 2.0) < 1e-9, "a key still held when the pedal comes up lasts until it is let go");
        }

        // ---- notes written on a track play in the song, in time with the tempo ----
        {
            musicbrew::Session song;
            song.tempo = 120.0;
            musicbrew::Track t;
            t.kind = "instrument"; t.instrument = musicbrew::Instrument::makePad(); t.synth = std::make_shared<musicbrew::InstrumentShared>();
            musicbrew::NoteRegion r;
            r.startBeat = 4.0; r.lengthBeats = 4.0;
            r.notes = { { 0.0, 1.0, 60, 0.8f }, { 2.0, 4.0, 64, 0.8f }, { 6.0, 1.0, 67, 0.8f }, { -1.0, 1.0, 55, 0.8f } };
            t.noteRegions.push_back(r);
            song.tracks.push_back(t);
            std::unique_ptr<musicbrew::Snapshot> snap(song.makeSnapshot(sr));
            const auto& made = snap->tracks[0].notes;
            check(made.size() == 2, "only the notes inside a clip's edges are played");
            if (made.size() == 2)
            {
                check(made[0].start == (int64_t) (4.0 * 0.5 * sr) && made[0].length == (int64_t) (0.5 * sr), "a note starts and ends on its beats");
                check(made[1].start == (int64_t) (6.0 * 0.5 * sr) && made[1].length == (int64_t) (2.0 * 0.5 * sr), "a note running past the end of its clip stops there");
            }
            song.tempo = 60.0;
            std::unique_ptr<musicbrew::Snapshot> slow(song.makeSnapshot(sr));
            check(slow->tracks[0].notes.size() == 2 && slow->tracks[0].notes[0].start == (int64_t) (4.0 * sr), "notes follow the tempo");
            song.tracks[0].noteRegions[0].startBeat = 100.0;
            check(song.lengthBeats(sr) >= 104.0, "the song is as long as its last notes");
        }
    }

    {   // ---- kit pieces per section ----
        const uint8_t all = 0x1f;                     // every drum, the percussion off
        const uint8_t snare = 1u << BusSnare, perc = 1u << BusPercussion;
        uint8_t on = all;
        std::vector<SectionKit> secs(3);              // intro, verse, chorus
        toggleKitPiece(on, secs, 0, BusSnare);
        check(!(secs[0].plays(on) & snare) && (secs[1].plays(on) & snare) && (secs[2].plays(on) & snare) && (on & snare), "switching the snare off in one section leaves it in the others");
        toggleKitPiece(on, secs, 1, BusSnare); toggleKitPiece(on, secs, 2, BusSnare);
        check(!(on & snare) && secs[0] == SectionKit {} && secs[1] == SectionKit {} && secs[2] == SectionKit {}, "off in every section, it is off for the whole track (so the kit mixer mutes it)");
        toggleKitPiece(on, secs, 2, BusSnare);
        check((on & snare) && !(secs[0].plays(on) & snare) && !(secs[1].plays(on) & snare) && (secs[2].plays(on) & snare), "back on in one section only: the track has it, the other sections leave it out");
        toggleKitPiece(on, secs, -1, BusSnare);
        check(!(on & snare) && !(secs[2].plays(on) & snare) && secs[2] == SectionKit {}, "the whole-track switch sets every section alike");
        toggleKitPiece(on, secs, 1, BusPercussion);
        check((on & perc) && (secs[1].plays(on) & perc) && !(secs[0].plays(on) & perc) && !(secs[2].plays(on) & perc), "the drummer's percussion can play in one section only");
        std::vector<SectionKit> split { secs[0], secs[1], secs[1], secs[2] };   // a section cut in two keeps its pieces in both halves
        settleKit(on, split);
        check((split[1].plays(on) & perc) && (split[2].plays(on) & perc) && !(split[3].plays(on) & perc), "a split section keeps its kit pieces in both halves");
        split.erase(split.begin()); split.erase(split.begin() + 2);              // only the two percussion sections are left
        settleKit(on, split);
        check((on & perc) && split[0] == SectionKit {} && split[1] == SectionKit {}, "when every section left plays a piece, the sections no longer need their own say");
    }

    {   // ---- an instrument plugin is handed the notes as MIDI, on their samples ----
        struct Recorder : PluginInstrument
        {
            struct Got { int64_t at; uint8_t a, b, c; };
            std::vector<Got> got;
            int64_t done = 0;
            void play(const Event* ev, int count, float* l, float* r, int n) noexcept override
            {
                for (int i = 0; i < count; ++i) got.push_back({ done + ev[i].frame, ev[i].bytes[0], ev[i].bytes[1], ev[i].bytes[2] });
                for (int i = 0; i < n; ++i) { l[i] += 0.1f; r[i] += 0.1f; }
                done += n;
            }
            bool has(int64_t at, uint8_t a, uint8_t b) const { for (const auto& g : got) if (g.at == at && g.a == a && g.b == b) return true; return false; }
            int index(int64_t at, uint8_t a, uint8_t b) const { for (size_t i = 0; i < got.size(); ++i) if (got[i].at == at && got[i].a == a && got[i].b == b) return (int) i; return -1; }
        };
        auto rec = std::make_shared<Recorder>();
        Engine e; e.prepare(sr); e.setMetronome(false); e.setVolume(1.0f);
        Session s; s.tempo = 120.0;                  // 24000 samples a beat
        Track t;
        t.kind = "instrument"; t.instrumentId = "plugin"; t.instrument = Instrument::makeExternal("Recorder");
        t.synth = std::make_shared<InstrumentShared>(); t.player = rec;
        NoteRegion r; r.startBeat = 0.0; r.lengthBeats = 8.0;
        r.notes = { { 0.0, 1.0, 60, 0.8f }, { 2.0, 1.0, 64, 1.0f }, { 2.5, 0.25, 64, 0.5f }, { 7.5, 4.0, 67, 0.5f } };
        t.noteRegions.push_back(r);
        s.tracks.push_back(t);
        e.publish(s.makeSnapshot(sr));
        e.setPlaying(true);
        run(e, L, R, (int) (5.0 * sr));               // 10 beats, in blocks that do not line up with the beats
        check(rec->has(0, 0x90, 60) && rec->has(24000, 0x80, 60), "a written note starts and is let go on its samples");
        check(!rec->got.empty() && rec->got[0].c == 102, "its velocity is how hard it was played (0.8 is 102)");
        const int offFirst = rec->index(60000, 0x80, 64), onAgain = rec->index(60000, 0x90, 64);
        check(rec->has(48000, 0x90, 64) && offFirst >= 0 && onAgain > offFirst && rec->has(66000, 0x80, 64), "the same key again: the sounding note is let go just before it starts again");
        check(rec->has(180000, 0x90, 67) && rec->has(192000, 0x80, 67), "a note running past the end of its clip is let go there");
        bool ordered = true;
        for (size_t i = 1; i < rec->got.size(); ++i) ordered = ordered && rec->got[i].at >= rec->got[i - 1].at;
        check(ordered && rec->got.size() == 8, "the plugin gets the events in order, and nothing more");
        check(std::fabs(L[1000]) > 0.01f && std::fabs(L[200000]) > 0.01f, "what the plugin plays is heard");

        // Stopping lets go of what is sounding; the keyboard plays it while stopped; muting stops every note.
        rec->got.clear(); rec->done = 0;
        e.rewind(); run(e, L, R, 12000);              // half-way through the first note
        e.setPlaying(false); run(e, L, R, 512);
        check(rec->has(12000, 0x80, 60), "stopping the song lets go of the written note that was sounding");
        rec->got.clear();
        t.synth->push(62, 100); t.synth->push(255, 1); t.synth->push(62, 0);
        run(e, L, R, 256);
        check(rec->got.size() == 3 && rec->got[0].a == 0x90 && rec->got[0].b == 62 && rec->got[1].a == 0xB0 && rec->got[1].b == 64 && rec->got[1].c == 127 && rec->got[2].a == 0x80,
              "keys and the pedal from the keyboard reach the plugin while the song is stopped, in the order they were played");
        rec->got.clear();
        s.tracks[0].shared->mute.store(true); run(e, L, R, (int) sr);
        s.tracks[0].shared->mute.store(false); run(e, L, R, 256);
        bool allOff = false;
        for (const auto& g : rec->got) allOff = allOff || (g.a == 0xB0 && g.b == 123);
        check(allOff, "after a mute the plugin is told to stop every note");
    }

    {   // ---- MIDI files ----
        std::vector<uint8_t> f;
        auto bytes = [&](std::initializer_list<int> b) { for (int x : b) f.push_back((uint8_t) x); };
        auto be32 = [&](uint32_t v) { bytes({ (int) (v >> 24), (int) (v >> 16 & 255), (int) (v >> 8 & 255), (int) (v & 255) }); };
        auto track = [&](std::initializer_list<int> events) { bytes({ 'M', 'T', 'r', 'k' }); be32((uint32_t) events.size() + 4); bytes(events); bytes({ 0, 0xFF, 0x2F, 0 }); };
        bytes({ 'M', 'T', 'h', 'd' }); be32(6); bytes({ 0, 1, 0, 3, 0x01, 0xE0 });        // format 1, three tracks, 480 ticks a beat
        track({ 0, 0xFF, 0x51, 3, 0x09, 0x89, 0x68 });                                   // 625000 us a beat: 96 BPM
        track({ 0, 0xFF, 0x03, 4, 'L', 'o', 'w', 'z', 0, 0xC1, 33,                       // "Lowz", a bass program
                0, 0x91, 40, 100, 0x83, 0x60, 40, 0 });                                  // running status: a note let go 480 ticks later
        track({ 0, 0x92, 60, 64, 0, 0xB2, 64, 127, 0x81, 0x70, 0x82, 60, 0,               // a key let go after half a beat, the pedal down
                0x85, 0x50, 0xB2, 64, 0 });                                              // the pedal up at beat 2
        MidiSong song; std::string error;
        const bool read = readMidi(f.data(), f.size(), song, error);
        check(read && std::fabs(song.tempo - 96.0) < 0.01 && song.parts.size() == 2, "a MIDI file gives its tempo and one part per instrument");
        if (read && song.parts.size() == 2)
        {
            const auto& bass = song.parts[0];
            check(bass.name == "Lowz" && std::string(bass.sound()) == "bass" && bass.notes.size() == 1 && std::fabs(bass.notes[0].length - 1.0) < 1e-9 && bass.notes[0].pitch == 40,
                  "a named track keeps its name; its program picks the bass; running status is read");
            const auto& keys = song.parts[1];
            check(keys.name == "Part 2" && std::string(keys.sound()) == "piano" && keys.notes.size() == 1 && std::fabs(keys.notes[0].length - 2.0) < 1e-9 && keys.lengthBeats == 4.0,
                  "the sustain pedal is written into the notes; a part's clip runs to the end of its bar");
        }
        check(!readMidi(f.data(), 20, song, error) && !error.empty(), "a file cut short says so");
        const uint8_t wav[] = { 'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E', 0, 0, 0, 0 };
        check(!readMidi(wav, sizeof wav, song, error) && error == "This is not a MIDI file.", "a file that is not MIDI is turned away");
    }

    {   // chords: the key they suggest, every progression in every key, and hearing one while the song stands still
        const Chords minor { { 0, 4, 9, kMin }, { 4, 4, 5, kMaj }, { 8, 4, 0, kMaj }, { 12, 4, 7, kMaj } }, major { { 0, 4, 0, kMaj }, { 4, 4, 7, kMaj }, { 8, 4, 9, kMin }, { 12, 4, 5, kMaj } };
        check(keyOfChords(minor).root == 9 && keyOfChords(minor).minor && keyOfChords(major).root == 0 && !keyOfChords(major).minor, "Am F C G is in A minor, C G Am F in C major");
        bool fine = progressions().size() > 90;
        for (const auto& p : progressions()) for (int k = 0; k < 24; ++k)
        {
            double at = 0.0;
            for (const auto& c : inKey(p, { k / 2, k % 2 == 1 })) { fine = fine && std::fabs(c.beat - at) < 1e-9 && c.root >= 0 && c.root < 12 && c.kind >= 0 && c.kind < kChordKinds; at = c.end(); }
            fine = fine && at == 4.0 * (double) p.bars.size();
        }
        check(fine, "every ready-made progression fits every key, bar by bar");
        bool right = true; int most = 0;
        for (const auto& p : progressions()) for (int k = 0; k < 24; ++k) for (int style = 0; style < kChordStyles; ++style)
        {
            const Chords line = inKey(p, { k / 2, k % 2 == 1 });
            const auto notes = chordsAsNotes(line, style);
            for (const auto& c : line)
            {
                std::set<int> got, want; for (int i = 0; i < chordKind(c.kind).count; ++i) want.insert((c.root + chordKind(c.kind).steps[(size_t) i]) % 12);
                for (const auto& n : notes) if (n.beat >= c.beat - 1e-6 && n.beat < c.end() - 1e-6) { got.insert(n.pitch % 12); right = right && want.count(n.pitch % 12) && n.beat + n.length <= c.end() && n.pitch >= 28 && n.pitch <= 84; }
                right = right && (style == kBassNotes ? got == std::set<int> { c.root } : got == want);
            }
            std::vector<int> hand; for (const auto& c : line) { const auto v = nearVoicing(c, hand); if (!hand.empty()) most = std::max(most, std::abs(v.front() - hand.front())); hand = v; }
        }
        std::printf("      the hand moves at most %d semitones\n", most);
        check(right && most <= 9, "as notes, every chord has its own notes and no others, and none runs into the next");
        const double sr = 48000.0; Engine e; e.prepare(sr); Session s; s.chordVoice = Instrument::makePad(); s.chordKeys = std::make_shared<InstrumentShared>();
        e.setMetronome(false); e.publish(s.makeSnapshot(sr));
        auto loud = [&](int blocks) { float l[512], r[512], pk = 0.0f; for (int i = 0; i < blocks; ++i) { e.process(l, r, 512); for (float v : l) pk = std::max(pk, std::fabs(v)); } return pk; };
        const float before = loud(20);
        for (int n : chordNotes(0, kMaj7)) s.chordKeys->push((uint8_t) n, 78);
        const float during = loud(90);
        for (int n : chordNotes(0, kMaj7)) s.chordKeys->push((uint8_t) n, 0);
        loud(900); const float after = loud(20);
        check(before == 0.0f && during > 0.01f && during < 1.0f && after == 0.0f, "a chord is heard with the song stopped, and dies away when it is let go");
    }

    std::printf(failures ? "%d FAILED\n" : "all passed\n", failures);
    return failures ? 1 : 0;
}
