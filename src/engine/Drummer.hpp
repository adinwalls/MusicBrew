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
#include <memory>
#include <string>
#include <vector>

namespace musicbrew
{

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
        double bpm = 120.0;       // the tempo it was played at
        int drummer = 0;
        std::vector<Hit> hits;
    };
    struct Drummer
    {
        std::string id, name, about;
        std::vector<Hit> fill;
        std::vector<int> grooves; // indices into `grooves`
        std::string percussion;   // the shaken percussion they bring: "shaker", "cabasa" or "tambourine"
    };
    std::string style;
    std::vector<Drummer> drummers;
    std::vector<Groove> grooves;
    std::vector<std::string> moods;   // every mood name, most used first

    static std::shared_ptr<const DrummerLibrary> load(const std::string& path, std::string& error);

    // The grooves of one drummer that carry `mood` (all of them when mood is empty).
    std::vector<int> groovesOf(int drummer, const std::string& mood) const;

    // Plays groove `groove` at the given loudness and complexity (both 0..1) for `bars` bars:
    // the phrase repeats, with the drummer's fill at the end of every 8 bars. With `percussion`
    // the drummer's shaker, cabasa or tambourine plays along (see addPercussion()).
    std::shared_ptr<DrumPattern> perform(int groove, double loudness, double complexity, int bars = 16, bool percussion = false) const;

    // How much a groove swings: where its hats and ride put the "and" of the beat (0.5 straight,
    // about 0.67 for a shuffle).
    double swingOf(int groove) const;

private:
    void addPercussion(DrumPattern& p, const Groove& g, const Drummer& d, double loud, double cx, int bars) const;
};

} // namespace musicbrew
