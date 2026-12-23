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
