// MusicBrew - wraps Airwindows Density2 (MIT, Chris Johnson), unmodified.
// Each Airwindows effect defines the same global names, so each one lives in its own file.
#include "../../../engines/space-brew/src/core/airwindows/audioeffectx.h"
#define createEffectInstance airwindows_create_Density2
#include "../../../vendor/airwindows/Density2/Density2.h"
#include "../../../vendor/airwindows/Density2/Density2.cpp"
#include "../../../vendor/airwindows/Density2/Density2Proc.cpp"
#undef createEffectInstance
#include "../../../engines/space-brew/src/core/Stage.hpp"

namespace musicbrew
{
namespace
{
struct StageDensity2 final : spacebrew::Stage
{
    std::unique_ptr<Density2> fx = std::make_unique<Density2>(nullptr);
    void prepare(double sr) override { fx->setSampleRate((float) sr); }
    void process(float** in, float** out, int n) noexcept override { fx->processReplacing(in, out, n); }
    void set(int i, float v) noexcept override { if (i >= 0 && i < kNumParameters) fx->setParameter(i, v); }
    float get(int i) const noexcept override { return (i >= 0 && i < kNumParameters) ? fx->getParameter(i) : 0.0f; }
    int numParams() const noexcept override { return kNumParameters; }
};
}
std::unique_ptr<spacebrew::Stage> makeStage_Density2() { return std::make_unique<StageDensity2>(); }
} // namespace musicbrew
