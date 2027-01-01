// MusicBrew - see MidiFile.hpp
#include "MidiFile.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <fstream>
#include <iterator>

namespace musicbrew
{

namespace
{

const char* const kFamilies[16] = { "Piano", "Mallets", "Organ", "Guitar", "Bass", "Strings", "Ensemble", "Brass",
                                    "Reed", "Pipe", "Synth Lead", "Synth Pad", "Synth FX", "World", "Percussion", "Sound FX" };

struct Reader
{
    const uint8_t* p;
    const uint8_t* end;
    bool ok = true;
    bool has(size_t n) const { return ok && (size_t) (end - p) >= n; }
    uint8_t byte() { if (!has(1)) { ok = false; return 0; } return *p++; }
    uint32_t be(int n) { uint32_t v = 0; for (int i = 0; i < n; ++i) v = v << 8 | byte(); return v; }
    uint32_t varlen()
    {
        uint32_t v = 0;
        for (int i = 0; i < 4; ++i) { const uint8_t b = byte(); v = v << 7 | (b & 0x7F); if (!(b & 0x80)) return v; }
        ok = false;          // longer than the four bytes a MIDI number may have
        return 0;
    }
    void skip(size_t n) { if (!has(n)) { ok = false; p = end; return; } p += n; }
};

std::string tidyName(const uint8_t* text, size_t n)
{
    std::string out;
    for (size_t i = 0; i < n && out.size() < 40; ++i)
    {
        const uint8_t c = text[i];
        if (c >= 0x20 && c != 0x7F) out += (char) c;
        else if (c == '\t') out += ' ';
    }
    const size_t a = out.find_first_not_of(' '), b = out.find_last_not_of(' ');
    return a == std::string::npos ? std::string() : out.substr(a, b - a + 1);
}

// One channel of one track while it is being read.
struct Gathering
{
    int track = 0, channel = 0, program = -1;
    std::vector<PlayedKey> keys;
    bool anyNote = false;
};

} // namespace

bool MidiPart::drums() const
{
    if (channel == 9) return true;
    std::string n = name;
    for (char& c : n) c = (char) std::tolower((unsigned char) c);
    if ((n.find("drum") == std::string::npos && n.find("percussion") == std::string::npos) || n.find("steel") != std::string::npos || n.find("bass") != std::string::npos) return false;
    return std::all_of(notes.begin(), notes.end(), [](const Note& x) { return x.pitch >= 35 && x.pitch <= 81; });
}

bool fromSuno(const MidiSong& song)
{
    for (const auto& p : song.parts)
    {
        std::string n = p.name;
        while (!n.empty() && std::isdigit((unsigned char) n.back())) n.pop_back();
        while (!n.empty() && n.back() == ' ') n.pop_back();
        if (n.size() < 6 || n.compare(n.size() - 5, 5, " MIDI") != 0) return false;
    }
    return !song.parts.empty();
}

static std::array<double, 12> sounding(const std::vector<MidiPart>& parts, int& count)
{
    std::array<double, 12> c {};
    count = 0;
    for (const auto& p : parts)
        if (!p.drums()) for (const auto& n : p.notes) { c[(size_t) (((n.pitch % 12) + 12) % 12)] += std::clamp(n.length, 0.05, 4.0); ++count; }
    return c;
}

NotesKey keyOfNotes(const std::vector<MidiPart>& parts)
{
    static const double kMajor[12] = { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 }, kMinor[12] = { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };
    int count = 0;
    const auto c = sounding(parts, count);
    if (count < 16) return {};
    NotesKey best; double most = -2.0;
    for (int minor = 0; minor < 2; ++minor)
        for (int root = 0; root < 12; ++root)
        {
            const double* p = minor ? kMinor : kMajor;
            double mc = 0, mp = 0, cp = 0, cc = 0, pp = 0;
            for (int k = 0; k < 12; ++k) { mc += c[(size_t) k] / 12.0; mp += p[k] / 12.0; }
            for (int k = 0; k < 12; ++k) { const double a = c[(size_t) ((k + root) % 12)] - mc, b = p[k] - mp; cp += a * b; cc += a * a; pp += b * b; }
            const double r = cc > 0.0 ? cp / std::sqrt(cc * pp) : -1.0;
            if (r > most) { most = r; best = { root, minor == 1 }; }
        }
    return most > 0.5 ? best : NotesKey {};
}

double fitsKey(const std::vector<MidiPart>& parts, NotesKey key)
{
    if (key.root < 0) return 1.0;
    int count = 0;
    const auto c = sounding(parts, count);
    const int major = (key.root + (key.minor ? 3 : 0)) % 12;      // a minor key has the notes of the major key three semitones up
    double in = 0.0, all = 0.0;
    for (int k = 0; k < 12; ++k) { all += c[(size_t) ((k + major) % 12)]; if (k == 0 || k == 2 || k == 4 || k == 5 || k == 7 || k == 9 || k == 11) in += c[(size_t) ((k + major) % 12)]; }
    return all > 0.0 ? in / all : 1.0;
}

int shiftToKey(const std::vector<MidiPart>& parts, NotesKey song)
{
    const NotesKey own = keyOfNotes(parts);
    if (own.root < 0 || song.root < 0 || fitsKey(parts, song) >= 0.85 || fitsKey(parts, own) < 0.9) return 0;
    const int by = ((song.root + (song.minor ? 3 : 0)) - (own.root + (own.minor ? 3 : 0)) + 24) % 12;
    return by > 6 ? by - 12 : by;
}

int drumOfMidi(int pitch)
{
    switch (pitch)
    {
    case 35: case 36: return Kick;
    case 37: return Sidestick;
    case 38: case 40: case 39: return Snare;          // (a clap is played on the snare)
    case 42: return HatClosed;
    case 44: return HatPedal;
    case 46: return HatOpen;
    case 41: case 43: return TomLo;
    case 45: case 47: return TomMid;
    case 48: case 50: return TomHi;
    case 49: return Crash;
    case 52: case 55: case 57: return Crash2;
    case 51: case 59: return Ride;
    case 53: return RideBell;
    case 54: return Tambourine;
    case 69: return CabasaSoft;
    case 70: case 82: return ShakerDown;
    default: return -1;
    }
}

const char* MidiPart::sound() const
{
    if (drums()) return "piano";
    if (program >= 32 && program <= 39) return "bass";
    if ((program >= 16 && program <= 23) || (program >= 40 && program <= 55) || (program >= 88 && program <= 95)) return "pad";
    if (program < 0 && !notes.empty())           // no program: a low part is most likely a bass line
    {
        double sum = 0.0;
        for (const auto& n : notes) sum += n.pitch;
        if (sum / (double) notes.size() < 45.0) return "bass";
    }
    return "piano";
}

bool readMidi(const uint8_t* data, size_t size, MidiSong& song, std::string& error)
{
    song = MidiSong();
    Reader r { data, data + size };
    if (size < 14 || r.be(4) != 0x4D546864u) { error = "This is not a MIDI file."; return false; }       // "MThd"
    const uint32_t headLen = r.be(4);
    if (headLen < 6) { error = "This MIDI file is damaged."; return false; }
    const int format = (int) r.be(2), trackCount = (int) r.be(2), division = (int) r.be(2);
    r.skip(headLen - 6);
    if (!r.ok || format > 2) { error = "This MIDI file is damaged."; return false; }
    // Ticks per beat; a file timed in frames of film (rare) is read as if at 120 BPM.
    double ticksPerBeat = division & 0x8000 ? 0.0 : (double) division;
    if (division & 0x8000)
    {
        const int fps = -(int8_t) (division >> 8), perFrame = division & 0xFF;
        ticksPerBeat = (double) std::max(1, fps * perFrame) * 0.5;
    }
    if (ticksPerBeat <= 0.0) { error = "This MIDI file is damaged (it gives no timing)."; return false; }

    std::vector<Gathering> parts;                 // in the order they first appear
    std::vector<std::string> trackNames, instrumentNames;
    double endBeat = 0.0;
    bool firstTempo = true;
    int track = 0;
    while (r.has(8) && track < std::max(trackCount, 1) + 64)
    {
        const uint32_t id = r.be(4), len = r.be(4);
        if (!r.has(len)) { if (track == 0) { error = "This MIDI file is cut short."; return false; } break; }   // a cut-off last track: keep what came before
        if (id != 0x4D54726Bu) { r.skip(len); continue; }           // not "MTrk": something we do not need
        Reader t { r.p, r.p + len };
        r.skip(len);
        trackNames.emplace_back(); instrumentNames.emplace_back();
        uint64_t tick = 0;
        uint8_t running = 0;
        auto partFor = [&](int channel) -> Gathering& {
            for (auto& g : parts) if (g.track == track && g.channel == channel) return g;
            parts.push_back({ track, channel, -1, {}, false });
            return parts.back();
        };
        while (t.has(1))
        {
            tick += t.varlen();
            const double beat = (double) tick / ticksPerBeat;
            uint8_t status = t.byte();
            if (!t.ok) break;
            if (status == 0xFF)                          // meta: name, tempo, end of track...
            {
                const uint8_t type = t.byte();
                const uint32_t n = t.varlen();
                if (!t.has(n)) break;
                if (type == 0x03 && trackNames.back().empty()) trackNames.back() = tidyName(t.p, n);
                else if (type == 0x04 && instrumentNames.back().empty()) instrumentNames.back() = tidyName(t.p, n);
                else if (type == 0x51 && n == 3)
                {
                    const uint32_t micro = (uint32_t) t.p[0] << 16 | (uint32_t) t.p[1] << 8 | t.p[2];
                    if (micro > 0)
                    {
                        const double bpm = 60000000.0 / micro;
                        if (firstTempo) { song.tempo = bpm; firstTempo = false; }
                        else if (std::fabs(bpm - song.tempo) > 0.01) song.tempoChanges = true;
                    }
                }
                t.skip(n);
                if (type == 0x2F) { endBeat = std::max(endBeat, beat); break; }
                continue;
            }
            if (status == 0xF0 || status == 0xF7) { t.skip(t.varlen()); continue; }   // system exclusive
            if (status < 0x80)                           // running status: the byte is the first data byte
            {
                if (!running) break;
                --t.p;
                status = running;
            }
            else if (status < 0xF0) running = status;
            else break;                                  // a real-time byte has no place in a file
            const int kind = status & 0xF0, channel = status & 0x0F;
            const uint8_t a = t.byte() & 0x7F, b = kind == 0xC0 || kind == 0xD0 ? 0 : t.byte() & 0x7F;
            if (!t.ok) break;
            endBeat = std::max(endBeat, beat);
            if (kind == 0x90 || kind == 0x80)
            {
                Gathering& g = partFor(channel);
                const int velocity = kind == 0x90 ? b : 0;
                g.keys.push_back({ beat, a, velocity });
                g.anyNote = g.anyNote || velocity > 0;
            }
            else if (kind == 0xB0 && a == 64) partFor(channel).keys.push_back({ beat, 255, b >= 64 ? 1 : 0 });
            else if (kind == 0xC0) { Gathering& g = partFor(channel); if (g.program < 0 || !g.anyNote) g.program = a; }
        }
        ++track;
    }

    int perTrack[256] = {};
    for (const auto& g : parts) if (g.anyNote && g.track < 256) ++perTrack[g.track];
    for (const auto& g : parts)
    {
        if (!g.anyNote) continue;
        MidiPart part;
        part.channel = g.channel; part.program = g.program;
        part.notes = notesFromKeys(g.keys, endBeat);
        if (part.notes.empty()) continue;
        double last = 0.0;
        for (const auto& n : part.notes) last = std::max(last, n.beat + n.length);
        part.lengthBeats = std::max(4.0, std::ceil(last / 4.0 - 1e-6) * 4.0);
        // The track's own name, if it is this part alone; otherwise what the program says it is.
        const std::string& own = g.track < (int) trackNames.size() ? trackNames[(size_t) g.track] : std::string();
        const std::string& inst = g.track < (int) instrumentNames.size() ? instrumentNames[(size_t) g.track] : std::string();
        const bool alone = g.track < 256 && perTrack[g.track] == 1;
        if (alone && !own.empty()) part.name = own;
        else if (alone && !inst.empty()) part.name = inst;
        else if (part.drums()) part.name = "Drums";
        else if (part.program >= 0) part.name = kFamilies[part.program / 8];
        else part.name = "Part " + std::to_string(song.parts.size() + 1);
        song.parts.push_back(std::move(part));
    }
    if (song.parts.empty()) { error = "This MIDI file has no notes in it."; return false; }
    return true;
}

bool readMidiFile(const std::string& path, MidiSong& song, std::string& error)
{
    std::ifstream in(path, std::ios::binary);
    if (!in) { error = "Could not open the file."; return false; }
    in.seekg(0, std::ios::end);
    const std::streamoff size = in.tellg();
    if (size <= 0 || size > (32 << 20)) { error = size <= 0 ? "The file is empty." : "The file is too big to be a MIDI file."; return false; }
    in.seekg(0);
    std::vector<uint8_t> bytes((size_t) size);
    in.read(reinterpret_cast<char*>(bytes.data()), size);
    if (!in) { error = "Could not read the file."; return false; }
    return readMidi(bytes.data(), bytes.size(), song, error);
}

} // namespace musicbrew
