// MusicBrew - VoxBrew, Adin's vocal harmonizer, built in as a track effect.
// The engine is VoxBrew's own (engines/vox-brew, framework-free); this only adapts it.
#pragma once

#include "Insert.hpp"
#include "../../engines/vox-brew/src/VoxPresets.h"

namespace musicbrew
{

class VoxInsert final : public Insert
{
public:
    explicit VoxInsert(double sampleRate);
    const char* type() const noexcept override { return "voxbrew"; }
    int latency() const noexcept override { return lat; }
    void process(float* l, float* r, int n) noexcept override;
    int numParams() const noexcept override { return voxbrew::pCount; }
    float param(int i) const noexcept override { return i >= 0 && i < voxbrew::pCount ? values[i].load(std::memory_order_relaxed) : 0.0f; }
    void setParam(int i, float v) noexcept override;
    void loadPreset(int index) noexcept;                    // any thread but the audio thread

    // For the display: what is being sung and what each voice is singing (fractional MIDI notes, 0 = silent).
    float inputNote() const noexcept { return engine.meterInput.load(std::memory_order_relaxed); }
    float voiceNote(int slot) const noexcept { return engine.meterVoice[(size_t) slot].load(std::memory_order_relaxed); }

private:
    voxbrew::Harmonizer engine;
    std::atomic<float> values[voxbrew::pCount];
    std::atomic<bool> dirty { true };
    int lat = 0;
    static constexpr int kChunk = 1024;
    float mono[kChunk];
};

} // namespace musicbrew
