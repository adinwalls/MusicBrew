// MusicBrew - hosting LV2 plugins. See Lv2Host.hpp.
#include "Lv2Host.hpp"

#include <lilv/lilv.h>
#include <lv2/atom/atom.h>
#include <lv2/buf-size/buf-size.h>
#include <lv2/core/lv2.h>
#include <lv2/data-access/data-access.h>
#include <lv2/instance-access/instance-access.h>
#include <lv2/midi/midi.h>
#include <lv2/options/options.h>
#include <lv2/parameters/parameters.h>
#include <lv2/port-props/port-props.h>
#include <lv2/state/state.h>
#include <lv2/ui/ui.h>
#include <lv2/urid/urid.h>
#include <lv2/worker/worker.h>

#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <dlfcn.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <mutex>

namespace musicbrew
{

namespace
{

constexpr int kMaxBlock = 4096;          // the most samples handed to a plugin in one go
constexpr uint32_t kAtomBytes = 32768;   // room for the messages a plugin and its window pass through the host

// One LV2 "world" for the whole program: the list of installed plugins, and the table that turns the
// long names LV2 uses for things into small numbers.
struct World
{
    LilvWorld* world = nullptr;
    std::mutex lock;
    std::vector<std::string> names;      // number n is names[n - 1]
    LV2_URID_Map map { this, &World::mapFn };
    LV2_URID_Unmap unmap { this, &World::unmapFn };
    LilvNode *audio, *control, *atom, *input, *output, *optional, *notOnGui, *designation, *enabledPort, *freeWheel,
             *latency, *toggled, *integer, *x11ui, *workerSchedule, *reportsLatency, *midiEvent;
    LV2_URID midiEventId = 0;
    LV2_URID atomFloat, atomDouble, atomInt, atomLong, atomChunk, atomSequence, atomEventTransfer, sampleRate, minBlock, maxBlock,
             nominalBlock, sequenceSize, scaleFactor;

    static LV2_URID mapFn(LV2_URID_Map_Handle h, const char* uri)
    {
        auto* w = static_cast<World*>(h);
        std::lock_guard<std::mutex> g(w->lock);
        for (size_t i = 0; i < w->names.size(); ++i) if (w->names[i] == uri) return (LV2_URID) (i + 1);
        w->names.emplace_back(uri);
        return (LV2_URID) w->names.size();
    }
    static const char* unmapFn(LV2_URID_Unmap_Handle h, LV2_URID id)
    {
        auto* w = static_cast<World*>(h);
        std::lock_guard<std::mutex> g(w->lock);
        return id >= 1 && id <= w->names.size() ? w->names[id - 1].c_str() : nullptr;   // strings are never removed
    }

    World()
    {
        names.reserve(4096);             // so the pointers unmap hands out stay good
        world = lilv_world_new();
        lilv_world_load_all(world);
        auto n = [this](const char* uri) { return lilv_new_uri(world, uri); };
        audio = n(LV2_CORE__AudioPort); control = n(LV2_CORE__ControlPort); atom = n(LV2_ATOM__AtomPort);
        input = n(LV2_CORE__InputPort); output = n(LV2_CORE__OutputPort); optional = n(LV2_CORE__connectionOptional);
        notOnGui = n(LV2_PORT_PROPS__notOnGUI); designation = n(LV2_CORE__designation); enabledPort = n(LV2_CORE__enabled);
        freeWheel = n(LV2_CORE__freeWheeling); latency = n(LV2_CORE__latency); toggled = n(LV2_CORE__toggled);
        integer = n(LV2_CORE__integer); x11ui = n(LV2_UI__X11UI); workerSchedule = n(LV2_WORKER__schedule);
        reportsLatency = n(LV2_CORE__reportsLatency); midiEvent = n(LV2_MIDI__MidiEvent);
        auto m = [this](const char* uri) { return mapFn(this, uri); };
        atomFloat = m(LV2_ATOM__Float); atomDouble = m(LV2_ATOM__Double); atomInt = m(LV2_ATOM__Int); atomLong = m(LV2_ATOM__Long);
        atomChunk = m(LV2_ATOM__Chunk); atomSequence = m(LV2_ATOM__Sequence); atomEventTransfer = m(LV2_ATOM__eventTransfer);
        sampleRate = m(LV2_PARAMETERS__sampleRate); minBlock = m(LV2_BUF_SIZE__minBlockLength); maxBlock = m(LV2_BUF_SIZE__maxBlockLength);
        nominalBlock = m(LV2_BUF_SIZE__nominalBlockLength); sequenceSize = m(LV2_BUF_SIZE__sequenceSize); scaleFactor = m(LV2_UI__scaleFactor);
        midiEventId = m(LV2_MIDI__MidiEvent);
    }
};

World& world()
{
    static World* w = new World;         // kept for the life of the program: plugins may still be running at exit
    return *w;
}

std::string text(const LilvNode* node) { return node && lilv_node_as_string(node) ? lilv_node_as_string(node) : ""; }

// How many audio inputs and outputs a plugin has.
void countAudio(World& w, const LilvPlugin* p, int& ins, int& outs)
{
    ins = outs = 0;
    for (uint32_t i = 0; i < lilv_plugin_get_num_ports(p); ++i)
    {
        const LilvPort* port = lilv_plugin_get_port_by_index(p, i);
        if (!lilv_port_is_a(p, port, w.audio)) continue;
        if (lilv_port_is_a(p, port, w.input)) ++ins; else if (lilv_port_is_a(p, port, w.output)) ++outs;
    }
}

// The first atom input that takes MIDI, or -1.
int midiInput(World& w, const LilvPlugin* p)
{
    for (uint32_t i = 0; i < lilv_plugin_get_num_ports(p); ++i)
    {
        const LilvPort* port = lilv_plugin_get_port_by_index(p, i);
        if (lilv_port_is_a(p, port, w.atom) && lilv_port_is_a(p, port, w.input) && lilv_port_supports_event(p, port, w.midiEvent)) return (int) i;
    }
    return -1;
}

bool isEffect(int ins, int outs) { return ins >= 1 && ins <= 2 && outs >= 1 && outs <= 2; }
bool isInstrument(int ins, int outs, int midi) { return ins == 0 && outs >= 1 && outs <= 2 && midi >= 0; }

const LilvUI* findWindow(World& w, const LilvUIs* uis)
{
    LILV_FOREACH (uis, i, uis)
    {
        const LilvUI* ui = lilv_uis_get(uis, i);
        if (lilv_ui_is_a(ui, w.x11ui)) return ui;
    }
    return nullptr;
}

// The first required feature of `subject` that is not in `known`, or empty.
std::string missingFeature(World& w, const LilvNode* subject, std::initializer_list<const char*> known)
{
    LilvNode* required = lilv_new_uri(w.world, LV2_CORE__requiredFeature);
    LilvNodes* list = lilv_world_find_nodes(w.world, subject, required, nullptr);
    std::string missing;
    LILV_FOREACH (nodes, i, list)
    {
        const std::string uri = text(lilv_nodes_get(list, i));
        if (std::none_of(known.begin(), known.end(), [&](const char* k) { return uri == k; })) { missing = uri; break; }
    }
    lilv_nodes_free(list);
    lilv_node_free(required);
    return missing;
}

} // namespace

struct Lv2Insert::Impl
{
    enum Kind { Unused, AudioIn, AudioOut, ControlIn, ControlOut, AtomIn, AtomOut };
    struct Port { Kind kind = Unused; std::string symbol; int audioIndex = 0; };

