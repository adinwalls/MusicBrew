// MusicBrew - VoxBrew as a built-in track effect.
#include "VoxInsert.hpp"
#include <algorithm>

namespace musicbrew
{
using namespace voxbrew;

VoxInsert::VoxInsert(double sampleRate)
{
    for (int i = 0; i < pCount; ++i) values[i].store(kSpecs[i].def);
    engine.prepare(sampleRate);
    engine.setLowLatency(false);          // mixing, not live monitoring: every grain stays time-aligned
    lat = engine.getLatencySamples();
    float v[pCount]; for (int i = 0; i < pCount; ++i) v[i] = values[i].load();
    engine.setParams(toEngine(v));
}

void VoxInsert::setParam(int i, float v) noexcept
{
    if (i < 0 || i >= pCount || kSpecs[i].kind == kOutput || i == pLowLatency) return;
    if (i == pMode) v = (float) kModeAuto;   // MusicBrew has no MIDI tracks yet, so the voices follow the singer
    values[i].store(std::clamp(v, kSpecs[i].min, kSpecs[i].max), std::memory_order_relaxed);
    dirty.store(true, std::memory_order_release);
}

void VoxInsert::loadPreset(int index) noexcept
{
    if (index < 0 || index >= kNumPresets) return;
    float v[pCount]; for (int i = 0; i < pCount; ++i) v[i] = kSpecs[i].def;
    v[pKey] = values[pKey].load(); v[pScale] = values[pScale].load();    // the key belongs to the song, not the sound
    applyPreset(index, v);
    v[pKey] = values[pKey].load(); v[pMode] = (float) kModeAuto; v[pLowLatency] = 0.0f;
    for (int i = 0; i < pCount; ++i) values[i].store(v[i], std::memory_order_relaxed);
    dirty.store(true, std::memory_order_release);
}

void VoxInsert::process(float* l, float* r, int n) noexcept
{
    if (dirty.exchange(false, std::memory_order_acquire))
    {
        float v[pCount]; for (int i = 0; i < pCount; ++i) v[i] = values[i].load(std::memory_order_relaxed);
        engine.setParams(toEngine(v));
    }
    engine.setTimeline(false, false, 0.0);
    for (int done = 0; done < n;)
    {
        const int len = std::min(n - done, kChunk);
        for (int i = 0; i < len; ++i) mono[i] = 0.5f * (l[done + i] + r[done + i]);
        engine.process(mono, l + done, r + done, len);
        done += len;
    }
}

} // namespace musicbrew
