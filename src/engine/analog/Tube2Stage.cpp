// MusicBrew - wraps Airwindows Tube2 (MIT, Chris Johnson), unmodified.
// Each Airwindows effect defines the same global names, so each one lives in its own file.
#include "../../../engines/space-brew/src/core/airwindows/audioeffectx.h"
#define createEffectInstance airwindows_create_Tube2
#include "../../../vendor/airwindows/Tube2/Tube2.h"
#include "../../../vendor/airwindows/Tube2/Tube2.cpp"
#include "../../../vendor/airwindows/Tube2/Tube2Proc.cpp"
#undef createEffectInstance
#include "../../../engines/space-brew/src/core/Stage.hpp"

namespace musicbrew
{
namespace
{
struct StageTube2 final : spacebrew::Stage
{
    std::unique_ptr<Tube2> fx = std::make_unique<Tube2>(nullptr);
    void prepare(double sr) override { fx->setSampleRate((float) sr); }
    void process(float** in, float** out, int n) noexcept override { fx->processReplacing(in, out, n); }
    void set(int i, float v) noexcept override { if (i >= 0 && i < kNumParameters) fx->setParameter(i, v); }
    float get(int i) const noexcept override { return (i >= 0 && i < kNumParameters) ? fx->getParameter(i) : 0.0f; }
    int numParams() const noexcept override { return kNumParameters; }
};
}
std::unique_ptr<spacebrew::Stage> makeStage_Tube2() { return std::make_unique<StageTube2>(); }
} // namespace musicbrew
