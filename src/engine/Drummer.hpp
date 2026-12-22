// MusicBrew - the Drummer: real grooves by real drummers, graded live by two controls.
//
// The library (resources/drummer/<style>.txt, written by tools/drummer/export_library.py) holds,
// per drummer, the grooves Adin kept in the auditions, each a 4-bar phrase of that drummer's own
// playing, plus the drummer's own fill. Every hit is annotated so that complexity and loudness can
// be applied here, live, with the same results as the offline prototype (tools/drummer/groove.py):
//   complexity thins the phrase (hats and ride lose their 16ths, then 8ths; kick and snare lose
//   the hits this drummer plays least in their simple bars) and brings in the fill;
//   loudness sets absolute dynamics, turning backbeats into rimshots and the "one" into a crash.
#pragma once

#include "DrumKit.hpp"
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace musicbrew
{

// How the drummer plays beyond the pad.
struct DrummerStyle
{
    double fills = 0.5;   // 0: none; then the last two beats, the whole last bar, and from 0.8 every 4 bars instead of 8
    double swing = 0.0;   // 0: the groove as played; 1: a full shuffle (the "and" pushed late to about 0.7 of the beat)
    int time = 0;         // -1 half time, 0 as played, 1 double time
    bool endFill = false; // finish with a fill in the last bar, whatever the length (the lead into the next section)
};

// Kit pieces in a song with sections: one bit for each kit channel (1 << BusSnare, ...). The track has its own set of
// pieces that play (`trackOn`); a section can have its own say over some of them: for the channels in `set`, `on`
// says whether they play in that section. So one section can have the whole kit and the next only kick and hats.
struct SectionKit
{
    uint8_t set = 0, on = 0;
    uint8_t plays(uint8_t trackOn) const { return (uint8_t) ((trackOn & ~set) | (on & set)); }
    bool operator==(const SectionKit&) const = default;
};
// Puts the sections' kit pieces in their simplest form. A piece that plays in every section, or in none, belongs to the
// whole track and no section has its own say over it; a piece that plays in some sections only is on for the track and
// switched off in the others. So the track's own switch is off only where the piece is off in every section.
void settleKit(uint8_t& trackOn, std::vector<SectionKit>& sections);
// Switches kit channel `bus` on or off in one section (`section` >= 0: the others keep what they had), or with
// `section` -1 in the whole track: every section then follows it.
void toggleKitPiece(uint8_t& trackOn, std::vector<SectionKit>& sections, int section, int bus);
// Leaves out of a pattern the hits of the kit channels not in `plays`.
void keepBuses(DrumPattern& p, uint8_t plays);

struct DrummerLibrary
{
    struct Hit
    {
        float beat = 0.0f;        // within the 4-bar phrase (or within the fill bar)
        uint8_t piece = Kick;
        float rel = 1.0f;         // velocity = rel * (42 + 85 * loudness) / 127
        float cxMin = 0.0f;       // played from this complexity upwards
        bool backbeat = false;    // becomes a rimshot when loud
        bool keeperOnOne = false; // time-keeper on the phrase's first beat: a crash replaces it when loud
    };
    struct Groove
    {
        std::string id, mood;     // mood: Adin's name for it from the auditions (may be empty)
        std::string style;        // "rock", "hiphop", "pop": the file it came from
        double bpm = 120.0;       // the tempo it was played at
        int drummer = 0;
        std::vector<Hit> hits;
    };
    struct Drummer
    {
        std::string id, name, about;
        std::vector<Hit> fill;    // their first style's fill: what they play when a style has none of its own
        std::map<std::string, std::vector<Hit>> styleFills;   // their fill in each style
        const std::vector<Hit>& fillFor(const std::string& style) const { auto it = styleFills.find(style); return it != styleFills.end() && !it->second.empty() ? it->second : fill; }
        std::vector<int> grooves; // indices into `grooves`
        std::string percussion;   // the shaken percussion they bring: "shaker", "cabasa" or "tambourine"
    };
    std::string style;
    std::vector<Drummer> drummers;
    std::vector<Groove> grooves;
    std::vector<std::string> moods;   // every mood name, most used first

    static std::shared_ptr<const DrummerLibrary> load(const std::string& path, std::string& error);
    // Several styles as one library: a drummer who appears in more than one file keeps one card, with a fill for each style,
    // and gains the other styles' grooves. Files that are missing are skipped; the first must load.
    static std::shared_ptr<const DrummerLibrary> loadAll(const std::vector<std::string>& paths, std::string& error);

    // The grooves of one drummer that carry `mood` (all of them when mood is empty).
    std::vector<int> groovesOf(int drummer, const std::string& mood) const;

    using Style = DrummerStyle;

    // Plays groove `groove` at the given loudness and complexity (both 0..1) for `bars` bars:
    // the phrase repeats, with the drummer's fill at the end of every 8 bars (see Style). With
    // `percussion` the drummer's shaker, cabasa or tambourine plays along (see addPercussion()).
    std::shared_ptr<DrumPattern> perform(int groove, double loudness, double complexity, int bars = 16, bool percussion = false, Style style = {}) const;

    // How much a groove swings: where its hats and ride put the "and" of the beat (0.5 straight,
    // about 0.67 for a shuffle).
    double swingOf(int groove) const;

private:
    static bool readInto(DrummerLibrary& lib, const std::string& path, std::string& error);
    void countMoods();
    void addPercussion(DrumPattern& p, const Groove& g, const Drummer& d, double loud, double cx, int bars, double swing) const;
};

} // namespace musicbrew
