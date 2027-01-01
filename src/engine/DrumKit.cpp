// MusicBrew - loading drum kits and patterns.
#include "DrumKit.hpp"
#include <atomic>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace musicbrew
{

static const char* const kPieceNames[kPieces] = { "kick", "snare", "rimshot", "sidestick", "hat_closed", "hat_hard", "hat_open", "hat_pedal",
                                                  "tom_hi", "tom_mid", "tom_lo", "crash", "crash2", "ride", "ride_bell",
                                                  "shaker_down", "shaker_up", "cabasa_soft", "cabasa_hard", "tambourine" };
static const uint8_t kPieceBus[kPieces] = { BusKick, BusSnare, BusSnare, BusSnare, BusHats, BusHats, BusHats, BusHats,
                                            BusToms, BusToms, BusToms, BusCymbals, BusCymbals, BusCymbals, BusCymbals,
                                            BusPercussion, BusPercussion, BusPercussion, BusPercussion, BusPercussion };
static const char* const kBusNames[kBuses] = { "Kick", "Snare", "Hi-hat", "Toms", "Cymbals", "Percussion" };

const char* pieceName(int piece) { return piece >= 0 && piece < kPieces ? kPieceNames[piece] : ""; }
int pieceFromName(const std::string& name)
{
    for (int i = 0; i < kPieces; ++i) if (name == kPieceNames[i]) return i;
    return -1;
}
std::shared_ptr<DrumPattern> DrumPattern::slice(double from, double length) const
{
    auto p = std::make_shared<DrumPattern>();
    p->name = name; p->tempo = tempo; p->lengthBeats = length; p->once = once;
    const double turn = std::max(1.0, lengthBeats);
    for (double offset = once ? 0.0 : std::floor(from / turn) * turn; offset < from + length && (!once || offset == 0.0); offset += turn)
        for (const auto& h : hits)
            if (const double at = offset + h.beat - from; h.beat < turn && at >= -1e-9 && at < length - 1e-9) p->hits.push_back({ std::max(0.0, at), h.piece, h.velocity });
    return p;
}
int busOf(int piece) { return piece >= 0 && piece < kPieces ? kPieceBus[piece] : BusKick; }
int chokeGroupOf(int piece)
{
    switch (piece)
    {
    case HatClosed: case HatHard: case HatPedal: case HatOpen: return 0;
    case ShakerDown: case ShakerUp: return 1;
    case CabasaSoft: case CabasaHard: return 2;
    case Tambourine: return 3;
    default: return -1;
    }
}
const char* busName(int bus) { return bus >= 0 && bus < kBuses ? kBusNames[bus] : ""; }

std::shared_ptr<const DrumKit> DrumKit::load(const std::string& folder, double engineRate, std::string& error)
{
    return load(std::vector<std::string> { folder }, engineRate, error);
}

std::shared_ptr<const DrumKit> DrumKit::load(const std::vector<std::string>& folders, double engineRate, std::string& error)
{
    namespace fs = std::filesystem;
    static std::atomic<uint64_t> nextId { 1 };
    auto kit = std::make_shared<DrumKit>();
    kit->id = nextId.fetch_add(1);
    if (folders.empty()) { error = "No kit folder given"; return nullptr; }
    kit->name = fs::path(folders.front()).filename().string();
    int found = 0;
    for (size_t fi = 0; fi < folders.size(); ++fi)
    {
        const std::string& folder = folders[fi];

        std::ifstream info(folder + "/kit.txt");
        for (std::string line; std::getline(info, line);)
        {
            std::istringstream in(line);
            std::string key; in >> key;
            if (key == "name") { if (fi == 0) std::getline(in >> std::ws, kit->name); }
            else if (key == "piece")
            {
                std::string piece, word; in >> piece;
                const int p = pieceFromName(piece);
                if (p < 0) continue;
                while (in >> word)
                {
                    if (word == "pan") in >> kit->pieces[(size_t) p].pan;
                    else if (word == "gain") in >> kit->pieces[(size_t) p].gain;
                    else if (word == "lead") in >> kit->pieces[(size_t) p].lead;
                    else if (word == "velocity") { std::string how; in >> how; kit->pieces[(size_t) p].linearVelocity = how == "linear"; }
                    else { std::string skip; in >> skip; }
                }
            }
        }

        for (int p = 0; p < kPieces; ++p)
            for (int layer = 1; layer <= 32; ++layer)
            {
                std::vector<std::shared_ptr<const AudioClip>> robins;
                for (int rr = 1; rr <= 16; ++rr)
                {
                    const std::string path = folder + "/" + kPieceNames[p] + "_v" + std::to_string(layer) + "_r" + std::to_string(rr) + ".flac";
                    std::error_code ec;
                    if (!fs::exists(path, ec)) break;
                    auto clip = AudioClip::load(path, engineRate, error, true);
                    if (!clip) return nullptr;
                    kit->totalFrames += clip->frames();
                    robins.push_back(std::move(clip));
                    ++found;
                }
                if (robins.empty()) break;
                kit->pieces[(size_t) p].layers.push_back(std::move(robins));
            }
    }
    if (found == 0) { error = "No drum samples were found in " + folders.front(); return nullptr; }
    return kit;
}

std::shared_ptr<const DrumPattern> DrumPattern::load(const std::string& path, std::string& error)
{
    std::ifstream f(path);
    if (!f) { error = "Could not open " + path; return nullptr; }
    auto pat = std::make_shared<DrumPattern>();
    pat->name = std::filesystem::path(path).stem().string();
    double last = 0.0;
    for (std::string line; std::getline(f, line);)
    {
        if (line.empty() || line[0] == '#') continue;
        std::istringstream in(line);
        std::string first; in >> first;
        if (first == "tempo") { in >> pat->tempo; continue; }
        if (first == "beats") { in >> pat->lengthBeats; continue; }
        if (first == "name") { std::getline(in >> std::ws, pat->name); continue; }
        std::string piece; double velocity = 0.8;
        in >> piece >> velocity;
        const int p = pieceFromName(piece);
        if (p < 0) continue;
        DrumHit h;
        try { h.beat = std::stod(first); } catch (...) { continue; }
        h.piece = (uint8_t) p;
        h.velocity = (float) std::min(1.0, std::max(0.0, velocity));
        last = std::max(last, h.beat);
        pat->hits.push_back(h);
    }
    if (pat->hits.empty()) { error = "No drum hits were found in " + path; return nullptr; }
    if (pat->lengthBeats <= last) pat->lengthBeats = std::ceil(last / 4.0 + 1e-9) * 4.0;
    if (pat->tempo < 40.0 || pat->tempo > 240.0) pat->tempo = 120.0;
    return pat;
}

} // namespace musicbrew
