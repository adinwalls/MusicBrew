// MusicBrew - the Drummer's library and performance.
#include "Drummer.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <map>
#include <sstream>

namespace musicbrew
{

void settleKit(uint8_t& trackOn, std::vector<SectionKit>& sections)
{
    if (sections.empty()) return;
    for (int b = 0; b < kBuses; ++b)
    {
        const uint8_t bit = (uint8_t) (1u << b);
        int playing = 0;
        for (const auto& s : sections) playing += (s.plays(trackOn) & bit) ? 1 : 0;
        const bool some = playing > 0 && playing < (int) sections.size();
        for (auto& s : sections)
        {
            const bool here = (s.plays(trackOn) & bit) != 0;
            s.set = (uint8_t) (some && !here ? s.set | bit : s.set & ~bit);
            s.on &= (uint8_t) ~bit;          // a section's own say is only ever "not here"
        }
        trackOn = (uint8_t) (playing > 0 ? trackOn | bit : trackOn & ~bit);
    }
}

void toggleKitPiece(uint8_t& trackOn, std::vector<SectionKit>& sections, int section, int bus)
{
    if (bus < 0 || bus >= kBuses) return;
    const uint8_t bit = (uint8_t) (1u << bus);
    if (section >= 0 && section < (int) sections.size())
    {
        auto& s = sections[(size_t) section];
        const bool was = (s.plays(trackOn) & bit) != 0;
        s.set |= bit;
        s.on = (uint8_t) (was ? s.on & ~bit : s.on | bit);
    }
    else
    {
        trackOn ^= bit;
        for (auto& s : sections) { s.set &= (uint8_t) ~bit; s.on &= (uint8_t) ~bit; }
    }
    settleKit(trackOn, sections);
}

void keepBuses(DrumPattern& p, uint8_t plays)
{
    p.hits.erase(std::remove_if(p.hits.begin(), p.hits.end(), [plays](const DrumHit& h) { return !(plays & (1u << busOf(h.piece))); }), p.hits.end());
}

bool DrummerLibrary::readInto(DrummerLibrary& out, const std::string& path, std::string& error)
{
    std::ifstream f(path);
    if (!f) { error = "Could not open " + path; return false; }
    DrummerLibrary* lib = &out;
    std::vector<Hit>* target = nullptr;
    std::string style;
    int who = -1;                          // the drummer the lines belong to
    const size_t groovesBefore = lib->grooves.size();
    int lineNo = 0;
    for (std::string line; std::getline(f, line);)
    {
        ++lineNo;
        if (line.empty() || line[0] == '#') continue;
        std::istringstream in(line);
        std::string key; in >> key;
        auto rest = [&] { std::string r; std::getline(in >> std::ws, r); return r; };
        if (key == "h")
        {
            if (target == nullptr) { error = "A hit before any drummer or groove, line " + std::to_string(lineNo); return false; }
            Hit h; std::string piece, flags;
            in >> h.beat >> piece >> h.rel >> h.cxMin >> flags;
            const int p = pieceFromName(piece);
            if (in.fail() || p < 0) { error = "Unreadable hit on line " + std::to_string(lineNo); return false; }
            h.piece = (uint8_t) p;
            h.backbeat = flags.find('b') != std::string::npos;
            h.keeperOnOne = flags.find('k') != std::string::npos;
            target->push_back(h);
        }
        else if (key == "style") { style = rest(); if (lib->style.empty()) lib->style = style; }
        else if (key == "drummer")
        {
            Drummer d; in >> d.id; d.name = rest();
            who = -1;
            for (size_t i = 0; i < lib->drummers.size(); ++i) if (lib->drummers[i].id == d.id) who = (int) i;
            if (who < 0) { lib->drummers.push_back(d); who = (int) lib->drummers.size() - 1; }
            target = nullptr;
        }
        else if (key == "about" && who >= 0) { if (lib->drummers[(size_t) who].about.empty()) lib->drummers[(size_t) who].about = rest(); }
        else if (key == "percussion" && who >= 0) { if (lib->drummers[(size_t) who].percussion.empty()) lib->drummers[(size_t) who].percussion = rest(); }
        else if (key == "fill" && who >= 0) { auto& f = lib->drummers[(size_t) who].styleFills[style]; f.clear(); target = &f; }
        else if (key == "groove" && who >= 0)
        {
            Groove g; in >> g.id >> g.bpm;
            g.drummer = who; g.style = style;
            lib->drummers[(size_t) who].grooves.push_back((int) lib->grooves.size());
            lib->grooves.push_back(g);
            target = &lib->grooves.back().hits;
        }
        else if (key == "mood" && lib->grooves.size() > groovesBefore) lib->grooves.back().mood = rest();
    }
    for (auto& d : lib->drummers) if (d.fill.empty()) if (auto it = d.styleFills.find(style); it != d.styleFills.end()) d.fill = it->second;
    if (lib->grooves.size() == groovesBefore) { error = "No grooves in " + path; return false; }
    return true;
}

void DrummerLibrary::countMoods()
{
    moods.clear();
    std::map<std::string, int> count;
    for (const auto& g : grooves) if (!g.mood.empty()) ++count[g.mood];
    for (const auto& [m, n] : count) moods.push_back(m);
    std::stable_sort(moods.begin(), moods.end(), [&](const std::string& a, const std::string& b) { return count[a] > count[b]; });
}

std::shared_ptr<const DrummerLibrary> DrummerLibrary::load(const std::string& path, std::string& error)
{
    return loadAll({ path }, error);
}

std::shared_ptr<const DrummerLibrary> DrummerLibrary::loadAll(const std::vector<std::string>& paths, std::string& error)
{
    auto lib = std::make_shared<DrummerLibrary>();
    for (size_t i = 0; i < paths.size(); ++i)
    {
        std::string why;
        if (!readInto(*lib, paths[i], why) && i == 0) { error = why; return nullptr; }
    }
    lib->countMoods();
    return lib;
}

std::vector<int> DrummerLibrary::groovesOf(int drummer, const std::string& mood) const
{
    std::vector<int> out;
    if (drummer < 0 || drummer >= (int) drummers.size()) return out;
    for (int g : drummers[(size_t) drummer].grooves)
        if (mood.empty() || grooves[(size_t) g].mood == mood) out.push_back(g);
    return out;
}

std::shared_ptr<DrumPattern> DrummerLibrary::perform(int groove, double loudness, double complexity, int bars, bool percussion, Style style) const
{
    auto pat = std::make_shared<DrumPattern>();
    if (groove < 0 || groove >= (int) grooves.size()) return pat;
    const Groove& g = grooves[(size_t) groove];
    const Drummer& d = drummers[(size_t) g.drummer];
    const double loud = std::clamp(loudness, 0.0, 1.0), cx = std::clamp(complexity, 0.0, 1.0);
    const double target = 42.0 + 85.0 * loud;            // velocity of a full accent
    pat->name = g.mood.empty() ? d.name : g.mood;
    pat->tempo = g.bpm;
    pat->lengthBeats = bars * 4.0;

    // Half time plays the groove at half speed (each of its bars takes two), double time at twice.
    // The groove is laid out in its own bars ("source" bars), then stretched to the song's.
    const double scale = style.time < 0 ? 2.0 : style.time > 0 ? 0.5 : 1.0;
    const int sourceBars = (int) std::lround(bars / scale);
    const int phrase = (int) std::lround(8 / scale);     // a crash and a fill every 8 of the song's bars
    const double fillAmount = std::clamp(style.fills, 0.0, 1.0);
    const std::vector<Hit>& fill = d.fillFor(g.style);   // the fill they play in this groove's style
    const bool fills = fillAmount >= 0.15 && !fill.empty();
    const double fillFrom = fillAmount >= 0.55 ? 0.0 : 2.0;   // the whole last bar, or its last two beats
    const int fillEvery = std::max(4, fillAmount >= 0.8 ? phrase / 2 : phrase);
    const bool crash = loud >= 0.7;

    // Swing: the groove's own "and" (where its hats and ride put it) is moved towards a shuffle,
    // and everything between follows in proportion, so 16ths swing along with the 8ths.
    const double own = std::clamp(swingOf(groove), 0.45, 0.70);
    const double to = own + (0.70 - own) * std::clamp(style.swing, 0.0, 1.0);
    auto swung = [&](double b) {
        const double whole = std::floor(b), f = b - whole;
        return whole + (f < own ? f * to / own : to + (f - own) * (1.0 - to) / (1.0 - own));
    };

    auto add = [&](double beat, int piece, float rel) {
        const double v = std::clamp(rel * target, 6.0, 127.0);
        if (piece == HatClosed && v >= 108.0) piece = HatHard;   // hard hats open up a little
        pat->hits.push_back({ swung(beat) * scale, (uint8_t) piece, (float) (v / 127.0) });
    };
    for (int bar = 0; bar < sourceBars; bar += 4)
    {
        const bool phraseStart = bar % phrase == 0;
        const bool lastChunk = bar + 4 >= sourceBars;
        const bool leadOut = fills && style.endFill && lastChunk;              // the fill into the next section
        const bool fillHere = leadOut || (fills && (bar + 4) % fillEvery == 0 && bar + 4 <= sourceBars);
        const double fillBar = (leadOut ? sourceBars - 1 : bar + 3) * 4.0;
        for (const Hit& h : g.hits)
        {
            if (h.cxMin > cx + 1e-6) continue;
            const double beat = bar * 4.0 + h.beat;
            if (beat >= sourceBars * 4.0) continue;
            if (fillHere && beat >= fillBar + fillFrom) continue;
            if (crash && phraseStart && h.keeperOnOne) continue;
            int piece = h.piece;
            if (h.backbeat && loud >= 0.75 && h.rel * target >= 100.0) piece = Rimshot;
            add(beat, piece, h.rel);
        }
        if (crash && phraseStart) pat->hits.push_back({ bar * 4.0 * scale, Crash, (float) (std::min(127.0, target) / 127.0) });
        if (fillHere)
            for (const Hit& h : fill)
                if (h.beat >= fillFrom) add(fillBar + h.beat, h.piece, h.rel);
    }
    if (percussion) addPercussion(*pat, g, d, loud, cx, bars, std::clamp(to, 0.48, 0.70));
    std::stable_sort(pat->hits.begin(), pat->hits.end(), [](const DrumHit& a, const DrumHit& b) { return a.beat < b.beat; });
    return pat;
}

double DrummerLibrary::swingOf(int groove) const
{
    if (groove < 0 || groove >= (int) grooves.size()) return 0.5;
    std::vector<double> ands;
    for (const Hit& h : grooves[(size_t) groove].hits)
    {
        const bool keeper = h.piece == HatClosed || h.piece == HatHard || h.piece == HatOpen || h.piece == Ride || h.piece == RideBell;
        const double frac = h.beat - std::floor(h.beat);
        if (keeper && frac > 0.4 && frac < 0.8) ands.push_back(frac);
    }
    if (ands.size() < 4) return 0.5;
    std::nth_element(ands.begin(), ands.begin() + (long) ands.size() / 2, ands.end());
    return ands[ands.size() / 2];
}

// The shaken percussion, played the way a percussionist sitting in would: eighth notes when the
// drummer plays simply, sixteenths (or triplets in a shuffle) when busy; the "and" of each beat is
// the strong stroke; a shaker alternates down and up strokes; a cabasa rubs hard on the accents
// once it gets loud. A little human looseness in time and level, the same every time for a groove.
void DrummerLibrary::addPercussion(DrumPattern& p, const Groove& g, const Drummer& d, double loud, double cx, int bars, double swing) const
{
    const std::string& what = d.percussion;
    if (what.empty()) return;
    const bool shuffle = swing > 0.58, busy = cx >= 0.34;
    std::vector<std::pair<double, double>> strokes;    // (offset in the beat, accent)
    if (shuffle) strokes = busy ? std::vector<std::pair<double, double>> { { 0.0, 0.72 }, { 1.0 / 3, 0.48 }, { swing, 1.0 } }
                                : std::vector<std::pair<double, double>> { { 0.0, 0.7 }, { swing, 1.0 } };
    else strokes = busy ? std::vector<std::pair<double, double>> { { 0.0, 0.72 }, { swing / 2, 0.48 }, { swing, 1.0 }, { (1.0 + swing) / 2, 0.48 } }
                        : std::vector<std::pair<double, double>> { { 0.0, 0.7 }, { swing, 1.0 } };
    uint32_t seed = 2166136261u;
    for (char c : g.id) seed = (seed ^ (uint8_t) c) * 16777619u;
    auto rnd = [&seed] { seed = seed * 1664525u + 1013904223u; return (double) (seed >> 8) / 16777216.0; };
    const double level = 0.25 + 0.75 * loud;
    int n = 0;
    for (int beat = 0; beat < bars * 4; ++beat)
        for (const auto& [at, accent] : strokes)
        {
            int piece = Tambourine;
            if (what == "shaker") piece = n % 2 == 0 ? ShakerDown : ShakerUp;
            else if (what == "cabasa") piece = accent >= 1.0 && loud > 0.33 ? CabasaHard : CabasaSoft;
            const double v = std::clamp(level * accent * (0.88 + 0.24 * rnd()), 0.02, 1.0);
            const double t = std::max(0.0, beat + at + (rnd() - 0.5) * 0.016);
            p.hits.push_back({ t, (uint8_t) piece, (float) v });
            ++n;
        }
}

} // namespace musicbrew
