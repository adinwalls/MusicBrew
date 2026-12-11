// MusicBrew - the song as the UI thread sees it: tracks, their regions and the tempo.
// Any change is turned into a fresh Snapshot for the engine with makeSnapshot().
#pragma once

#include "Drummer.hpp"
#include "Engine.hpp"
#include <string>

namespace musicbrew
{

struct Region
{
    std::shared_ptr<const AudioClip> clip;
    double startBeat = 0.0;
    int64_t offset = 0;      // samples trimmed off the front of the clip
    int64_t length = 0;      // samples played; 0: to the end of the clip
    bool muted = false;      // a take that is kept but not the one playing (another take covers this stretch)
    double fadeIn = 0.0, fadeOut = 0.0;   // seconds, set by the user (a trimmed or split edge always gets a few milliseconds)
    int64_t frames() const { const int64_t rest = std::max<int64_t>(0, (int64_t) clip->frames() - offset); return length > 0 ? std::min(length, rest) : rest; }
    // A double that has been lined up with its lead plays this instead: the same stretch of song, re-timed.
    // The take itself (clip) is kept, so the lining-up can be redone or switched off.
    std::shared_ptr<const AudioClip> aligned;
    uint64_t alignedFor = 0;     // what it was worked out from; when that changes it is worked out again
    // Audio that follows the tempo. When the tempo has moved away from the one the take was made at, `clip` is
    // the take re-timed (pitch unchanged) to last `rate` times as long, and `source` is the take itself, kept so
    // that every later change starts again from the original.
    bool follows = false;        // keeps its place in the bars when the tempo changes (recordings do; imported files only if asked)
    double tempo = 0.0;          // the tempo `clip` is in time with; 0: the song's tempo
    std::shared_ptr<const AudioClip> source;
    double rate = 1.0;
    const std::shared_ptr<const AudioClip>& take() const { return source ? source : clip; }
    const std::shared_ptr<const AudioClip>& playClip() const { return aligned ? aligned : clip; }
    int64_t playOffset() const { return aligned ? 0 : offset; }
    int64_t playFrames() const { return aligned ? std::min<int64_t>(frames(), (int64_t) aligned->frames()) : frames(); }
};

// A stretch of the timeline that plays a drum pattern, repeating it if the region is longer.
struct DrumRegion
{
    std::shared_ptr<const DrumPattern> pattern;
    double startBeat = 0.0, lengthBeats = 16.0;
};

// A part of the song (verse, chorus...). It runs from its first bar to the next section's, or the song's end.
struct Section
{
    std::string name;
    int startBar = 0;        // counted from the first bar line
};

struct Track
{
    std::string name;
    std::string kind = "audio";               // "audio" or "drums": picks the region colour
    // What the sound on the track seems to be ("Guitar", "Bass", "Vocal", "Keys", "Synth", "Drums"; empty: not known),
    // guessed from the audio unless the person chose it themselves.
    std::string sounds;
    bool soundsChosen = false;
    std::shared_ptr<TrackShared> shared = std::make_shared<TrackShared>();
    std::vector<Region> regions;
    // A double: a second take of another track (its lead), kept in time with it. `sync` is how tightly:
    // 0 off, 1 loose, 2 tight, 3 locked.
    std::shared_ptr<TrackShared> guide;
    int sync = 2;
    // Drum tracks: a kit, its mixer, and pattern regions.
    std::shared_ptr<const DrumKit> kit;
    std::string kitId;                // which kit ("big-rusty", "808"), for saving
    std::shared_ptr<DrumShared> drums;
    std::vector<DrumRegion> drumRegions;
    // A Drummer track: which groove it plays and where its pad is (groove -1: plays its regions as they are).
    int groove = -1;
    double loudness = 0.5, complexity = 0.5;
    // With sections, where the Feel pad sits in each one (same order as Session::sections; missing ones use the above).
    std::vector<std::pair<double, double>> sectionFeel;
    // The track's effects. The sound passes through them in this order: rider, pitch correction, harmonizer, amp, EQ, compressor, reverb and echo.
    std::shared_ptr<Insert> level;    // LevelBrew
    std::shared_ptr<Insert> tune;     // TuneBrew
    std::shared_ptr<Insert> insert;   // VoxBrew
    std::shared_ptr<Insert> amp;      // AmpBrew
    std::shared_ptr<Insert> eq;       // the EQ
    std::shared_ptr<Insert> comp;     // the compressor
    std::shared_ptr<Insert> space;    // SpaceBrew on this track alone (the Space knob is the shared one)
    std::shared_ptr<Insert> plugins[TrackRT::kPlugins];   // other people's plugins (LV2), after the track's own effects
    bool percussion = false;          // the drummer's shaker, cabasa or tambourine plays along
    DrummerStyle style;               // fills, swing, and half or double time
};

struct Session
{
    double tempo = 120.0;
    std::shared_ptr<Insert> masterPlugins[TrackRT::kPlugins];   // plugins on the whole mix
    double gridOffset = 0.0;          // beats from the start of the song to the first bar line, 0 to 4
    std::vector<Section> sections;    // none: the song is one piece
    // The song's key (root 0 = C .. 11 = B; -1: not known) and the other keys it might be, most likely first.
    int keyRoot = -1;
    bool keyMinor = false;
    std::vector<std::pair<int, bool>> keyChoices;
    std::vector<Track> tracks;

