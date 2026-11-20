// MusicBrew - wraps Airwindows Channel9 (MIT, Chris Johnson), unmodified.
// Each Airwindows effect defines the same global names, so each one lives in its own file.
#include "../../../engines/space-brew/src/core/airwindows/audioeffectx.h"
#define createEffectInstance airwindows_create_Channel9
#define int2string(value, text, len) float2string((float) (value), text, len)   // not in the small API stand-in; only used for a label
#include "../../../vendor/airwindows/Channel9/Channel9.h"
#include "../../../vendor/airwindows/Channel9/Channel9.cpp"
#include "../../../vendor/airwindows/Channel9/Channel9Proc.cpp"
#undef createEffectInstance
#include "../../../engines/space-brew/src/core/Stage.hpp"

namespace musicbrew
{
namespace
{
struct StageChannel9 final : spacebrew::Stage
{
    std::unique_ptr<Channel9> fx = std::make_unique<Channel9>(nullptr);
    void prepare(double sr) override { fx->setSampleRate((float) sr); }
    void process(float** in, float** out, int n) noexcept override { fx->processReplacing(in, out, n); }
    void set(int i, float v) noexcept override { if (i >= 0 && i < kNumParameters) fx->setParameter(i, v); }
    float get(int i) const noexcept override { return (i >= 0 && i < kNumParameters) ? fx->getParameter(i) : 0.0f; }
    int numParams() const noexcept override { return kNumParameters; }
};
}
std::unique_ptr<spacebrew::Stage> makeStage_Channel9() { return std::make_unique<StageChannel9>(); }
} // namespace musicbrew
