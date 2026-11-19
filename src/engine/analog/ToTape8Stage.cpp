// MusicBrew - wraps Airwindows ToTape8 (MIT, Chris Johnson), unmodified.
// Each Airwindows effect defines the same global names, so each one lives in its own file.
#include "../../../engines/space-brew/src/core/airwindows/audioeffectx.h"
#define createEffectInstance airwindows_create_ToTape8
#include "../../../vendor/airwindows/ToTape8/ToTape8.h"
#include "../../../vendor/airwindows/ToTape8/ToTape8.cpp"
#include "../../../vendor/airwindows/ToTape8/ToTape8Proc.cpp"
#undef createEffectInstance
#include "../../../engines/space-brew/src/core/Stage.hpp"

namespace musicbrew
{
namespace
{
struct StageToTape8 final : spacebrew::Stage
{
    std::unique_ptr<ToTape8> fx = std::make_unique<ToTape8>(nullptr);
    void prepare(double sr) override { fx->setSampleRate((float) sr); }
    void process(float** in, float** out, int n) noexcept override { fx->processReplacing(in, out, n); }
    void set(int i, float v) noexcept override { if (i >= 0 && i < kNumParameters) fx->setParameter(i, v); }
    float get(int i) const noexcept override { return (i >= 0 && i < kNumParameters) ? fx->getParameter(i) : 0.0f; }
    int numParams() const noexcept override { return kNumParameters; }
};
}
std::unique_ptr<spacebrew::Stage> makeStage_ToTape8() { return std::make_unique<StageToTape8>(); }
} // namespace musicbrew
