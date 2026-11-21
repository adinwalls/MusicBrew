// MusicBrew - an effect that sits on a track, before Drive, the fader and the console.
// Built-in effects (the Brew plugins' own engines) implement this; one day so will hosted plugins.
// An insert is created off the audio thread and handed to it inside a Snapshot.
#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace musicbrew
{

struct Insert
{
    virtual ~Insert() = default;
    virtual const char* type() const noexcept = 0;         // stable id, e.g. "voxbrew"
    virtual int latency() const noexcept { return 0; }     // samples; the track's audio is read this much early to make up for it
    // Audio thread, before process(): where in the song this block starts and whether the song is playing.
    virtual void locate(int64_t /*pos*/, bool /*running*/) noexcept {}
    // Audio thread, in place.
    virtual void process(float* l, float* r, int n) noexcept = 0;

    // Parameters are plain numbers shared with the interface through atomics.
    virtual int numParams() const noexcept = 0;
    virtual float param(int i) const noexcept = 0;
    virtual void setParam(int i, float v) noexcept = 0;

    std::atomic<bool> enabled { true };
};

} // namespace musicbrew
