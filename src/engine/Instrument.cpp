// MusicBrew - see Instrument.hpp
#include "Instrument.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <map>
#include <sstream>

namespace musicbrew
{

static std::atomic<uint64_t> nextInstrumentId { 1 };

std::shared_ptr<const Instrument> Instrument::load(const std::string& folder, double engineRate, std::string& error)
{
    std::ifstream in(folder + "/instrument.txt");
    if (!in) { error = "No instrument.txt in " + folder; return nullptr; }
    auto inst = std::make_shared<Instrument>();
    inst->id = nextInstrumentId++;
    std::map<int, Zone> zones;
    std::string line;
    while (std::getline(in, line))
    {
        std::istringstream row(line);
        std::string key; row >> key;
        if (key == "name") { std::getline(row >> std::ws, inst->name); }
        else if (key == "release") row >> inst->release;
        else if (key == "zone")
        {
            int root = 60, layer = 0; float gain = 1.0f; std::string file;
            row >> root >> layer >> gain; std::getline(row >> std::ws, file);
            auto clip = AudioClip::load(folder + "/" + file, engineRate, error);
            if (!clip) return nullptr;
            Zone& z = zones[root];
            z.root = root;
            if ((int) z.layers.size() <= layer) { z.layers.resize((size_t) layer + 1); z.gains.resize((size_t) layer + 1, 1.0f); }
            z.layers[(size_t) layer] = clip; z.gains[(size_t) layer] = gain;
        }
    }
    for (auto& [root, z] : zones)
    {
        for (const auto& l : z.layers) if (!l) { error = "A layer is missing for note " + std::to_string(root) + " in " + folder; return nullptr; }
        inst->zones.push_back(std::move(z));
    }
    if (inst->zones.empty()) { error = "No samples in " + folder; return nullptr; }
    return inst;
}

std::shared_ptr<const Instrument> Instrument::makePad()
{
    auto inst = std::make_shared<Instrument>();
    inst->id = nextInstrumentId++;
    inst->name = "Pad"; inst->pad = true; inst->release = 0.9;
    return inst;
}

void InstrumentShared::noteOn(const Instrument& inst, int note, float velocity, int delay, int64_t length, bool live) noexcept
{
    if (instrumentId != inst.id) { silence(); instrumentId = inst.id; }      // the old instrument's samples may be gone
    note = std::clamp(note, 0, 127); velocity = std::clamp(velocity, 0.0f, 1.0f);
    // The same key again: the note already sounding dies away quickly under the new one, as a real string would.
    for (auto& v : voices) if (v.on && v.note == note && !v.releasing) { v.releasing = true; v.left = -1; v.pedalHeld = false; }
    Voice* use = nullptr;
    for (auto& v : voices) if (!v.on) { use = &v; break; }
    if (use == nullptr)            // all busy: take over the oldest
    {
        use = &voices[0];
        for (auto& v : voices) if ((int32_t) (v.born - use->born) < 0) use = &v;
    }
    Voice& v = *use;
    v = Voice();
    v.on = true; v.note = (uint8_t) note; v.delay = std::max(0, delay); v.left = length; v.live = live; v.born = counter++;
    const float loud = 0.12f + 0.88f * velocity * velocity;        // how hard the key was hit
    if (inst.pad)
    {
        v.hz = 440.0 * std::pow(2.0, (note - 69) / 12.0);
        v.gain = 0.16f * (0.35f + 0.65f * velocity);
        v.env = 0.0f;                                               // the pad swells in
        v.phase[0] = 0.13 * (double) (v.born % 7); v.phase[1] = 0.61; v.phase[2] = 0.29;
        return;
    }
    // The nearest sampled note, read faster or slower to reach this one.
    const Instrument::Zone* zone = &inst.zones.front();
    for (const auto& z : inst.zones) if (std::abs(z.root - note) < std::abs(zone->root - note)) zone = &z;
    const size_t layer = zone->layers.size() > 1 && velocity > 0.62f ? zone->layers.size() - 1 : 0;
    v.clip = zone->layers[layer].get();
    v.step = std::pow(2.0, (note - zone->root) / 12.0);
    v.gain = loud * zone->gains[layer];
}

void InstrumentShared::noteOff(int note) noexcept
{
    for (auto& v : voices)
        if (v.on && v.live && v.note == note && !v.releasing && !v.pedalHeld) { if (pedal) v.pedalHeld = true; else v.releasing = true; }
}

void InstrumentShared::releaseWritten() noexcept
{
    for (auto& v : voices) if (v.on && !v.live) v.releasing = true;
}

void InstrumentShared::takeLive(const Instrument& inst) noexcept
{
    uint32_t r = readAt.load(std::memory_order_relaxed);
    const uint32_t w = writeAt.load(std::memory_order_acquire);
    for (; r != w; ++r)
    {
        const int note = queue[r % kQueue] >> 8, velocity = queue[r % kQueue] & 0xff;
        if (note == 255)
        {
            pedal = velocity > 0;
            if (!pedal) for (auto& v : voices) if (v.on && v.pedalHeld) { v.pedalHeld = false; v.releasing = true; }
        }
        else if (velocity > 0) noteOn(inst, note, (float) velocity / 127.0f, 0, -1, true);
        else noteOff(note);
    }
    readAt.store(r, std::memory_order_release);
}

// A sawtooth with its corners rounded just enough not to alias (polyBLEP).
static inline float saw(double phase, double dt) noexcept
{
    double x = 2.0 * phase - 1.0;
    if (phase < dt) { const double t = phase / dt; x -= t + t - t * t - 1.0; }
    else if (phase > 1.0 - dt) { const double t = (phase - 1.0) / dt; x -= t * t + t + t + 1.0; }
    return (float) x;
}

void InstrumentShared::render(const Instrument& inst, float* left, float* right, int n, double sampleRate) noexcept
{
    if (instrumentId != inst.id) { silence(); instrumentId = inst.id; }      // the old instrument's samples may be gone
    const float releaseK = (float) std::exp(-1.0 / (std::max(0.01, inst.release) * 0.35 * sampleRate));    // dies away over about `release` seconds
    float pk = 0.0f;
    for (auto& v : voices)
    {
        if (!v.on) continue;
        int i = std::min(v.delay, n);
        v.delay -= i;
        if (inst.pad)
        {
            // Three slightly detuned sawtooths, the outer two leaning left and right, through a soft low-pass.
            static const double detune[3] = { 1.0, 1.0045, 0.9957 };
            const double dt[3] = { v.hz * detune[0] / sampleRate, v.hz * detune[1] / sampleRate, v.hz * detune[2] / sampleRate };
            const float cutoff = (float) std::clamp(900.0 + 2.2 * v.hz, 200.0, 0.4 * sampleRate);
            const float k = 1.0f - (float) std::exp(-2.0 * M_PI * cutoff / sampleRate);
            const float attackK = (float) (1.0 / (0.22 * sampleRate)), padRelease = (float) std::exp(-1.0 / (inst.release * 0.35 * sampleRate));
            for (; i < n; ++i)
            {
                if (v.left == 0) v.releasing = true; else if (v.left > 0) --v.left;
                if (v.releasing) { v.env *= padRelease; if (v.env < 1e-4f) { v.on = false; break; } }
                else if (v.attack < 1.0f) { v.attack = std::min(1.0f, v.attack + attackK); v.env = v.attack * v.attack; }
                float s[3];
                for (int o = 0; o < 3; ++o) { s[o] = saw(v.phase[o], dt[o]); v.phase[o] += dt[o]; if (v.phase[o] >= 1.0) v.phase[o] -= 1.0; }
                v.lowL += k * (0.5f * s[0] + 0.75f * s[1] + 0.25f * s[2] - v.lowL);
                v.lowR += k * (0.5f * s[0] + 0.25f * s[1] + 0.75f * s[2] - v.lowR);
                const float g = v.gain * v.env;
                left[i] += v.lowL * g; right[i] += v.lowR * g;
                pk = std::fmax(pk, std::fabs(v.lowL * g));
            }
            continue;
        }
        const float* sl = v.clip->left.data();
        const float* sr = v.clip->right.empty() ? sl : v.clip->right.data();
        const double last = (double) v.clip->frames() - 2.0;
        for (; i < n; ++i)
        {
            if (v.at >= last) { v.on = false; break; }
            if (v.left == 0) { if (pedal && v.live) v.pedalHeld = true; else v.releasing = true; v.left = -1; } else if (v.left > 0) --v.left;
            if (v.releasing) { v.env *= releaseK; if (v.env < 1e-4f) { v.on = false; break; } }
            const long p = (long) v.at; const float f = (float) (v.at - (double) p);
            const float g = v.gain * v.env;
            const float l = (sl[p] + f * (sl[p + 1] - sl[p])) * g, r = (sr[p] + f * (sr[p + 1] - sr[p])) * g;
            left[i] += l; right[i] += r;
            pk = std::fmax(pk, std::fmax(std::fabs(l), std::fabs(r)));
            v.at += v.step;
        }
    }
    float old = peak.load(std::memory_order_relaxed);
    while (pk > old && !peak.compare_exchange_weak(old, pk, std::memory_order_relaxed)) {}
}

} // namespace musicbrew