    World& w = world();
    const LilvPlugin* plugin = nullptr;
    PluginInfo info;
    double rate = 48000.0;
    int ins = 0, outs = 0, copies = 1;           // a one-in, one-out plugin runs twice, once for each side
    LilvInstance* inst[2] = { nullptr, nullptr };
    std::vector<Port> ports;
    std::unique_ptr<float[]> values;             // one per port: the control ports' numbers
    std::vector<int> knobPorts;                  // the control inputs shown as knobs
    std::vector<PluginKnob> knobList;
    int latencyPort = -1, firstAtomIn = -1;
    bool instrument = false;
    int midiPort = -1;                           // an instrument's MIDI input
    std::vector<std::vector<uint64_t>> atomBuf[2];   // per copy, per port (empty unless an atom port)
    std::vector<float> in[2][2], out[2][2];      // [copy][channel]

    // What a plugin may ask of the host.
    float optRate = 48000.0f; int32_t optMin = 1, optMax = kMaxBlock, optNominal = 256, optSequence = (int32_t) kAtomBytes;
    LV2_Options_Option options[6] {};
    LV2_Worker_Schedule schedule[2] {};
    struct WorkerOf { Impl* self; int copy; } workerOf[2] {};
    const LV2_Worker_Interface* worker[2] = { nullptr, nullptr };
    std::vector<std::vector<char>> replies[2];   // a worker's answers, handed back after the block
    LV2_Feature fMap {}, fUnmap {}, fOptions {}, fBounded {}, fWorker[2] {}, fLive {};
    const LV2_Feature* features[2][8] {};

    // Messages from the plugin's window to the plugin, picked up by the audio thread.
    std::mutex fromWindowLock;
    std::vector<uint8_t> fromWindow;

    // The plugin's own window.
    Display* display = nullptr;
    Window window = 0;
    Atom wmDelete = 0;
    void* library = nullptr;
    const LV2UI_Descriptor* uiDescriptor = nullptr;
    LV2UI_Handle ui = nullptr;
    const LV2UI_Idle_Interface* uiIdle = nullptr;
    const LV2UI_Resize* uiResizes = nullptr;
    LV2UI_Resize hostResize {};
    std::vector<float> shown;                    // what the window was last told each control is at
    int width = 0, height = 0;

    ~Impl()
    {
        for (int c = 0; c < copies; ++c) if (inst[c]) { lilv_instance_deactivate(inst[c]); lilv_instance_free(inst[c]); }
    }

