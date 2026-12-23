// Lv2Host.hpp for the tablet: Linux plugins do not run on Android, so there are none to offer and none can be made.
// Songs that use them keep them: AppController saves back what it could not load.
#include "../src/plugins/Lv2Host.hpp"

namespace musicbrew
{
struct Lv2Insert::Impl { PluginInfo info; std::vector<PluginKnob> knobs; };
std::vector<PluginInfo> Lv2Insert::available(bool) { return {}; }
std::shared_ptr<Lv2Insert> Lv2Insert::create(const std::string&, double, std::string& error, bool) { error = "Plugins do not run on a tablet."; return nullptr; }
Lv2Insert::Lv2Insert() : d(std::make_unique<Impl>()) {}
Lv2Insert::~Lv2Insert() = default;
int Lv2Insert::latency() const noexcept { return 0; }
void Lv2Insert::process(float*, float*, int) noexcept {}
void Lv2Insert::play(const Event*, int, float*, float*, int) noexcept {}
int Lv2Insert::numParams() const noexcept { return 0; }
float Lv2Insert::param(int) const noexcept { return 0.0f; }
void Lv2Insert::setParam(int, float) noexcept {}
const PluginInfo& Lv2Insert::info() const noexcept { return d->info; }
const std::vector<PluginKnob>& Lv2Insert::knobs() const noexcept { return d->knobs; }
std::string Lv2Insert::saveState() const { return {}; }
bool Lv2Insert::loadState(const std::string&) { return false; }
bool Lv2Insert::openWindow(const std::string&, std::string&) { return false; }
void Lv2Insert::closeWindow() {}
bool Lv2Insert::windowOpen() const noexcept { return false; }
void Lv2Insert::idle() {}
} // namespace musicbrew
