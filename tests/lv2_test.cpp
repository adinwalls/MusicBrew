// MusicBrew's plugin host with a real LV2 instrument: tests/lv2/test-synth (built next to this test) is found among
// the instruments and not the effects, loads as an instrument, plays the notes it is handed on the right samples
// and at the right pitch, stops when they are let go, and keeps its settings through a save.
#include "../src/plugins/Lv2Host.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

using namespace musicbrew;

static int failures = 0;
static void check(bool ok, const char* what) { std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what); if (!ok) ++failures; }

int main()
{
    setenv("LV2_PATH", MB_TEST_LV2_DIR, 1);       // only the test plugin, before the host first looks
    const std::string uri = "urn:musicbrew:test-synth";
    bool listed = false, asEffect = false;
    for (const auto& p : Lv2Insert::available(true)) listed = listed || (p.uri == uri && p.instrument && p.name == "MusicBrew Test Synth");
    for (const auto& p : Lv2Insert::available(false)) asEffect = asEffect || p.uri == uri;
    check(listed, "the test synth is listed among the instruments");
    check(!asEffect, "and not among the effects");

    std::string error;
    check(Lv2Insert::create(uri, 48000.0, error, false) == nullptr && !error.empty(), "it cannot be put in an effect slot");
    error.clear();
    auto synth = Lv2Insert::create(uri, 48000.0, error, true);
    check(synth != nullptr, "it loads as an instrument");
    if (!synth) { std::printf("      %s\n", error.c_str()); std::printf("%d FAILED\n", failures + 1); return 1; }
    check(synth->knobs().size() == 1 && synth->knobs()[0].name == "Level", "its one control shows as a knob");

    // A4 from sample 1000 of the first block to sample 3000 of the third; blocks of 4096 and one of 8192 (split inside the host).
    const double sr = 48000.0;
    std::vector<float> L(4096 * 2 + 8192, 0.0f), R(L.size(), 0.0f);
    PluginInstrument::Event on; on.frame = 1000; on.bytes[0] = 0x90; on.bytes[1] = 69; on.bytes[2] = 127;
    PluginInstrument::Event off; off.frame = 3000; off.bytes[0] = 0x80; off.bytes[1] = 69; off.bytes[2] = 0;
    synth->play(&on, 1, L.data(), R.data(), 4096);
    synth->play(nullptr, 0, L.data() + 4096, R.data() + 4096, 4096);
    synth->play(&off, 1, L.data() + 8192, R.data() + 8192, 8192);
    float before = 0.0f, during = 0.0f, after = 0.0f;
    for (int i = 0; i < 1000; ++i) before = std::max(before, std::fabs(L[(size_t) i]));
    for (int i = 1000; i < 8192 + 3000; ++i) during = std::max(during, std::fabs(L[(size_t) i]));
    for (size_t i = 8192 + 3000; i < L.size(); ++i) after = std::max(after, std::fabs(L[i]));
    check(before == 0.0f && L[1001] != 0.0f, "the note starts on its sample");
    check(std::fabs(during - 0.5f) < 0.01f, "at the Level control's 0.5, a key hit hard plays at 0.5");
    check(after == 0.0f, "letting go stops it on its sample");
    int crossings = 0;
    for (int i = 1001; i < 1000 + 48000 / 10 && i + 1 < 8192 + 3000; ++i) if (L[(size_t) i] < 0.0f && L[(size_t) i + 1] >= 0.0f) ++crossings;
    check(crossings >= 43 && crossings <= 45, "A4 plays at 440 Hz (44 cycles in a tenth of a second)");
    bool same = true;
    for (size_t i = 0; i < L.size(); ++i) same = same && L[i] == R[i];
    check(same, "both outputs are used");

    // Adds to what is already there, as the engine expects.
    std::vector<float> l(256, 0.25f), r(256, 0.25f);
    synth->play(nullptr, 0, l.data(), r.data(), 256);
    check(l[100] == 0.25f && r[100] == 0.25f, "silence adds nothing");

    synth->setParam(0, 0.2f);
    const std::string saved = synth->saveState();
    auto again = Lv2Insert::create(uri, sr, error, true);
    check(again && !saved.empty() && again->loadState(saved) && std::fabs(again->param(0) - 0.2f) < 1e-6f, "its settings come back from a saved song");

    std::printf(failures ? "%d FAILED\n" : "all passed\n", failures);
    return failures ? 1 : 0;
}