    static LV2_Worker_Status scheduleWork(LV2_Worker_Schedule_Handle h, uint32_t size, const void* data)
    {
        // The work is done on the spot and its answer handed back after the block. That is simple and always
        // right; a plugin that does something slow here (loading a file) can make one click while it does.
        auto* of = static_cast<WorkerOf*>(h);
        Impl& d = *of->self;
        if (!d.worker[of->copy]) return LV2_WORKER_ERR_UNKNOWN;
        return d.worker[of->copy]->work(lilv_instance_get_handle(d.inst[of->copy]), &Impl::respond, of, size, data);
    }
    static LV2_Worker_Status respond(LV2_Worker_Respond_Handle h, uint32_t size, const void* data)
    {
        auto* of = static_cast<WorkerOf*>(h);
        const char* bytes = static_cast<const char*>(data);
        of->self->replies[of->copy].emplace_back(bytes, bytes + size);
        return LV2_WORKER_SUCCESS;
    }

    static const void* portValue(const char* symbol, void* user, uint32_t* size, uint32_t* type)
    {
        auto* d = static_cast<Impl*>(user);
        for (size_t i = 0; i < d->ports.size(); ++i)
            if (d->ports[i].kind == ControlIn && d->ports[i].symbol == symbol) { *size = sizeof(float); *type = d->w.atomFloat; return &d->values[i]; }
        *size = 0; *type = 0;
        return nullptr;
    }
    static void setPortValue(const char* symbol, void* user, const void* value, uint32_t size, uint32_t type)
    {
        auto* d = static_cast<Impl*>(user);
        float v;
        if (type == d->w.atomFloat && size == sizeof(float)) v = *static_cast<const float*>(value);
        else if (type == d->w.atomDouble && size == sizeof(double)) v = (float) *static_cast<const double*>(value);
        else if (type == d->w.atomInt && size == sizeof(int32_t)) v = (float) *static_cast<const int32_t*>(value);
        else if (type == d->w.atomLong && size == sizeof(int64_t)) v = (float) *static_cast<const int64_t*>(value);
        else return;
        for (size_t i = 0; i < d->ports.size(); ++i) if (d->ports[i].kind == ControlIn && d->ports[i].symbol == symbol) d->values[i] = v;
    }

    // The plugin's window telling the host something: a control moved, or a message for the plugin.
    static void fromUi(LV2UI_Controller controller, uint32_t port, uint32_t size, uint32_t protocol, const void* buffer)
    {
        auto* d = static_cast<Impl*>(controller);
        if (port >= d->ports.size()) return;
        if (protocol == 0 && size == sizeof(float) && d->ports[port].kind == ControlIn)
        {
            d->values[port] = *static_cast<const float*>(buffer);
            if (port < d->shown.size()) d->shown[port] = d->values[port];
        }
        else if (protocol == d->w.atomEventTransfer && (int) port == d->firstAtomIn && size >= sizeof(LV2_Atom))
        {
            std::lock_guard<std::mutex> g(d->fromWindowLock);
            if (d->fromWindow.size() + size + 16 > kAtomBytes / 2) return;      // the plugin is not running, or is far behind
            const auto* bytes = static_cast<const uint8_t*>(buffer);
            d->fromWindow.insert(d->fromWindow.end(), bytes, bytes + size);
            d->fromWindow.resize((d->fromWindow.size() + 7) & ~(size_t) 7);     // each message starts on a multiple of 8
        }
    }
    static int uiResized(LV2UI_Feature_Handle h, int width, int height)
    {
        auto* d = static_cast<Impl*>(h);
        if (!d->display || !d->window || width < 1 || height < 1) return 1;
        d->width = width; d->height = height;
        XResizeWindow(d->display, d->window, (unsigned) width, (unsigned) height);
        XFlush(d->display);
        return 0;
    }

