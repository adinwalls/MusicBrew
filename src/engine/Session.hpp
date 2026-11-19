// MusicBrew - the song as the UI thread sees it: tracks, their regions and the tempo.
// Any change is turned into a fresh Snapshot for the engine with makeSnapshot().
#pragma once

#include "Engine.hpp"
#include <string>

namespace musicbrew
{

struct Region
{
    std::shared_ptr<const AudioClip> clip;
    double startBeat = 0.0;
};

struct Track
{
    std::string name;
    std::string kind = "audio";               // "audio" or "drums": picks the region colour
    std::shared_ptr<TrackShared> shared = std::make_shared<TrackShared>();
    std::vector<Region> regions;
};

struct Session
{
    double tempo = 120.0;
    std::vector<Track> tracks;

    Snapshot* makeSnapshot(double sampleRate) const
    {
        auto* s = new Snapshot;
        s->samplesPerBeat = sampleRate * 60.0 / tempo;
        s->loopLength = (int64_t) std::llround(Engine::kLoopBeats * s->samplesPerBeat);
        for (const auto& t : tracks)
        {
            TrackRT rt;
            rt.shared = t.shared;
            for (const auto& r : t.regions)
            {
                RegionRT x;
                x.clip = r.clip;
                x.start = (int64_t) std::llround(r.startBeat * s->samplesPerBeat);
                x.length = std::min<int64_t>(r.clip->frames(), s->loopLength - x.start);
                if (x.length > 0) rt.regions.push_back(std::move(x));
            }
            s->tracks.push_back(std::move(rt));
        }
        return s;
    }
};

} // namespace musicbrew
