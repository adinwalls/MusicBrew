// MusicBrew - wraps Airwindows Console8BussIn (MIT, Chris Johnson), unmodified.
// Each Airwindows effect defines the same global names, so each one lives in its own file.
#include "../../../engines/space-brew/src/core/airwindows/audioeffectx.h"
#define createEffectInstance airwindows_create_Console8BussIn
#include "../../../vendor/airwindows/Console8BussIn/Console8BussIn.h"
#include "../../../vendor/airwindows/Console8BussIn/Console8BussIn.cpp"
#include "../../../vendor/airwindows/Console8BussIn/Console8BussInProc.cpp"
#undef createEffectInstance
#include "../../../engines/space-brew/src/core/Stage.hpp"

namespace musicbrew
{
namespace
{
struct StageConsole8BussIn final : spacebrew::Stage
{
    std::unique_ptr<Console8BussIn> fx = std::make_unique<Console8BussIn>(nullptr);
    void prepare(double sr) override { fx->setSampleRate((float) sr); }
    void process(float** in, float** out, int n) noexcept override { fx->processReplacing(in, out, n); }
    void set(int i, float v) noexcept override { if (i >= 0 && i < kNumParameters) fx->setParameter(i, v); }
    float get(int i) const noexcept override { return (i >= 0 && i < kNumParameters) ? fx->getParameter(i) : 0.0f; }
    int numParams() const noexcept override { return kNumParameters; }
};
}
std::unique_ptr<spacebrew::Stage> makeStage_Console8BussIn() { return std::make_unique<StageConsole8BussIn>(); }
} // namespace musicbrew