    // `events`: an instrument's MIDI for this block, in order of frame, each before n.
    void run(int copy, int n, const PluginInstrument::Event* events = nullptr, int count = 0) noexcept
    {
        for (size_t i = 0; i < ports.size(); ++i)
        {
            if (ports[i].kind != AtomIn && ports[i].kind != AtomOut) continue;
            auto* seq = reinterpret_cast<LV2_Atom_Sequence*>(atomBuf[copy][i].data());
            if (ports[i].kind == AtomOut) { seq->atom.size = kAtomBytes - sizeof(LV2_Atom); seq->atom.type = w.atomChunk; continue; }
            seq->atom.type = w.atomSequence; seq->atom.size = sizeof(LV2_Atom_Sequence_Body);
            seq->body.unit = 0; seq->body.pad = 0;
            if ((int) i == firstAtomIn && copy == 0 && fromWindowLock.try_lock())
            {
                // Each waiting message becomes an event at the start of this block.
                uint8_t* write = reinterpret_cast<uint8_t*>(seq) + sizeof(LV2_Atom_Sequence);
                size_t at = 0;
                while (at + sizeof(LV2_Atom) <= fromWindow.size())
                {
                    const auto* a = reinterpret_cast<const LV2_Atom*>(fromWindow.data() + at);
                    const size_t whole = sizeof(LV2_Atom) + a->size, padded = (whole + 7) & ~(size_t) 7;
                    if (at + whole > fromWindow.size()) break;
                    auto* ev = reinterpret_cast<LV2_Atom_Event*>(write);
                    ev->time.frames = 0;
                    std::memcpy(&ev->body, a, whole);
                    const size_t evBytes = (sizeof(int64_t) + whole + 7) & ~(size_t) 7;
                    write += evBytes; seq->atom.size += (uint32_t) evBytes;
                    at += padded;
                }
                fromWindow.clear();
                fromWindowLock.unlock();
            }
            if ((int) i == midiPort && copy == 0)
            {
                // The notes, after the window's messages (which are all at the block's start), each in an 8-byte-aligned event.
                uint8_t* write = reinterpret_cast<uint8_t*>(&seq->body) + seq->atom.size;
                const uint8_t* end = reinterpret_cast<uint8_t*>(seq) + kAtomBytes;
                for (int e = 0; e < count; ++e)
                {
                    const uint8_t status = events[e].bytes[0] & 0xF0;
                    const uint32_t size = status == 0xC0 || status == 0xD0 ? 2 : 3;
                    const size_t evBytes = (sizeof(LV2_Atom_Event) + size + 7) & ~(size_t) 7;
                    if (write + evBytes > end) break;
                    auto* ev = reinterpret_cast<LV2_Atom_Event*>(write);
                    ev->time.frames = (int64_t) std::min<uint32_t>(events[e].frame, (uint32_t) (n - 1));
                    ev->body.size = size; ev->body.type = w.midiEventId;
                    std::memcpy(write + sizeof(LV2_Atom_Event), events[e].bytes, size);
                    write += evBytes; seq->atom.size += (uint32_t) evBytes;
                }
            }
        }
        lilv_instance_run(inst[copy], (uint32_t) n);
        if (worker[copy])
        {
            for (const auto& r : replies[copy]) if (worker[copy]->work_response) worker[copy]->work_response(lilv_instance_get_handle(inst[copy]), (uint32_t) r.size(), r.data());
            replies[copy].clear();
            if (worker[copy]->end_run) worker[copy]->end_run(lilv_instance_get_handle(inst[copy]));
        }
    }
};

Lv2Insert::Lv2Insert() : d(std::make_unique<Impl>()) {}
Lv2Insert::~Lv2Insert() { closeWindow(); }

std::vector<PluginInfo> Lv2Insert::available(bool instruments)
{
    World& w = world();
    std::vector<PluginInfo> list;
    const LilvPlugins* all = lilv_world_get_all_plugins(w.world);
    LILV_FOREACH (plugins, i, all)
    {
        const LilvPlugin* p = lilv_plugins_get(all, i);
        int ins, outs;
        countAudio(w, p, ins, outs);
        if (instruments ? !isInstrument(ins, outs, midiInput(w, p)) : !isEffect(ins, outs)) continue;
        PluginInfo info;
        info.instrument = instruments;
        info.uri = text(lilv_plugin_get_uri(p));
        LilvNode* name = lilv_plugin_get_name(p);
        info.name = text(name); lilv_node_free(name);
        LilvNode* maker = lilv_plugin_get_author_name(p);
        info.maker = text(maker); lilv_node_free(maker);
        LilvUIs* uis = lilv_plugin_get_uis(p);
        info.hasWindow = findWindow(w, uis) != nullptr;
        lilv_uis_free(uis);
        if (!info.name.empty()) list.push_back(std::move(info));
    }
    std::sort(list.begin(), list.end(), [](const PluginInfo& a, const PluginInfo& b) {
        return std::lexicographical_compare(a.name.begin(), a.name.end(), b.name.begin(), b.name.end(), [](char x, char y) { return std::tolower((unsigned char) x) < std::tolower((unsigned char) y); });
    });
    return list;
}

std::shared_ptr<Lv2Insert> Lv2Insert::create(const std::string& uri, double sampleRate, std::string& error, bool instrument)
{
    World& w = world();
    LilvNode* node = lilv_new_uri(w.world, uri.c_str());
    const LilvPlugin* p = lilv_plugins_get_by_uri(lilv_world_get_all_plugins(w.world), node);
    lilv_node_free(node);
    if (!p) { error = "That plugin is not installed on this computer."; return nullptr; }

    std::shared_ptr<Lv2Insert> self(new Lv2Insert);
    Impl& d = *self->d;
    d.plugin = p; d.rate = sampleRate;
    d.info.uri = uri;
    { LilvNode* n = lilv_plugin_get_name(p); d.info.name = text(n); lilv_node_free(n); }
    { LilvNode* n = lilv_plugin_get_author_name(p); d.info.maker = text(n); lilv_node_free(n); }
    { LilvUIs* uis = lilv_plugin_get_uis(p); d.info.hasWindow = findWindow(w, uis) != nullptr; lilv_uis_free(uis); }

    const std::string missing = missingFeature(w, lilv_plugin_get_uri(p), { LV2_URID__map, LV2_URID__unmap, LV2_OPTIONS__options, LV2_BUF_SIZE__boundedBlockLength,
                                                                          LV2_WORKER__schedule, LV2_CORE__isLive, LV2_CORE__inPlaceBroken, LV2_CORE__hardRTCapable,
                                                                          LV2_STATE__loadDefaultState, LV2_STATE__threadSafeRestore });
    if (!missing.empty()) { error = d.info.name + " needs something MusicBrew cannot give a plugin yet (" + missing + ")."; return nullptr; }

    countAudio(w, p, d.ins, d.outs);
    d.instrument = d.info.instrument = instrument;
    if (instrument)
    {
        d.midiPort = midiInput(w, p);
        if (!isInstrument(d.ins, d.outs, d.midiPort)) { error = d.info.name + " is not an instrument that plays notes."; return nullptr; }
        d.copies = 1;
    }
    else
    {
        if (!isEffect(d.ins, d.outs)) { error = d.info.name + " is not an effect with one or two inputs and outputs."; return nullptr; }
        d.copies = d.ins == 1 && d.outs == 1 ? 2 : 1;
    }

    const uint32_t count = lilv_plugin_get_num_ports(p);
    d.ports.resize(count);
    d.values.reset(new float[count]());
    std::vector<float> mins(count), maxs(count), defs(count);
    lilv_plugin_get_port_ranges_float(p, mins.data(), maxs.data(), defs.data());
    int audioIn = 0, audioOut = 0;
    for (uint32_t i = 0; i < count; ++i)
    {
        const LilvPort* port = lilv_plugin_get_port_by_index(p, i);
        Impl::Port& pt = d.ports[i];
        pt.symbol = text(lilv_port_get_symbol(p, port));
        const bool in = lilv_port_is_a(p, port, w.input);
        if (lilv_port_is_a(p, port, w.audio)) { pt.kind = in ? Impl::AudioIn : Impl::AudioOut; pt.audioIndex = in ? audioIn++ : audioOut++; }
        else if (lilv_port_is_a(p, port, w.atom)) { pt.kind = in ? Impl::AtomIn : Impl::AtomOut; if (in && d.firstAtomIn < 0) d.firstAtomIn = (int) i; }
        else if (lilv_port_is_a(p, port, w.control))
        {
            pt.kind = in ? Impl::ControlIn : Impl::ControlOut;
            d.values[i] = std::isnan(defs[i]) ? 0.0f : defs[i];
            LilvNode* des = lilv_port_get(p, port, w.designation);
            const bool isEnabled = des && lilv_node_equals(des, w.enabledPort), isFree = des && lilv_node_equals(des, w.freeWheel);
            const bool isLatency = (des && lilv_node_equals(des, w.latency)) || lilv_port_has_property(p, port, w.reportsLatency);
            lilv_node_free(des);
            if (isEnabled) d.values[i] = 1.0f;
            if (!in && isLatency) d.latencyPort = (int) i;
            if (in && !isEnabled && !isFree && !lilv_port_has_property(p, port, w.notOnGui) && d.knobPorts.size() < 64)
            {
                PluginKnob k;
                LilvNode* nm = lilv_port_get_name(p, port);
                k.name = text(nm); lilv_node_free(nm);
                k.min = std::isnan(mins[i]) ? 0.0f : mins[i];
                k.max = std::isnan(maxs[i]) ? 1.0f : maxs[i];
                if (k.max <= k.min) k.max = k.min + 1.0f;
                k.def = std::clamp(d.values[i], k.min, k.max);
                k.toggle = lilv_port_has_property(p, port, w.toggled);
                k.whole = k.toggle || lilv_port_has_property(p, port, w.integer);
                d.knobPorts.push_back((int) i);
                d.knobList.push_back(std::move(k));
            }
        }
        else if (!lilv_port_has_property(p, port, w.optional)) { error = d.info.name + " has a kind of connection MusicBrew does not know."; return nullptr; }
    }

    d.optRate = (float) sampleRate;
    d.options[0] = { LV2_OPTIONS_INSTANCE, 0, w.sampleRate, sizeof(float), w.atomFloat, &d.optRate };
    d.options[1] = { LV2_OPTIONS_INSTANCE, 0, w.minBlock, sizeof(int32_t), w.atomInt, &d.optMin };
    d.options[2] = { LV2_OPTIONS_INSTANCE, 0, w.maxBlock, sizeof(int32_t), w.atomInt, &d.optMax };
    d.options[3] = { LV2_OPTIONS_INSTANCE, 0, w.nominalBlock, sizeof(int32_t), w.atomInt, &d.optNominal };
    d.options[4] = { LV2_OPTIONS_INSTANCE, 0, w.sequenceSize, sizeof(int32_t), w.atomInt, &d.optSequence };
    d.options[5] = { LV2_OPTIONS_INSTANCE, 0, 0, 0, 0, nullptr };
    d.fMap = { LV2_URID__map, &w.map }; d.fUnmap = { LV2_URID__unmap, &w.unmap };
    d.fOptions = { LV2_OPTIONS__options, d.options }; d.fBounded = { LV2_BUF_SIZE__boundedBlockLength, nullptr };
    d.fLive = { LV2_CORE__isLive, nullptr };

    for (int c = 0; c < d.copies; ++c)
    {
        d.workerOf[c] = { &d, c };
        d.schedule[c] = { &d.workerOf[c], &Impl::scheduleWork };
        d.fWorker[c] = { LV2_WORKER__schedule, &d.schedule[c] };
        const LV2_Feature* list[] = { &d.fMap, &d.fUnmap, &d.fOptions, &d.fBounded, &d.fWorker[c], &d.fLive, nullptr };
        std::copy(std::begin(list), std::end(list), d.features[c]);
        d.inst[c] = lilv_plugin_instantiate(p, sampleRate, d.features[c]);
        if (!d.inst[c]) { error = d.info.name + " would not start."; d.copies = c; return nullptr; }
        d.worker[c] = static_cast<const LV2_Worker_Interface*>(lilv_instance_get_extension_data(d.inst[c], LV2_WORKER__interface));
        d.atomBuf[c].resize(count);
        for (int ch = 0; ch < 2; ++ch) { d.in[c][ch].assign((size_t) kMaxBlock, 0.0f); d.out[c][ch].assign((size_t) kMaxBlock, 0.0f); }
        for (uint32_t i = 0; i < count; ++i)
        {
            const Impl::Port& pt = d.ports[i];
            switch (pt.kind)
            {
                case Impl::AudioIn:  lilv_instance_connect_port(d.inst[c], i, d.in[c][pt.audioIndex].data()); break;
                case Impl::AudioOut: lilv_instance_connect_port(d.inst[c], i, d.out[c][pt.audioIndex].data()); break;
                case Impl::ControlIn: case Impl::ControlOut: lilv_instance_connect_port(d.inst[c], i, &d.values[i]); break;
                case Impl::AtomIn: case Impl::AtomOut:
                    d.atomBuf[c][i].assign(kAtomBytes / sizeof(uint64_t), 0);
                    lilv_instance_connect_port(d.inst[c], i, d.atomBuf[c][i].data());
                    break;
                case Impl::Unused: lilv_instance_connect_port(d.inst[c], i, nullptr); break;
            }
        }
        lilv_instance_activate(d.inst[c]);
    }
    // A plugin may bring a starting state of its own.
    if (LilvState* start = lilv_state_new_from_world(w.world, &w.map, lilv_plugin_get_uri(p)))
    {
        for (int c = 0; c < d.copies; ++c) lilv_state_restore(start, d.inst[c], &Impl::setPortValue, &d, 0, d.features[c]);
        lilv_state_free(start);
    }
    return self;
}

int Lv2Insert::latency() const noexcept { return d->latencyPort >= 0 ? std::max(0, (int) std::lround(d->values[d->latencyPort])) : 0; }
int Lv2Insert::numParams() const noexcept { return (int) d->knobPorts.size(); }
float Lv2Insert::param(int i) const noexcept { return i >= 0 && i < (int) d->knobPorts.size() ? d->values[d->knobPorts[(size_t) i]] : 0.0f; }
void Lv2Insert::setParam(int i, float v) noexcept
{
    if (i < 0 || i >= (int) d->knobPorts.size()) return;
    const PluginKnob& k = d->knobList[(size_t) i];
    v = std::clamp(v, k.min, k.max);
    d->values[d->knobPorts[(size_t) i]] = k.whole ? std::round(v) : v;
}
const PluginInfo& Lv2Insert::info() const noexcept { return d->info; }
const std::vector<PluginKnob>& Lv2Insert::knobs() const noexcept { return d->knobList; }

void Lv2Insert::play(const Event* events, int count, float* left, float* right, int total) noexcept
{
    Impl& x = *d;
    if (!x.instrument) return;
    int e = 0;
    for (int done = 0; done < total;)
    {
        const int n = std::min(kMaxBlock, total - done);
        // This piece's events, counted from its start.
        Event local[256];
        int k = 0;
        for (; e < count && events[e].frame < (uint32_t) (done + n); ++e)
            if (k < 256) { local[k] = events[e]; local[k].frame -= (uint32_t) done; ++k; }      // more than that in one piece: the rest are dropped
        x.run(0, n, local, k);
        const float* outR = x.outs == 2 ? x.out[0][1].data() : x.out[0][0].data();
        for (int i = 0; i < n; ++i) { left[done + i] += x.out[0][0][(size_t) i]; right[done + i] += outR[i]; }
        done += n;
    }
}

void Lv2Insert::process(float* l, float* r, int total) noexcept
{
    Impl& x = *d;
    if (x.instrument) return;
    for (int done = 0; done < total;)
    {
        const int n = std::min(kMaxBlock, total - done);
        float* L = l + done; float* R = r + done;
        if (x.copies == 2)
        {
            std::copy(L, L + n, x.in[0][0].data()); std::copy(R, R + n, x.in[1][0].data());
            x.run(0, n); x.run(1, n);
            std::copy(x.out[0][0].data(), x.out[0][0].data() + n, L); std::copy(x.out[1][0].data(), x.out[1][0].data() + n, R);
        }
        else
        {
            if (x.ins == 2) { std::copy(L, L + n, x.in[0][0].data()); std::copy(R, R + n, x.in[0][1].data()); }
            else for (int i = 0; i < n; ++i) x.in[0][0][(size_t) i] = 0.5f * (L[i] + R[i]);
            x.run(0, n);
            const float* outR = x.outs == 2 ? x.out[0][1].data() : x.out[0][0].data();
            std::copy(x.out[0][0].data(), x.out[0][0].data() + n, L); std::copy(outR, outR + n, R);
        }
        done += n;
    }
}

std::string Lv2Insert::saveState() const
{
    Impl& x = *d;
    LilvState* state = lilv_state_new_from_instance(x.plugin, x.inst[0], &x.w.map, nullptr, nullptr, nullptr, nullptr, &Impl::portValue, &x,
                                                    LV2_STATE_IS_POD | LV2_STATE_IS_PORTABLE, x.features[0]);
    if (!state) return {};
    char* str = lilv_state_to_string(x.w.world, &x.w.map, &x.w.unmap, state, "urn:musicbrew:plugin-state", nullptr);
    lilv_state_free(state);
    std::string out = str ? str : "";
    lilv_free(str);
    return out;
}

bool Lv2Insert::loadState(const std::string& saved)
{
    Impl& x = *d;
    if (saved.empty()) return false;
    LilvState* state = lilv_state_new_from_string(x.w.world, &x.w.map, saved.c_str());
    if (!state) return false;
    for (int c = 0; c < x.copies; ++c) lilv_state_restore(state, x.inst[c], &Impl::setPortValue, &x, 0, x.features[c]);
    lilv_state_free(state);
    return true;
}

bool Lv2Insert::windowOpen() const noexcept { return d->ui != nullptr; }

// A plugin's window code talks to the display on its own, and some of it trips harmless X errors (JUCE reads
// properties that are not there). Xlib's own handler would close the whole app on the first one, so ours lets them pass.
static int passXError(Display*, XErrorEvent*) { return 0; }

bool Lv2Insert::openWindow(const std::string& title, std::string& error)
{
    Impl& x = *d;
    static const bool tolerant = (XSetErrorHandler(passXError), true);
    (void) tolerant;
    if (x.ui) { XRaiseWindow(x.display, x.window); XFlush(x.display); return true; }
    World& w = x.w;
    LilvUIs* uis = lilv_plugin_get_uis(x.plugin);
    const LilvUI* ui = findWindow(w, uis);
    if (!ui) { lilv_uis_free(uis); error = x.info.name + " has no window of its own; its controls are the knobs here."; return false; }
    const std::string missing = missingFeature(w, lilv_ui_get_uri(ui), { LV2_UI__idleInterface, LV2_URID__map, LV2_URID__unmap, LV2_UI__parent, LV2_INSTANCE_ACCESS_URI,
                                                                       LV2_DATA_ACCESS_URI, LV2_UI__resize, LV2_OPTIONS__options, LV2_UI__noUserResize, LV2_UI__fixedSize });
    const std::string uiUri = text(lilv_ui_get_uri(ui));
    char* binary = lilv_file_uri_parse(lilv_node_as_uri(lilv_ui_get_binary_uri(ui)), nullptr);
    char* bundle = lilv_file_uri_parse(lilv_node_as_uri(lilv_ui_get_bundle_uri(ui)), nullptr);
    const std::string binaryPath = binary ? binary : "", bundlePath = bundle ? bundle : "";
    lilv_free(binary); lilv_free(bundle);
    lilv_uis_free(uis);
    if (!missing.empty()) { error = x.info.name + "'s window needs something MusicBrew cannot give it yet (" + missing + ")."; return false; }

    x.display = XOpenDisplay(nullptr);
    if (!x.display) { error = "The plugin's window could not be opened on this screen."; return false; }
    x.library = dlopen(binaryPath.c_str(), RTLD_NOW | RTLD_LOCAL);
    auto* entry = x.library ? reinterpret_cast<LV2UI_DescriptorFunction>(dlsym(x.library, "lv2ui_descriptor")) : nullptr;
    x.uiDescriptor = nullptr;
    for (uint32_t i = 0; entry; ++i)
    {
        const LV2UI_Descriptor* desc = entry(i);
        if (!desc) break;
        if (uiUri == desc->URI) { x.uiDescriptor = desc; break; }
    }
    if (!x.uiDescriptor) { XCloseDisplay(x.display); x.display = nullptr; error = x.info.name + "'s window could not be loaded."; return false; }

    const int screen = DefaultScreen(x.display);
    x.width = 640; x.height = 480;
    x.window = XCreateSimpleWindow(x.display, RootWindow(x.display, screen), 80, 80, (unsigned) x.width, (unsigned) x.height, 0, BlackPixel(x.display, screen), BlackPixel(x.display, screen));
    XStoreName(x.display, x.window, title.c_str());
    const Atom utf8 = XInternAtom(x.display, "UTF8_STRING", False), netName = XInternAtom(x.display, "_NET_WM_NAME", False);
    XChangeProperty(x.display, x.window, netName, utf8, 8, PropModeReplace, reinterpret_cast<const unsigned char*>(title.c_str()), (int) title.size());
    x.wmDelete = XInternAtom(x.display, "WM_DELETE_WINDOW", False);
    XSetWMProtocols(x.display, x.window, &x.wmDelete, 1);
    XSelectInput(x.display, x.window, StructureNotifyMask);
    XSync(x.display, False);

    x.hostResize = { &x, &Impl::uiResized };
    float scale = 1.0f;
    LV2_Options_Option uiOptions[] = { { LV2_OPTIONS_INSTANCE, 0, w.sampleRate, sizeof(float), w.atomFloat, &x.optRate },
                                       { LV2_OPTIONS_INSTANCE, 0, w.scaleFactor, sizeof(float), w.atomFloat, &scale },
                                       { LV2_OPTIONS_INSTANCE, 0, 0, 0, 0, nullptr } };
    LV2_Extension_Data_Feature dataAccess { lilv_instance_get_descriptor(x.inst[0])->extension_data };
    const LV2_Feature fParent { LV2_UI__parent, reinterpret_cast<void*>(x.window) }, fInstance { LV2_INSTANCE_ACCESS_URI, lilv_instance_get_handle(x.inst[0]) },
                      fData { LV2_DATA_ACCESS_URI, &dataAccess }, fResize { LV2_UI__resize, &x.hostResize }, fIdle { LV2_UI__idleInterface, nullptr },
                      fUiOptions { LV2_OPTIONS__options, uiOptions };
    const LV2_Feature* features[] = { &x.fMap, &x.fUnmap, &fParent, &fInstance, &fData, &fResize, &fIdle, &fUiOptions, nullptr };
    LV2UI_Widget widget = nullptr;
    x.ui = x.uiDescriptor->instantiate(x.uiDescriptor, x.info.uri.c_str(), bundlePath.c_str(), &Impl::fromUi, &x, &widget, features);
    if (!x.ui)
    {
        XDestroyWindow(x.display, x.window); XCloseDisplay(x.display);
        x.display = nullptr; x.window = 0;
        error = x.info.name + "'s window would not open.";
        return false;
    }
    x.uiIdle = x.uiDescriptor->extension_data ? static_cast<const LV2UI_Idle_Interface*>(x.uiDescriptor->extension_data(LV2_UI__idleInterface)) : nullptr;
    x.uiResizes = x.uiDescriptor->extension_data ? static_cast<const LV2UI_Resize*>(x.uiDescriptor->extension_data(LV2_UI__resize)) : nullptr;
    // Size our window to the plugin's, if it did not ask for a size itself.
    Window root, parent, *children = nullptr; unsigned int childCount = 0;
    if (XQueryTree(x.display, x.window, &root, &parent, &children, &childCount) && childCount > 0)
    {
        XWindowAttributes a;
        if (XGetWindowAttributes(x.display, children[0], &a) && a.width > 1 && a.height > 1 && (a.width != x.width || a.height != x.height))
        { x.width = a.width; x.height = a.height; XResizeWindow(x.display, x.window, (unsigned) a.width, (unsigned) a.height); }
    }
    if (children) XFree(children);
    XMapRaised(x.display, x.window);
    XFlush(x.display);
    x.shown.assign(x.ports.size(), std::nanf(""));     // so every control is sent once
    return true;
}

void Lv2Insert::closeWindow()
{
    Impl& x = *d;
    if (x.ui && x.uiDescriptor) x.uiDescriptor->cleanup(x.ui);
    x.ui = nullptr; x.uiIdle = nullptr; x.uiResizes = nullptr;
    if (x.display)
    {
        if (x.window) XDestroyWindow(x.display, x.window);
        XCloseDisplay(x.display);
    }
    x.display = nullptr; x.window = 0;
    // The library stays loaded: it is usually the plugin itself, which is still running.
}

void Lv2Insert::idle()
{
    Impl& x = *d;
    if (!x.ui) return;
    bool close = false;
    while (x.display && XPending(x.display) > 0)
    {
        XEvent e;
        XNextEvent(x.display, &e);
        if (e.type == ClientMessage && (Atom) e.xclient.data.l[0] == x.wmDelete) close = true;
        else if (e.type == ConfigureNotify && e.xconfigure.window == x.window && (e.xconfigure.width != x.width || e.xconfigure.height != x.height))
        {
            // The person resized the window: tell the plugin, or stretch its window ourselves.
            x.width = e.xconfigure.width; x.height = e.xconfigure.height;
            if (x.uiResizes && x.uiResizes->ui_resize) x.uiResizes->ui_resize(x.ui, x.width, x.height);
            else
            {
                Window root, parent, *children = nullptr; unsigned int count = 0;
                if (XQueryTree(x.display, x.window, &root, &parent, &children, &count) && count > 0) XResizeWindow(x.display, children[0], (unsigned) x.width, (unsigned) x.height);
                if (children) XFree(children);
            }
        }
    }
    if (close) { closeWindow(); return; }
    // Tell the window about controls that moved (from the knobs here, a loaded song, or the plugin itself).
    if (x.uiDescriptor->port_event)
        for (size_t i = 0; i < x.ports.size(); ++i)
        {
            if (x.ports[i].kind != Impl::ControlIn && x.ports[i].kind != Impl::ControlOut) continue;
            const float v = x.values[i];
            if (v == x.shown[i]) continue;
            x.shown[i] = v;
            x.uiDescriptor->port_event(x.ui, (uint32_t) i, sizeof(float), 0, &v);
        }
    if (x.uiIdle && x.uiIdle->idle && x.uiIdle->idle(x.ui) != 0) closeWindow();
}

} // namespace musicbrew
