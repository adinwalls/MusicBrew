// MusicBrew - builds the analog signal path.
#include "Analog.hpp"
#include <algorithm>

namespace musicbrew
{
std::unique_ptr<spacebrew::Stage> makeStage_Console8ChannelIn();
std::unique_ptr<spacebrew::Stage> makeStage_Console8ChannelOut();
std::unique_ptr<spacebrew::Stage> makeStage_Console8BussIn();
std::unique_ptr<spacebrew::Stage> makeStage_Console8BussOut();
std::unique_ptr<spacebrew::Stage> makeStage_ToTape8();

void setTapeAmount(spacebrew::Stage& tape, float amount, bool master) noexcept
{
    amount = std::clamp(amount, 0.0f, 1.0f);
    tape.set(kTapeInput, 0.5f + 0.22f * amount);
    tape.set(kTapeOutput, 0.5f - 0.17f * amount);
    tape.set(kTapeHeadBump, 0.35f + 0.25f * amount);
    // Flutter is a pitch wobble: lovely on a whole mix, but on separate tracks it makes them drift
    // against each other, so the channels get very little of it.
    tape.set(kTapeFlutter, master ? 0.2f + 0.2f * amount : 0.1f);
}

std::unique_ptr<ChannelStrip> makeChannelStrip(double sampleRate)
{
    auto s = std::make_unique<ChannelStrip>();
    s->in = makeStage_Console8ChannelIn();
    s->tape = makeStage_ToTape8();
    s->out = makeStage_Console8ChannelOut();
    for (auto* st : { s->in.get(), s->tape.get(), s->out.get() }) st->prepare(sampleRate);
    s->out->set(0, 0.5f);                    // Console8's own fader at unity: the track fader sits before it
    return s;
}

std::unique_ptr<MasterStrip> makeMasterStrip(double sampleRate, int maxBlock)
{
    auto m = std::make_unique<MasterStrip>();
    m->busIn = makeStage_Console8BussIn();
    m->tape = makeStage_ToTape8();
    m->busOut = makeStage_Console8BussOut();
    for (auto* st : { m->busIn.get(), m->tape.get(), m->busOut.get() }) st->prepare(sampleRate);
    m->busOut->set(0, 0.5f);
    m->space.createAllSpaces();
    m->space.prepare(sampleRate, maxBlock);
    m->space.setDelayOn(false);
    m->space.setReverbMix(1.0f);
    return m;
}

} // namespace musicbrew
