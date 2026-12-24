// MusicBrew - the song's chords: the row above the tracks, one block a chord, which players follow.
// Places are in beats from the first bar line, so the chords keep to the bars when those are moved or the tempo changes.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>

namespace musicbrew
{

enum ChordKind : int { kMaj, kMin, kDom7, kMaj7, kMin7, kSus4, kDim, kChordKinds };

struct ChordKindInfo { const char* id; const char* suffix; const char* label; std::array<int, 4> steps; int count; };
inline const ChordKindInfo& chordKind(int kind)
{
    static const ChordKindInfo k[kChordKinds] = {
        { "maj", "", "Major", { 0, 4, 7, 0 }, 3 }, { "min", "m", "Minor", { 0, 3, 7, 0 }, 3 }, { "7", "7", "7", { 0, 4, 7, 10 }, 4 }, { "maj7", "maj7", "maj7", { 0, 4, 7, 11 }, 4 },
        { "m7", "m7", "m7", { 0, 3, 7, 10 }, 4 }, { "sus4", "sus4", "sus4", { 0, 5, 7, 0 }, 3 }, { "dim", "dim", "dim", { 0, 3, 6, 0 }, 3 } };
    return k[std::clamp(kind, 0, kChordKinds - 1)];
}
inline int chordKindFromId(const std::string& id) { for (int i = 0; i < kChordKinds; ++i) if (id == chordKind(i).id) return i; return -1; }

struct Chord
{
    double beat = 0.0, length = 4.0;
    int root = 0, kind = kMaj;           // root: 0 is C .. 11 is B
    double end() const { return beat + length; }
    bool operator==(const Chord&) const = default;
};

inline std::string chordName(int root, int kind)
{
    static const char* const n[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
    return std::string(n[((root % 12) + 12) % 12]) + chordKind(kind).suffix;
}

// The notes of a chord as two hands would play it: the root low, the rest around middle C.
inline std::vector<int> chordNotes(int root, int kind)
{
    const auto& k = chordKind(kind);
    std::vector<int> out { 36 + root };
    for (int i = 0; i < k.count; ++i) { int n = 48 + root + k.steps[(size_t) i]; if (n < 55) n += 12; out.push_back(n); }
    std::sort(out.begin(), out.end());
    return out;
}

using Chords = std::vector<Chord>;       // in order, never over one another; gaps are allowed
constexpr double kChordNear = 1e-6, kChordShortest = 0.25;

inline int chordAt(const Chords& c, double beat)
{
    for (size_t i = 0; i < c.size(); ++i) if (beat >= c[i].beat - kChordNear && beat < c[i].end() - kChordNear) return (int) i;
    return -1;
}

// Empties a stretch. A chord that reaches into it from either side keeps the part outside; nothing else moves.
inline void clearChords(Chords& c, double from, double to)
{
    Chords out;
    for (const auto& x : c)
    {
        if (x.end() <= from + kChordNear || x.beat >= to - kChordNear) { out.push_back(x); continue; }
        if (from - x.beat >= kChordShortest - kChordNear) { Chord a = x; a.length = from - x.beat; out.push_back(a); }
        if (x.end() - to >= kChordShortest - kChordNear) { Chord b = x; b.beat = to; b.length = x.end() - to; out.push_back(b); }
    }
    c = std::move(out);
}

inline void putChord(Chords& c, Chord x)
{
    x.beat = std::max(0.0, x.beat); x.length = std::max(kChordShortest, x.length);
    x.root = ((x.root % 12) + 12) % 12; x.kind = std::clamp(x.kind, 0, kChordKinds - 1);
    clearChords(c, x.beat, x.end());
    c.insert(std::upper_bound(c.begin(), c.end(), x, [](const Chord& a, const Chord& b) { return a.beat < b.beat; }), x);
}

// A stretch of chords, counted from the stretch's start.
inline Chords cutOut(const Chords& c, double from, double to)
{
    Chords out;
    for (const auto& x : c)
    {
        const double a = std::max(from, x.beat), b = std::min(to, x.end());
        if (b - a >= kChordShortest - kChordNear) { Chord y = x; y.beat = a - from; y.length = b - a; out.push_back(y); }
    }
    return out;
}

// Puts a stretch down; it covers what was there, its gaps included.
inline void layChords(Chords& c, const Chords& part, double at, double length)
{
    clearChords(c, at, at + length);
    for (Chord x : part) { x.beat += at; putChord(c, x); }
}

struct SongKey { int root = 0; bool minor = false; };

// The seven chords of a key and its V7, in the order a beginner meets them: home first, up the scale.
inline std::vector<std::pair<int, int>> chordsOfKey(SongKey k)
{
    static const int maj[7][2] = { { 0, kMaj }, { 2, kMin }, { 4, kMin }, { 5, kMaj }, { 7, kMaj }, { 9, kMin }, { 7, kDom7 } };
    static const int min[7][2] = { { 0, kMin }, { 3, kMaj }, { 5, kMin }, { 7, kMin }, { 8, kMaj }, { 10, kMaj }, { 7, kDom7 } };
    std::vector<std::pair<int, int>> out;
    for (const auto& s : k.minor ? min : maj) out.emplace_back((k.root + s[0]) % 12, s[1]);
    return out;
}

// The key the chords seem to be in: the one that holds most of them, leaning to the chord they start and end on.
inline SongKey keyOfChords(const Chords& c)
{
    SongKey best; double top = -1.0;
    if (c.empty()) return best;
    for (int m = 0; m < 2; ++m)
        for (int r = 0; r < 12; ++r)
        {
            const SongKey k { r, m == 1 };
            const auto own = chordsOfKey(k);
            auto plain = [](int kind) { return kind == kMin7 ? (int) kMin : kind == kMaj7 || kind == kSus4 ? (int) kMaj : kind; };
            double s = 0.0;
            for (const auto& x : c) for (const auto& o : own) if (o.first == x.root && o.second == plain(x.kind)) { s += x.length; break; }
            auto home = [&](const Chord& x) { return x.root == r && plain(x.kind) == (k.minor ? kMin : kMaj); };
            s += (home(c.front()) ? 2.0 : 0.0) + (home(c.back()) ? 1.0 : 0.0);
            if (s > top + 1e-9) { top = s; best = k; }
        }
    return best;
}

// ---- the row as notes ----

enum ChordStyle : int { kLong, kOnBeats, kOneByOne, kBassNotes, kChordStyles };
struct ChordNote { double beat = 0.0, length = 1.0; int pitch = 60; float velocity = 0.7f; };

// The right hand: the notes of the chord around middle C, in the order nearest to the ones before, so the hand moves little.
inline std::vector<int> nearVoicing(const Chord& c, const std::vector<int>& before)
{
    const auto& k = chordKind(c.kind);
    std::vector<int> best; double least = 1e9;
    for (int low = 52; low < 64; ++low)
    {
        std::vector<int> v;
        for (int i = 0; i < k.count; ++i) v.push_back(low + (((c.root + k.steps[(size_t) i] - low) % 12) + 12) % 12);
        std::sort(v.begin(), v.end());
        double middle = 0.0, cost = 0.0;
        for (int n : v) middle += n / (double) v.size();
        for (int n : v) { double d = before.empty() ? 0.0 : 99.0; for (int b : before) d = std::min(d, (double) std::abs(n - b)); cost += d; }
        cost += 0.4 * std::fabs(middle - 62.0);           // and does not wander off
        if (v.front() != low) continue;
        if (cost < least - 1e-9) { least = cost; best = v; }
    }
    return best;
}

// Beats are counted like the row's own.
inline std::vector<ChordNote> chordsAsNotes(const Chords& chords, int style)
{
    std::vector<ChordNote> out;
    std::vector<int> hand;
    for (const auto& c : chords)
    {
        hand = nearVoicing(c, hand);
        const int bass = 28 + (c.root + 8) % 12, low = bass + 12;           // from the bass guitar's low E, and an octave above
        auto steps = [&](double every, auto&& play) { int i = 0; for (double b = 0.0; b < c.length - 1e-6; b += every) play(i++, c.beat + b, std::min(every, c.length - b)); };
        auto strong = [](double beat) { const double in = std::fmod(beat + 1e-6, 4.0); return in < 0.01 ? 0.78f : std::fabs(in - 2.0) < 0.01 ? 0.7f : 0.62f; };
        if (style == kOnBeats)
            steps(1.0, [&](int i, double at, double len) { if (i == 0) out.push_back({ at, c.length * 0.97, low, 0.72f }); for (int n : hand) out.push_back({ at, len * 0.9, n, strong(at) }); });
        else if (style == kOneByOne)
        {
            std::vector<int> run = hand; run.push_back(hand.front() + 12);
            const int up = (int) run.size() - 1;
            steps(0.5, [&](int i, double at, double len) { const int p = i % (2 * up); out.push_back({ at, len * 0.95, run[(size_t) (p <= up ? p : 2 * up - p)], strong(at) }); });
        }
        else if (style == kBassNotes)
            steps(2.0, [&](int, double at, double len) { out.push_back({ at, len * 0.92, bass, strong(at) + 0.05f }); });
        else
        {
            out.push_back({ c.beat, c.length * 0.98, low, 0.7f });
            for (int n : hand) out.push_back({ c.beat, c.length * 0.98, n, 0.66f });
        }
    }
    return out;
}

struct Progression { bool minor; const char* mood; std::vector<std::pair<int, int>> bars; };      // (semitones above the key note, kind), one a bar
inline const std::vector<Progression>& progressions()
{
    static const std::vector<Progression> all {
#include "Progressions.inc"
    };
    return all;
}

// A progression in a key, one chord a bar; the same chord twice in a row becomes one longer one.
// The song's key may be major and the progression minor, or the other way round: it then uses the key with the same notes.
inline Chords inKey(const Progression& p, SongKey k)
{
    int home = k.root;
    if (p.minor && !k.minor) home = (k.root + 9) % 12;
    if (!p.minor && k.minor) home = (k.root + 3) % 12;
    Chords out;
    for (size_t i = 0; i < p.bars.size(); ++i)
    {
        const int root = (home + p.bars[i].first) % 12, kind = p.bars[i].second;
        if (!out.empty() && out.back().root == root && out.back().kind == kind) { out.back().length += 4.0; continue; }
        out.push_back({ 4.0 * (double) i, 4.0, root, kind });
    }
    return out;
}

} // namespace musicbrew
