// MusicBrew's test instrument (LV2): one sine voice that plays the last key pressed, at the level of the Level
// control times how hard the key was hit. tests/lv2_test.cpp loads it through MusicBrew's plugin host.
#include <lv2/atom/atom.h>
#include <lv2/atom/util.h>
#include <lv2/core/lv2.h>
#include <lv2/midi/midi.h>
#include <lv2/urid/urid.h>

#include <cmath>
#include <cstring>

namespace
{

struct Synth
{
    double rate = 48000.0, phase = 0.0, hz = 440.0;
    float gain = 0.0f;
    int note = -1;
    LV2_URID midiEvent = 0;
    const LV2_Atom_Sequence* notes = nullptr;
    const float* level = nullptr;
    float* left = nullptr;
    float* right = nullptr;

    void render(uint32_t from, uint32_t to)
    {
        const float g = gain * (level ? *level : 0.5f);
        for (uint32_t i = from; i < to; ++i)
        {
            const float v = note >= 0 ? g * (float) std::sin(2.0 * M_PI * phase) : 0.0f;
            phase += hz / rate; if (phase >= 1.0) phase -= 1.0;
            left[i] = v; right[i] = v;
        }
    }
};

LV2_Handle instantiate(const LV2_Descriptor*, double rate, const char*, const LV2_Feature* const* features)
{
    LV2_URID_Map* map = nullptr;
    for (int i = 0; features && features[i]; ++i) if (!std::strcmp(features[i]->URI, LV2_URID__map)) map = (LV2_URID_Map*) features[i]->data;
    if (!map) return nullptr;
    auto* s = new Synth;
    s->rate = rate;
    s->midiEvent = map->map(map->handle, LV2_MIDI__MidiEvent);
    return s;
}

void connect(LV2_Handle h, uint32_t port, void* data)
{
    auto* s = (Synth*) h;
    switch (port)
    {
        case 0: s->notes = (const LV2_Atom_Sequence*) data; break;
        case 1: s->level = (const float*) data; break;
        case 2: s->left = (float*) data; break;
        case 3: s->right = (float*) data; break;
    }
}

void run(LV2_Handle h, uint32_t n)
{
    auto* s = (Synth*) h;
    uint32_t at = 0;
    if (s->notes)
        LV2_ATOM_SEQUENCE_FOREACH (s->notes, ev)
        {
            if (ev->body.type != s->midiEvent || ev->body.size < 3) continue;
            const uint8_t* m = (const uint8_t*) (ev + 1);
            const uint32_t when = (uint32_t) ev->time.frames < n ? (uint32_t) ev->time.frames : n;
            s->render(at, when); at = when;
            const uint8_t kind = m[0] & 0xF0;
            if (kind == 0x90 && m[2] > 0) { s->note = m[1]; s->hz = 440.0 * std::pow(2.0, (m[1] - 69) / 12.0); s->gain = m[2] / 127.0f; }
            else if ((kind == 0x80 || kind == 0x90) && m[1] == s->note) s->note = -1;
            else if (kind == 0xB0 && m[1] == 123) s->note = -1;
        }
    s->render(at, n);
}

void cleanup(LV2_Handle h) { delete (Synth*) h; }

const LV2_Descriptor descriptor = { "urn:musicbrew:test-synth", instantiate, connect, nullptr, run, nullptr, cleanup, nullptr };

} // namespace

extern "C" LV2_SYMBOL_EXPORT const LV2_Descriptor* lv2_descriptor(uint32_t index) { return index == 0 ? &descriptor : nullptr; }
