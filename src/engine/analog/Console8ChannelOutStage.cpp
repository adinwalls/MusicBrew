// MusicBrew - wraps Airwindows Console8ChannelOut (MIT, Chris Johnson), unmodified.
// Each Airwindows effect defines the same global names, so each one lives in its own file.
#include "../../../engines/space-brew/src/core/airwindows/audioeffectx.h"
#define createEffectInstance airwindows_create_Console8ChannelOut
#include "../../../vendor/airwindows/Console8ChannelOut/Console8ChannelOut.h"
#include "../../../vendor/airwindows/Console8ChannelOut/Console8ChannelOut.cpp"
#include "../../../vendor/airwindows/Console8ChannelOut/Console8ChannelOutProc.cpp"
#undef createEffectInstance
#include "../../../engines/space-brew/src/core/Stage.hpp"

namespace musicbrew
{
namespace
{
struct StageConsole8ChannelOut final : spacebrew::Stage
{
    std::unique_ptr<Console8ChannelOut> fx = std::make_unique<Console8ChannelOut>(nullptr);
    void prepare(double sr) override { fx->setSampleRate((float) sr); }
    void process(float** in, float** out, int n) noexcept override { fx->processReplacing(in, out, n); }
    void set(int i, float v) noexcept override { if (i >= 0 && i < kNumParameters) fx->setParameter(i, v); }
    float get(int i) const noexcept override { return (i >= 0 && i < kNumParameters) ? fx->getParameter(i) : 0.0f; }
    int numParams() const noexcept override { return kNumParameters; }
};
}
std::unique_ptr<spacebrew::Stage> makeStage_Console8ChannelOut() { return std::make_unique<StageConsole8ChannelOut>(); }
} // namespace musicbrew
