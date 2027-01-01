// MusicBrew - a sampled drum kit and the patterns it plays.
// A kit is a folder of mono hits named <piece>_v<layer>_r<round robin>.flac plus kit.txt
// (see tools/kits/build_kit.py). Once loaded it never changes, so the audio thread reads it freely.
#pragma once

#include "AudioClip.hpp"
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace musicbrew
{

enum Piece : uint8_t { Kick, Snare, Rimshot, Sidestick, HatClosed, HatHard, HatOpen, HatPedal,
                       TomHi, TomMid, TomLo, Crash, Crash2, Ride, RideBell,
                       ShakerDown, ShakerUp, CabasaSoft, CabasaHard, Tambourine, kPieces };
// The kit mixer groups the pieces into six channels; the last is the drummer's shaken percussion.
enum Bus : uint8_t { BusKick, BusSnare, BusHats, BusToms, BusCymbals, BusPercussion, kBuses };

const char* pieceName(int piece);
int pieceFromName(const std::string& name);   // -1 if unknown
int busOf(int piece);
// Pieces that stop each other when played (an open hat closing, one shaker stroke into the next); -1: none.
int chokeGroupOf(int piece);
const char* busName(int bus);

struct DrumKit
{
    struct PieceData
    {
        std::vector<std::vector<std::shared_ptr<const AudioClip>>> layers;   // [velocity layer][round robin], soft to hard
        float pan = 0.0f;                                                     // -1 left .. 1 right
        float gain = 1.0f;
        float lead = 0.0f;                // seconds from the start of the sample to the stroke: started this early
        bool linearVelocity = false;      // level follows velocity all the way down (one-layer percussion)
    };
    uint64_t id = 0;                      // unique per loaded kit; lets the audio thread notice a kit change
    std::string name;
    std::array<PieceData, kPieces> pieces;
    long totalFrames = 0;

    // Reads a kit folder and converts it to `engineRate`. Slow (decodes every hit): never on the audio thread.
    static std::shared_ptr<const DrumKit> load(const std::string& folder, double engineRate, std::string& error);
    // Several folders make one kit (the drums, then the percussion); later folders add pieces.
    static std::shared_ptr<const DrumKit> load(const std::vector<std::string>& folders, double engineRate, std::string& error);
};

struct DrumHit
{
    double beat = 0.0;
    uint8_t piece = Kick;
    float velocity = 0.8f;                // 0..1
};

struct DrumPattern
{
    std::string name;
    double tempo = 120.0;                 // the tempo it was played at (a suggestion; hits are stored in beats)
    double lengthBeats = 16.0;
    std::vector<DrumHit> hits;
    bool once = false;                    // a whole performance (from a MIDI file): played through, not repeated, and the song lasts until its end

    // A stretch of what this pattern plays when it is repeated over and over, as a pattern of its own.
    std::shared_ptr<DrumPattern> slice(double from, double length) const;

    // Text format: "tempo <bpm>", "beats <length>", then one "<beat> <piece> <velocity 0..1>" per line.
    static std::shared_ptr<const DrumPattern> load(const std::string& path, std::string& error);
};

} // namespace musicbrew
