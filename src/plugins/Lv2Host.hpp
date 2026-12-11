// MusicBrew - other people's plugins on a track or on the master (LV2 for now).
//
// A plugin is found by scanning the computer's LV2 folders, then loaded as an Insert like the built-in effects.
// Its own window, if it has one, opens as a separate window beside MusicBrew; plugins without a window show
// their controls as knobs. What the plugin was set to is saved with the song.
//
// Only effects are offered: one or two audio inputs and outputs. Instruments need notes, which MusicBrew does
// not have yet.
#pragma once

#include "../engine/Insert.hpp"

#include <memory>
#include <string>
#include <vector>

namespace musicbrew
{

struct PluginInfo
{
    std::string uri;         // what the plugin is known by, and what is saved in the song
    std::string name;
    std::string maker;
    bool hasWindow = false;  // it brings an interface of its own that MusicBrew can show
};

struct PluginKnob
{
    std::string name;
    float min = 0.0f, max = 1.0f, def = 0.0f;
    bool toggle = false, whole = false;      // an on/off switch; whole numbers only
};

class Lv2Insert : public Insert
{
public:
    // Every effect plugin on this computer, sorted by name. The first call scans the folders (a moment's work).
    static std::vector<PluginInfo> available();

    // Loads a plugin. Returns nullptr and fills `error` (a sentence for the person) if it cannot be used.
    // Never call on the audio thread.
    static std::shared_ptr<Lv2Insert> create(const std::string& uri, double sampleRate, std::string& error);

    ~Lv2Insert() override;
    const char* type() const noexcept override { return "plugin"; }
    int latency() const noexcept override;
    void process(float* l, float* r, int n) noexcept override;
    int numParams() const noexcept override;
    float param(int i) const noexcept override;
    void setParam(int i, float v) noexcept override;

    const PluginInfo& info() const noexcept;
    const std::vector<PluginKnob>& knobs() const noexcept;

    // Everything the plugin is set to, as text for the song file; and putting it back.
    std::string saveState() const;
    bool loadState(const std::string& text);

    // The plugin's own window. Call these, and idle() about 30 times a second while a window is open, from the
    // interface thread only. openWindow() returns false and fills `error` if there is nothing to show.
    bool openWindow(const std::string& title, std::string& error);
    void closeWindow();
    bool windowOpen() const noexcept;
    void idle();

private:
    Lv2Insert();
    struct Impl;
    std::unique_ptr<Impl> d;
};

} // namespace musicbrew
