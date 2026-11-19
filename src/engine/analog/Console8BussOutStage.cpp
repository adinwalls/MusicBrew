// MusicBrew - wraps Airwindows Console8BussOut (MIT, Chris Johnson), unmodified.
// Each Airwindows effect defines the same global names, so each one lives in its own file.
#include "../../../engines/space-brew/src/core/airwindows/audioeffectx.h"
#define createEffectInstance airwindows_create_Console8BussOut
#include "../../../vendor/airwindows/Console8BussOut/Console8BussOut.h"
#include "../../../vendor/airwindows/Console8BussOut/Console8BussOut.cpp"
#include "../../../vendor/airwindows/Console8BussOut/Console8BussOutProc.cpp"
#undef createEffectInstance
#include "../../../engines/space-brew/src/core/Stage.hpp"

namespace musicbrew
{
namespace
{
struct StageConsole8BussOut final : spacebrew::Stage
{
    std::unique_ptr<Console8BussOut> fx = std::make_unique<Console8BussOut>(nullptr);
    void prepare(double sr) override { fx->setSampleRate((float) sr); }
    void process(float** in, float** out, int n) noexcept override { fx->processReplacing(in, out, n); }
    void set(int i, float v) noexcept override { if (i >= 0 && i < kNumParameters) fx->setParameter(i, v); }
    float get(int i) const noexcept override { return (i >= 0 && i < kNumParameters) ? fx->getParameter(i) : 0.0f; }
    int numParams() const noexcept override { return kNumParameters; }
};
}
std::unique_ptr<spacebrew::Stage> makeStage_Console8BussOut() { return std::make_unique<StageConsole8BussOut>(); }
} // namespace musicbrew
