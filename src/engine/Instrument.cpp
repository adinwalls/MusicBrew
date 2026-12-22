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
    auto finish = [&](std::vector<Zone>& into) -> bool {
        for (auto& [root, z] : zones)
        {
            z.loops.resize(z.layers.size());
            for (const auto& l : z.layers) if (!l) { error = "A layer is missing for note " + std::to_string(root) + " in " + samples; return false; }
            into.push_back(std::move(z));
        }
        return true;
    };
    auto read = [&](std::istream& in, auto& self) -> bool {
        while (std::getline(in, line))
        {
            std::istringstream row(line);
            std::string key; row >> key;
            if (key == "name") { std::getline(row >> std::ws, inst->name); }
            else if (key == "release") row >> inst->release;
            else if (key == "attack") row >> inst->attack;
            else if (key == "mono") mono = true;
            else if (key == "line") { inst->line = true; row >> inst->glide; }
            else if (key == "finish")          // finish drive 0.2 low 1.5 ...: what is not named stays off
            {
                Finish& f = inst->finish; f.on = true;
                std::string what; float v = 0.0f;
                static const std::map<std::string, float Finish::*> more = {
                    { "opensHz", &Finish::opensHz }, { "phaser", &Finish::phaser }, { "phaserHz", &Finish::phaserHz }, { "phaserLow", &Finish::phaserLow }, { "phaserHigh", &Finish::phaserHigh },
                    { "ensemble", &Finish::ensemble }, { "amp", &Finish::amp }, { "ampDrive", &Finish::ampDrive }, { "ampLevel", &Finish::ampLevel }, { "ampTop", &Finish::ampTop }, { "ampLow", &Finish::ampLow },
                    { "warm", &Finish::warm }, { "wide", &Finish::wide }, { "spinDepth", &Finish::spinDepth } };
                while (row >> what >> v)
                    if (auto it = more.find(what); it != more.end()) f.*(it->second) = v;
                    else (what == "level" ? f.level : what == "out" ? f.out : what == "lowcut" ? f.lowCut : what == "drive" ? f.drive : what == "low" ? f.low : what == "high" ? f.high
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
            else if (key == "strum")           // a second set of samples, for the strum that goes with the chord
            {
                std::string from; std::getline(row >> std::ws, from);
                auto keptZones = std::move(zones); const auto keptFolder = samples; const bool keptMono = mono;
                zones.clear(); samples = folder + "/../" + from; mono = false;
                std::ifstream more(samples + "/samples.txt");
                if (!more) { error = "No samples.txt in " + samples; return false; }
                if (!self(more, self)) return false;
                if (!finish(inst->strum)) return false;
                zones = std::move(keptZones); samples = keptFolder; mono = keptMono;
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
    if (!finish(inst->zones)) return nullptr;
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

void InstrumentShared::noteOn(const Instrument& inst, int note, float velocity, int delay, int64_t length, bool live, bool strummed) noexcept
{
    if (instrumentId != inst.id) { for (auto& v : voices) v.on = false; instrumentId = inst.id; }      // the old instrument's samples may be gone
    if (inst.external || (!inst.pad && inst.zones.empty())) return;       // nothing here to play: a plugin makes this sound
    note = std::clamp(note, 0, 127); velocity = std::clamp(velocity, 0.0f, 1.0f);
    delay = std::max(0, delay);
    const std::vector<Instrument::Zone>& zones = strummed && !inst.strum.empty() ? inst.strum : inst.zones;
    double from = 0.0;             // a slide starts from this pitch, as a ratio to the new note
    if (inst.line)
    {
        // A line: slide on if the last note is still held, else cut it short and start again.
        const float cut = (float) std::exp(-1.0 / (0.004 * 48000.0));
        Voice* last = nullptr;
        for (auto& v : voices) if (v.on && v.releaseK == 0.0f && (last == nullptr || (int32_t) (v.born - last->born) > 0)) last = &v;
        if (last && inst.glide > 0.0 && !last->releasing && last->clip && (last->left < 0 || last->left + last->delay + 480 >= delay) && last->turnAt < 0)
        {
            last->turnAt = delay; last->turnTo = last->glideTo * std::pow(2.0, (note - last->note) / 12.0); last->turnLeft = length < 0 ? -1 : length;
            if (last->left >= 0) last->left = -1;
            last->glideK = 1.0 - std::exp(-1.0 / (inst.glide * 48000.0));
            last->note = (uint8_t) note; last->live = live; last->pedalHeld = false; last->born = counter++;
            return;
        }
        if (last && inst.glide > 0.0) from = std::pow(2.0, (last->note - note) / 12.0);
        for (auto& v : voices) if (v.on && v.releaseK == 0.0f) { v.releaseK = cut; v.left = delay; v.releasing = false; v.turnAt = -1; }
    }
    // The same key again: the note already sounding dies away quickly under the new one, as a real string would.
    for (auto& v : voices) if (v.on && v.note == note && !v.releasing && v.strummed == strummed && v.releaseK == 0.0f) { v.releasing = true; v.left = -1; v.pedalHeld = false; }
    Voice* use = nullptr;
    for (auto& v : voices) if (!v.on) { use = &v; break; }
    if (use == nullptr)            // all busy: take over the oldest
    {
        use = &voices[0];
        for (auto& v : voices) if ((int32_t) (v.born - use->born) < 0) use = &v;
    }
    Voice& v = *use;
    v = Voice();
    v.on = true; v.note = (uint8_t) note; v.delay = delay; v.strummed = strummed; v.left = length; v.live = live; v.born = counter++;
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
    const Instrument::Zone* zone = &zones.front();
    for (const auto& z : zones) if (std::abs(z.root - note) < std::abs(zone->root - note)) zone = &z;
    const size_t layer = zone->layers.size() > 1 && velocity > 0.62f ? zone->layers.size() - 1 : 0;
    v.clip = zone->layers[layer].get();
    v.step = std::pow(2.0, (note - zone->root) / 12.0);
    v.glideTo = v.step;
    if (from > 0.0) { v.step *= from; v.glideK = 1.0 - std::exp(-1.0 / (inst.glide * 48000.0)); }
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
            if (!pedal)
            {
                for (auto& v : voices) if (v.on && v.pedalHeld) { v.pedalHeld = false; v.releasing = true; }
                int kept = 0;
                for (int i = 0; i < keyCount; ++i) if (keys[i].down) keys[kept++] = keys[i];
                keyCount = kept;
            }
        }
        else if (velocity > 0) keyDown(inst, note, (float) velocity / 127.0f);
        else keyUp(inst, note);
    }
    readAt.store(r, std::memory_order_release);
}

void InstrumentShared::keyDown(const Instrument& inst, int note, float velocity) noexcept
{
    int kept = 0;
    for (int i = 0; i < keyCount; ++i) if (keys[i].note != note) keys[kept++] = keys[i];
    keyCount = kept;
    if (keyCount == kKeys) { for (int i = 0; i + 1 < keyCount; ++i) keys[i] = keys[i + 1]; --keyCount; }
    if (keyCount == 0) { keysSince = clock; freshKeys = true; }
    keys[keyCount++] = { (uint8_t) note, velocity, true, clock };
    if (!arpWas) noteOn(inst, note, velocity, 0, -1, true);
}

void InstrumentShared::keyUp(const Instrument& inst, int note) noexcept
{
    const bool newest = keyCount > 0 && keys[keyCount - 1].note == note;
    int kept = 0;
    for (int i = 0; i < keyCount; ++i)
    {
        if (keys[i].note == note) { if (!pedal) continue; keys[i].down = false; }
        keys[kept++] = keys[i];
    }
    keyCount = kept;
    if (arpWas) return;
    if (inst.line && newest && !pedal && keyCount > 0) noteOn(inst, keys[keyCount - 1].note, keys[keyCount - 1].velocity, 0, -1, true);     // back to the key still held
    else noteOff(note);
}

void InstrumentShared::playNotes(const Instrument& inst, const std::vector<NoteRT>& notes, const Arp& arp, int64_t pos, int n, bool running, double samplesPerBeat, double gridOffset) noexcept
{
    const bool pattern = arp.pattern > Arp::Off && arp.pattern < Arp::kPatterns, chordStrum = !inst.strum.empty() && !pattern;
    if (pattern != arpWas) { for (auto& v : voices) v.releasing = true; arpWas = pattern; lastStep = INT64_MIN; }
    if (letGoAll) { keyCount = 0; pedal = false; letGoAll = false; }
    // The clock: the song's while it plays, and our own, carrying on from there, while it stands still.
    if (running != ranBefore || (running && pos != clock)) { const int64_t held = clock - keysSince; clock = running ? pos : clock; keysSince = clock - (running ? 0 : held); if (running) for (auto& k : keys) k.since = clock; lastStep = INT64_MIN; ranBefore = running; }
    freshKeys = false;
    takeLive(inst);
    auto first = std::lower_bound(notes.begin(), notes.end(), pos, [](const NoteRT& h, int64_t p) { return h.start < p; });
    if (!running) releaseWritten();
    else if (!pattern)
        for (auto it = first; it != notes.end() && it->start < pos + n; ++it) noteOn(inst, it->note, it->velocity, (int) (it->start - pos), it->length, false);
    if ((!pattern && !chordStrum) || (keyCount == 0 && (!running || notes.empty()))) { clock += n; return; }

    // The keys held at a moment: those down on the keyboard and the written notes that cover it, lowest first.
    struct Chord { uint8_t note[kKeys]; int count = 0; float loud = 0.0f; int64_t since = INT64_MAX, latest = INT64_MIN; } chord;
    auto chordAt = [&](int64_t t) {
        chord = Chord();
        auto add = [&](uint8_t note, float velocity, int64_t since) {
            chord.since = std::min(chord.since, since); chord.latest = std::max(chord.latest, since); chord.loud = std::max(chord.loud, velocity);
            int i = 0; while (i < chord.count && chord.note[i] < note) ++i;
            if ((i < chord.count && chord.note[i] == note) || chord.count == kKeys) return;
            for (int k = chord.count++; k > i; --k) chord.note[k] = chord.note[k - 1];
            chord.note[i] = note;
        };
        for (int i = 0; i < keyCount; ++i) add(keys[i].note, keys[i].velocity, keysSince);
        if (running)       // played a touch late, a written note still counts for the step it was meant for
            for (const auto& w : notes) { if (w.start > t + (int64_t) (0.02 * samplesPerBeat)) break; if (w.start + w.length > t + 32) add(w.note, w.velocity, w.start); }
    };

    if (arp.pattern == Arp::Strum || chordStrum)
    {
        // With live keys it waits a moment, so the fingers of one chord count as one.
        // A sweep up across the octaves when the chord starts, and down (or, by itself, up again) later in the bar.
        const double gap = 0.055 * samplesPerBeat;
        chordAt(clock + n - 1);
        if (chord.count > 0)
        {
            int64_t pressed = INT64_MIN;
            for (int i = 0; i < keyCount; ++i) pressed = std::max(pressed, keys[i].since);
            const int64_t start = keyCount > 0 ? pressed + 1200 : [&] { int64_t s = chord.latest; for (const auto& w : notes) { if (w.start > chord.latest) break; if (w.start + w.length > chord.latest && chord.latest - w.start < (int64_t) (0.12 * samplesPerBeat)) s = std::min(s, w.start); } return s; }();
            const int low = chordStrum ? 57 : std::max(48, (int) chord.note[0]), high = chordStrum ? 93 : std::min(103, low + 12 * (std::clamp(arp.octaves, 1, 3) + 1));
            uint8_t strings[64]; int count = 0;
            for (int m = low; m <= high && count < 64; ++m) for (int i = 0; i < chord.count; ++i) if ((m - chord.note[i]) % 12 == 0) { strings[count++] = (uint8_t) m; break; }
            const double bar = 4.0 * samplesPerBeat;
            const int64_t lap = std::max<int64_t>(0, (int64_t) std::floor((double) (clock - start) / bar));
            for (int k = 0; k < 2; ++k)
                for (int i = 0; i < count; ++i)
                {
                    const double at = (double) start + (double) lap * bar + (k ? (chordStrum ? 2.5 : 2.0) * samplesPerBeat : 0.0) + i * gap;
                    const int64_t t = (int64_t) std::llround(at);
                    if (t < clock || t >= clock + n) continue;
                    noteOn(inst, strings[k && !chordStrum ? count - 1 - i : i], std::min(1.0f, chord.loud * (0.72f + 0.02f * (float) i) * (k ? 0.88f : 1.0f)), (int) (t - clock), (int64_t) (0.3 * samplesPerBeat), false, chordStrum);
                }
        }
        clock += n;
        return;
    }

    static constexpr double beats[Arp::kSpeeds] = { 0.5, 1.0 / 3.0, 0.25, 1.0 / 6.0 };
    const double step = std::max(64.0, beats[std::clamp(arp.speed, 0, Arp::kSpeeds - 1)] * samplesPerBeat);
    const double zero = running ? gridOffset : (double) keysSince;
    auto play = [&](int64_t s, int delay) {
        chordAt(clock + delay);
        if (chord.count == 0 || s == lastStep) return;
        lastStep = s;
        const int octaves = std::clamp(arp.octaves, 1, 3), total = chord.count * octaves;
        const int64_t i = std::max<int64_t>(0, s - (int64_t) std::llround(((double) chord.since - zero) / step));        // steps since the chord began
        auto nth = [&](int64_t k) { return (int) chord.note[k % chord.count] + 12 * (int) (k / chord.count); };
        int note = chord.note[0];
        switch (arp.pattern)
        {
            case Arp::Up: note = nth(i % total); break;
            case Arp::Down: note = nth(total - 1 - i % total); break;
            case Arp::UpDown: { const int64_t lap = std::max(1, 2 * total - 2), k = i % lap; note = nth(k < total ? k : lap - k); break; }
            case Arp::Octaves: note = chord.note[0] + 12 * (int) (i % (octaves + 1)); break;
            default: { uint32_t h = (uint32_t) s * 2654435761u; h ^= h >> 15; h *= 2246822519u; h ^= h >> 13; note = nth((int64_t) (h % (uint32_t) total)); break; }     // the same every time the song plays
        }
        noteOn(inst, std::min(note, 120), chord.loud * (i % 4 == 0 ? 1.0f : 0.8f), delay, (int64_t) (step * 0.6), false);       // the first of every four leans a little
    };
    // Keys pressed just after a step still get it, at once; pressed early, they wait for the next.
    if (freshKeys && keyCount > 0)
    {
        const double x = ((double) clock - zero) / step; const int64_t s = (int64_t) std::floor(x + 1e-9);
        if (x - (double) s < 0.5) { keysSince = (int64_t) (zero + (double) s * step); play(s, 0); }
    }
    for (int64_t s = (int64_t) std::ceil(((double) clock - zero) / step - 1e-9);; ++s)
    {
        const int64_t t = (int64_t) std::llround(zero + (double) s * step);
        if (t >= clock + n) break;
        if (t >= clock) play(s, (int) (t - clock));
    }
    clock += n;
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
    if (instrumentId != inst.id) { for (auto& v : voices) v.on = false; instrumentId = inst.id; }      // the old instrument's samples may be gone
    if (inst.external || (!inst.pad && inst.zones.empty())) return;
    const float releaseK = (float) std::exp(-1.0 / (std::max(0.01, inst.release) * 0.35 * sampleRate));    // dies away over about `release` seconds
    float pk = 0.0f;
    for (auto& v : voices)
    {
        if (!v.on) continue;
        const float letGo = v.releaseK > 0.0f ? v.releaseK : releaseK;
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
            if (v.turnAt >= 0 && --v.turnAt < 0) { v.glideTo = v.turnTo; v.left = v.turnLeft; }
            if (v.step != v.glideTo) { v.step += v.glideK * (v.glideTo - v.step); if (std::fabs(v.step / v.glideTo - 1.0) < 1e-5) v.step = v.glideTo; }
            if (v.left == 0) { if (pedal && v.live && v.releaseK == 0.0f) v.pedalHeld = true; else v.releasing = true; v.left = -1; } else if (v.left > 0) --v.left;
            if (v.releasing) { v.env *= letGo; if (v.env < 1e-4f) { v.on = false; break; } }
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
