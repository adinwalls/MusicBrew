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
    std::string line, samples = folder;
    bool mono = false;
    auto read = [&](std::istream& in, auto& self) -> bool {
        while (std::getline(in, line))
        {
            std::istringstream row(line);
            std::string key; row >> key;
            if (key == "name") { std::getline(row >> std::ws, inst->name); }
            else if (key == "release") row >> inst->release;
            else if (key == "attack") row >> inst->attack;
            else if (key == "mono") mono = true;
            else if (key == "finish")          // finish drive 0.2 low 1.5 ...: what is not named stays off
            {
                Finish& f = inst->finish; f.on = true;
                std::string what; float v = 0.0f;
                while (row >> what >> v)
                    (what == "level" ? f.level : what == "out" ? f.out : what == "lowcut" ? f.lowCut : what == "drive" ? f.drive : what == "low" ? f.low : what == "high" ? f.high
                     : what == "chorus" ? f.chorus : what == "chorusHz" ? f.chorusHz : what == "comp" ? f.comp : what == "tremolo" ? f.tremolo : what == "tremoloHz" ? f.tremoloHz
                     : what == "spin" ? f.spin : what == "spinHz" ? f.spinHz : what == "dark" ? f.dark : what == "opens" ? f.opens : f.tape) = v;
            }
            else if (key == "steep") inst->finish.steep = true;
            else if (key == "space") row >> inst->space.preset >> inst->space.mix >> inst->space.echoSync >> inst->space.echo;
            else if (key == "samples")         // the recordings are in another folder, which several sounds may share
            {
                std::string from; std::getline(row >> std::ws, from);
                samples = folder + "/../" + from;
                std::ifstream more(samples + "/samples.txt");
                if (!more) { error = "No samples.txt in " + samples; return false; }
                if (!self(more, self)) return false;
            }
            else if (key == "loop")
            {
                int root = 60, layer = 0; double a = 0.0, b = 0.0;
                row >> root >> layer >> a >> b;
                Zone& z = zones[root];
                if (layer >= 0 && layer < (int) z.layers.size() && z.layers[(size_t) layer] && b > a)
                {
                    const double k = engineRate / 48000.0;       // the loops are given at the rate the files are stored in
                    z.loops.resize(z.layers.size());
                    z.loops[(size_t) layer] = { a * k, std::min(b * k, (double) z.layers[(size_t) layer]->frames() - 3.0) };
                }
            }
            else if (key == "zone")
            {
                int root = 60, layer = 0; float gain = 1.0f; std::string file;
                row >> root >> layer >> gain; std::getline(row >> std::ws, file);
                auto clip = AudioClip::load(samples + "/" + file, engineRate, error, mono);
                if (!clip) return false;
                Zone& z = zones[root];
                z.root = root;
                if ((int) z.layers.size() <= layer) { z.layers.resize((size_t) layer + 1); z.gains.resize((size_t) layer + 1, 1.0f); }
                z.layers[(size_t) layer] = clip; z.gains[(size_t) layer] = gain;
            }
        }
        return true;
    };
    if (!read(in, read)) return nullptr;
    for (auto& [root, z] : zones)
    {
        z.loops.resize(z.layers.size());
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

std::shared_ptr<const Instrument> Instrument::makeExternal(const std::string& name)
{
    auto inst = std::make_shared<Instrument>();
    inst->id = nextInstrumentId++;
    inst->name = name; inst->external = true;
    return inst;
}

void InstrumentShared::noteOn(const Instrument& inst, int note, float velocity, int delay, int64_t length, bool live) noexcept
{
    if (instrumentId != inst.id) { silence(); instrumentId = inst.id; }      // the old instrument's samples may be gone
    if (inst.external || (!inst.pad && inst.zones.empty())) return;       // nothing here to play: a plugin makes this sound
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
    v.loopStart = zone->loops[layer].start; v.loopEnd = zone->loops[layer].end;
    v.attack = inst.attack > 0.0 ? 0.0f : 1.0f;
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

int InstrumentShared::midiFor(const std::vector<NoteRT>& notes, int64_t pos, int n, bool running, PluginInstrument::Event* out, int max) noexcept
{
    int count = 0;
    auto add = [&](uint32_t frame, uint8_t a, uint8_t b, uint8_t c) {
        if (count < max) { out[count].frame = frame; out[count].bytes[0] = a; out[count].bytes[1] = b; out[count].bytes[2] = c; ++count; }
    };
    // Stopped, moved, or silenced: the written notes still sounding are let go at once.
    if (!running || pos != expect || letGoAll)
    {
        for (int i = 0; i < heldCount; ++i) add(0, 0x80, held[i].note, 0);
        heldCount = 0;
    }
    if (letGoAll)                  // and every note the plugin may still be holding, the pedal too
    {
        add(0, 0xB0, 64, 0); add(0, 0xB0, 123, 0);
        pedal = false; letGoAll = false;
    }
    expect = running ? pos + n : -1;

    // What the keyboard sent, in the order it was played.
    uint32_t r = readAt.load(std::memory_order_relaxed);
    const uint32_t w = writeAt.load(std::memory_order_acquire);
    for (; r != w; ++r)
    {
        const int note = queue[r % kQueue] >> 8, velocity = queue[r % kQueue] & 0xff;
        if (note == 255) { pedal = velocity > 0; add(0, 0xB0, 64, pedal ? 127 : 0); }
        else if (note < 128) add(0, velocity > 0 ? 0x90 : 0x80, (uint8_t) note, (uint8_t) std::min(velocity, 127));
    }
    readAt.store(r, std::memory_order_release);
    if (!running) return count;

    // The written notes. Before each new note, those that end by then are let go (the same key too, so it can sound again).
    const int64_t blockEnd = pos + n;
    auto letGoUntil = [&](int64_t until, int onlyNote) {
        // In order of when they end, so the events stay in time order.
        for (;;)
        {
            int pick = -1;
            for (int i = 0; i < heldCount; ++i)
                if ((held[i].end <= until || held[i].note == onlyNote) && (pick < 0 || held[i].end < held[pick].end)) pick = i;
            if (pick < 0) return;
            const int64_t at = std::clamp<int64_t>(held[pick].end, pos, until);
            add((uint32_t) (at - pos), 0x80, held[pick].note, 0);
            held[pick] = held[--heldCount];
        }
    };
    auto it = std::lower_bound(notes.begin(), notes.end(), pos, [](const NoteRT& h, int64_t p) { return h.start < p; });
    for (; it != notes.end() && it->start < blockEnd; ++it)
    {
        letGoUntil(it->start, it->note);
        if (heldCount >= kHeld) continue;            // far too many at once: this one is not played
        const uint8_t velocity = (uint8_t) std::clamp((int) std::lround(it->velocity * 127.0f), 1, 127);
        add((uint32_t) (it->start - pos), 0x90, it->note, velocity);
        held[heldCount++] = { it->start + std::max<int64_t>(1, it->length), it->note };
    }
    letGoUntil(blockEnd - 1, -1);
    return count;
}

void InstrumentShared::render(const Instrument& inst, float* left, float* right, int n, double sampleRate) noexcept
{
    if (instrumentId != inst.id) { silence(); instrumentId = inst.id; }      // the old instrument's samples may be gone
    if (inst.external || (!inst.pad && inst.zones.empty())) return;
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
        const float attackStep = (float) (1.0 / (std::max(0.001, inst.attack) * sampleRate));
        for (; i < n; ++i)
        {
            if (v.loopEnd > 0.0 && v.at >= v.loopEnd) v.at -= v.loopEnd - v.loopStart;
            if (v.at >= last) { v.on = false; break; }
            if (v.left == 0) { if (pedal && v.live) v.pedalHeld = true; else v.releasing = true; v.left = -1; } else if (v.left > 0) --v.left;
            if (v.releasing) { v.env *= releaseK; if (v.env < 1e-4f) { v.on = false; break; } }
            if (v.attack < 1.0f) v.attack = std::min(1.0f, v.attack + attackStep);
            const long p = (long) v.at; const float f = (float) (v.at - (double) p);
            const float g = v.gain * v.env * v.attack;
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