    // The song is as long as its longest track, in whole bars, and never shorter than 16 bars.
    double lengthBeats(double sampleRate) const
    {
        const double spb = sampleRate * 60.0 / tempo;
        double end = Engine::kMinBeats;
        for (const auto& t : tracks)
            for (const auto& r : t.regions) end = std::max(end, r.startBeat + (double) r.frames() / spb);
        return std::ceil(end / 4.0 - 1e-6) * 4.0;
    }

    Snapshot* makeSnapshot(double sampleRate) const
    {
        auto* s = new Snapshot;
        for (int i = 0; i < TrackRT::kPlugins; ++i) s->masterPlugins[i] = masterPlugins[i];
        s->samplesPerBeat = sampleRate * 60.0 / tempo;
        const double songBeats = lengthBeats(sampleRate);
        s->loopLength = (int64_t) std::llround(songBeats * s->samplesPerBeat);
        s->gridOffset = gridOffset * s->samplesPerBeat;
        for (const auto& t : tracks)
        {
            TrackRT rt;
            rt.shared = t.shared;
            rt.chain[0] = t.level; rt.chain[1] = t.tune; rt.chain[2] = t.insert; rt.chain[3] = t.amp; rt.chain[4] = t.eq; rt.chain[5] = t.comp; rt.chain[6] = t.space;
            for (int i = 0; i < TrackRT::kPlugins; ++i) rt.chain[7 + i] = t.plugins[i];
            for (const auto& r : t.regions)
            {
                if (r.muted) continue;
                RegionRT x;
                x.clip = r.playClip();
                x.start = (int64_t) std::llround(r.startBeat * s->samplesPerBeat);
                x.offset = r.playOffset();
                x.length = std::min<int64_t>(r.playFrames(), s->loopLength - x.start);
                // A cut edge would click, so it always fades over 3 ms; the user's own fades can be longer.
                const double cut = 0.003;
                x.fadeIn = (int64_t) std::llround(std::max(r.fadeIn, r.offset > 0 ? cut : 0.0) * sampleRate);
                x.fadeOut = (int64_t) std::llround(std::max(r.fadeOut, r.length > 0 ? cut : 0.0) * sampleRate);
                if (x.fadeIn + x.fadeOut > x.length) { const double k = (double) x.length / (double) (x.fadeIn + x.fadeOut); x.fadeIn = (int64_t) (x.fadeIn * k); x.fadeOut = (int64_t) (x.fadeOut * k); }
                if (x.length > 0) rt.regions.push_back(std::move(x));
            }
            if (t.kit && t.drums)
            {
                rt.kit = t.kit; rt.drums = t.drums;
                struct Raw { double beat; uint8_t piece; float velocity; };
                std::vector<Raw> raw;
                for (size_t ri = 0; ri < t.drumRegions.size(); ++ri)       // each plays until the next one starts; the last, to the end of the song
                {
                    const auto& r = t.drumRegions[ri];
                    const double until = ri + 1 < t.drumRegions.size() ? std::min(songBeats, gridOffset + t.drumRegions[ri + 1].startBeat) : songBeats;
                    for (double offset = 0.0; r.pattern && gridOffset + r.startBeat + offset < until; offset += std::max(1.0, r.pattern->lengthBeats))
                        for (const auto& h : r.pattern->hits)
                            if (h.beat < r.pattern->lengthBeats && gridOffset + r.startBeat + offset + h.beat < until - 1e-6)
                                raw.push_back({ gridOffset + r.startBeat + offset + h.beat, h.piece, h.velocity });
                }
                std::stable_sort(raw.begin(), raw.end(), [](const Raw& a, const Raw& b) { return a.beat < b.beat; });
                int robin[kPieces] = {};
                for (const auto& h : raw)
                {
                    const auto& piece = t.kit->pieces[h.piece];
                    const int layers = (int) piece.layers.size();
                    if (layers == 0) continue;
                    // The velocity picks a layer; inside a layer the level still moves a little.
                    const float x = h.velocity * (float) layers;
                    const int layer = std::clamp((int) std::ceil(x), 1, layers);
                    const float level = (piece.linearVelocity ? h.velocity : 0.6f + 0.4f * std::clamp(x - (float) (layer - 1), 0.0f, 1.0f)) * piece.gain;
                    const auto& robins = piece.layers[(size_t) layer - 1];
                    const float angle = (std::clamp(piece.pan, -1.0f, 1.0f) + 1.0f) * 0.25f * (float) M_PI;   // equal power, unity in the centre
                    HitRT out;
                    // A stroke with a run-up (a shaker's swoosh) starts early so its peak lands on the beat.
                    out.start = std::max<int64_t>(0, (int64_t) std::llround(h.beat * s->samplesPerBeat - piece.lead * sampleRate));
                    out.clip = robins[(size_t) (robin[h.piece]++ % (int) robins.size())].get();
                    out.gl = level * std::cos(angle) * (float) M_SQRT2; out.gr = level * std::sin(angle) * (float) M_SQRT2;
                    out.piece = h.piece; out.bus = (uint8_t) busOf(h.piece);
                    if (out.start < s->loopLength) rt.hits.push_back(out);
                }
                std::stable_sort(rt.hits.begin(), rt.hits.end(), [](const HitRT& a, const HitRT& b) { return a.start < b.start; });
            }
            s->tracks.push_back(std::move(rt));
        }
        return s;
    }
};

} // namespace musicbrew
