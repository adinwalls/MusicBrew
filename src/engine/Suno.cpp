// MusicBrew - making sense of stems downloaded from Suno (see Suno.hpp).
#include "Suno.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <regex>

namespace musicbrew::suno
{
namespace
{

std::string lower(std::string s) { for (char& c : s) c = (char) std::tolower((unsigned char) c); return s; }

std::string trim(const std::string& s)
{
    size_t a = 0, b = s.size();
    while (a < b && (std::isspace((unsigned char) s[a]) || s[a] == '-' || s[a] == '_' || s[a] == '.')) ++a;
    while (b > a && (std::isspace((unsigned char) s[b - 1]) || s[b - 1] == '-' || s[b - 1] == '_' || s[b - 1] == '.')) --b;
    return s.substr(a, b - a);
}

// Underscores become spaces and runs of spaces one space.
std::string tidy(std::string s)
{
    for (char& c : s) if (c == '_') c = ' ';
    std::string out;
    for (char c : s) if (!(c == ' ' && (out.empty() || out.back() == ' '))) out += c;
    return trim(out);
}

std::vector<std::string> words(const std::string& s)
{
    std::vector<std::string> out; std::string w;
    for (char c : lower(s)) { if (std::isalnum((unsigned char) c)) w += c; else if (!w.empty()) { out.push_back(w); w.clear(); } }
    if (!w.empty()) out.push_back(w);
    return out;
}

struct Part { const char* const* names; const char* label; const char* sounds; int order; bool drums; };

const char* const kBacking[] = { "backing vocals", "backing vocal", "backing", "bgv", "bgvs", "harmony", "harmonies", "choir", nullptr };
const char* const kVocals[] = { "lead vocals", "lead vocal", "vocals", "vocal", "vox", "voice", "voices", nullptr };
const char* const kInstrumental[] = { "instrumental", "instrumentals", "accompaniment", "no vocals", nullptr };
const char* const kDrums[] = { "drums", "drum", "drum kit", "kit", nullptr };
const char* const kPercussion[] = { "percussion", "perc", nullptr };
const char* const kWoodwinds[] = { "woodwinds", "woodwind", "flute", "flutes", "sax", "saxophone", "clarinet", "bassoon", "oboe", nullptr };
const char* const kBass[] = { "bass", "bass guitar", "sub bass", "808", nullptr };
const char* const kGuitar[] = { "guitar", "guitars", "electric guitar", "acoustic guitar", nullptr };
const char* const kPiano[] = { "piano", nullptr };
const char* const kKeys[] = { "keys", "keyboard", "keyboards", "organ", "rhodes", nullptr };
const char* const kSynth[] = { "synth", "synths", "synthesizer", "pad", "pads", nullptr };
const char* const kStrings[] = { "strings", "string", "violin", "violins", "cello", "orchestra", nullptr };
const char* const kBrass[] = { "brass", "horns", "horn", "trumpet", "trombone", nullptr };
const char* const kFx[] = { "fx", "sfx", "effects", nullptr };
const char* const kSample[] = { "sample", "samples", nullptr };
const char* const kOther[] = { "other", nullptr };

// Order matters only where names overlap: backing vocals before vocals, woodwinds (bassoon) before bass.
const Part kParts[] = {
    { kBacking, "Backing Vocals", "Vocal", 1, false },
    { kVocals, "Vocals", "Vocal", 0, false },
    { kInstrumental, "Instrumental", "", 2, false },
    { kDrums, "Drums", "Drums", 3, true },
    { kPercussion, "Percussion", "Drums", 4, true },
    { kWoodwinds, "Woodwinds", "", 11, false },
    { kBass, "Bass", "Bass", 5, false },
    { kGuitar, "Guitar", "Guitar", 6, false },
    { kPiano, "Piano", "Keys", 7, false },
    { kKeys, "Keys", "Keys", 7, false },
    { kSynth, "Synth", "Synth", 8, false },
    { kStrings, "Strings", "", 9, false },
    { kBrass, "Brass", "", 10, false },
    { kFx, "FX", "", 12, false },
    { kSample, "Sample", "", 13, false },
    { kOther, "Other", "", 14, false },
};

// Does the phrase appear in `w` as whole words?
bool hasPhrase(const std::vector<std::string>& w, const char* phrase)
{
    const auto p = words(phrase);
    if (p.empty() || p.size() > w.size()) return false;
    for (size_t i = 0; i + p.size() <= w.size(); ++i)
        if (std::equal(p.begin(), p.end(), w.begin() + (long) i)) return true;
    return false;
}

const Part* partOf(const std::string& text)
{
    const auto w = words(text);
    for (const auto& part : kParts)
        for (const char* const* n = part.names; *n; ++n)
            if (hasPhrase(w, *n)) return &part;
    return nullptr;
}

// "5 Drums" -> {5, "Drums"}; a name without a number in front -> {-1, name}.
std::pair<int, std::string> splitNumber(const std::string& s)
{
    size_t i = 0;
    while (i < s.size() && std::isdigit((unsigned char) s[i])) ++i;
    if (i == 0 || i > 2 || i >= s.size() || !(s[i] == ' ' || s[i] == '_' || s[i] == '-' || s[i] == '.')) return { -1, s };
    return { std::stoi(s.substr(0, i)), trim(s.substr(i)) };
}

// The name in two: the song ("My Song") and the part ("Vocals"), from "My Song (Vocals)", "My Song [Vocals]" or
// "My Song - Vocals". With no such mark the part is empty.
std::pair<std::string, std::string> splitPart(const std::string& s)
{
    const size_t open = s.find_last_of("([");
    if (open != std::string::npos && open > 0)
    {
        const size_t close = s.find_first_of(")]", open);
        return { trim(s.substr(0, open)), trim(s.substr(open + 1, (close == std::string::npos ? s.size() : close) - open - 1)) };
    }
    const size_t dash = s.rfind(" - ");
    if (dash != std::string::npos && dash > 0) return { trim(s.substr(0, dash)), trim(s.substr(dash + 3)) };
    return { s, {} };
}

} // namespace

Stem readName(const std::string& baseName, const std::string& title)
{
    Stem st;
    const std::string name = tidy(baseName);
    const auto [number, rest] = splitNumber(name);
    const auto [song, partText] = splitPart(rest);
    std::string text = partText.empty() ? rest : partText;
    const Part* part = partOf(text);
    if (!part && !partText.empty()) { part = partOf(rest); if (part) text = rest; }
    // Suno numbers the whole song 0 in its zip, whatever the song is called ("0 Bass Drop" is not the bass).
    const bool isTitle = (number == 0 && partText.empty()) || (!title.empty() && lower(tidy(title)) == lower(rest));
    if (part && !isTitle)
    {
        st.label = part->label; st.sounds = part->sounds; st.order = part->order; st.drums = part->drums; st.known = true;
        return st;
    }
    st.label = text.empty() ? name : text;
    st.fullMix = isTitle;
    if (st.fullMix) { st.label = "Full mix"; st.order = 99; }
    return st;
}

std::string songTitle(const std::vector<std::string>& baseNames)
{
    for (const auto& b : baseNames)        // Suno's zip: "0 Song Name" is the whole song
    {
        const auto [number, rest] = splitNumber(tidy(b));
        if (number == 0 && !rest.empty() && splitPart(rest).second.empty()) return rest;
    }
    std::string shared;
    int count = 0;
    for (const auto& b : baseNames)        // stems downloaded one by one: "Song Name (Vocals)"
    {
        const auto [song, part] = splitPart(splitNumber(tidy(b)).second);
        if (part.empty() || song.empty()) continue;
        if (count == 0) shared = song;
        else if (lower(shared) != lower(song)) return "Suno song";
        ++count;
    }
    if (count > 0) return shared;
    if (baseNames.size() == 1)             // a single song file is named after the song
    {
        const std::string only = tidy(baseNames[0]);
        if (!partOf(only)) return only;
    }
    return "Suno song";
}

double tempoInName(const std::string& name)
{
    static const std::regex bpm(R"((^|[^0-9.])([0-9]{2,3}(\.[0-9]+)?) ?bpm)", std::regex::icase);
    std::smatch m;
    if (!std::regex_search(name, m, bpm)) return 0.0;
    const double v = std::stod(m[2].str());
    return v >= 40.0 && v <= 240.0 ? v : 0.0;
}

bool looksLikeStems(const std::vector<std::string>& baseNames)
{
    int known = 0;
    for (const auto& b : baseNames)
    {
        const std::string n = tidy(b);
        const Stem s = readName(n);
        if (!s.known) continue;
        if (splitNumber(n).first >= 0) return true;      // Suno numbers its stems: "5 Drums"
        ++known;
    }
    return known >= 2;
}

bool inZipForm(const std::vector<std::string>& baseNames)
{
    int numbered = 0; bool known = false;
    for (const auto& b : baseNames)
    {
        const std::string n = tidy(b);
        if (splitNumber(n).first < 0) continue;
        ++numbered;
        known = known || readName(n).known;
    }
    return numbered >= 2 && known;
}

bool fromSuno(const std::string& url)
{
    const std::string u = lower(url);
    const size_t scheme = u.find("://");
    if (scheme == std::string::npos) return false;
    size_t end = u.find_first_of("/?#", scheme + 3);
    std::string host = u.substr(scheme + 3, end == std::string::npos ? std::string::npos : end - scheme - 3);
    if (const size_t at = host.rfind('@'); at != std::string::npos) host = host.substr(at + 1);
    if (const size_t colon = host.find(':'); colon != std::string::npos) host = host.substr(0, colon);
    auto is = [&](const std::string& d) { return host == d || (host.size() > d.size() && host.compare(host.size() - d.size() - 1, d.size() + 1, "." + d) == 0); };
    return is("suno.com") || is("suno.ai");
}

double tidyTempo(double heard, double songTempo)
{
    if (!(heard > 0.0)) return 0.0;
    double best = heard;
    if (songTempo > 0.0)
        for (double c : { heard, heard * 2.0, heard / 2.0 })
            if (c >= 40.0 && c <= 240.0 && std::fabs(std::log(c / songTempo)) < std::fabs(std::log(best / songTempo))) best = c;
    if (std::fabs(best - std::round(best)) <= 0.2) best = std::round(best);
    return best;
}

double startBeat(double barBeat, double downbeatSeconds, double bpm)
{
    if (!(bpm > 0.0)) return std::max(0.0, barBeat);
    const double into = std::fmod(std::max(0.0, downbeatSeconds) * bpm / 60.0, 4.0);   // the first downbeat, beats into the files
    double s = barBeat - into;
    while (s < -1e-9) s += 4.0;
    return std::max(0.0, s);
}

} // namespace musicbrew::suno
