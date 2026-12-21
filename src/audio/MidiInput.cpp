#include "MidiInput.hpp"
#include <alsa/asoundlib.h>
#include <poll.h>

namespace musicbrew
{

static snd_seq_t* handleOf(void* p) { return static_cast<snd_seq_t*>(p); }

static void quiet(const char*, int, const char*, int, const char*, ...) {}

bool MidiInput::start(Handler onNote)
{
    if (running()) return true;
    snd_lib_error_set_handler(quiet);     // a computer without MIDI is not an error worth printing
    snd_seq_t* s = nullptr;
    if (snd_seq_open(&s, "default", SND_SEQ_OPEN_INPUT, SND_SEQ_NONBLOCK) < 0) return false;
    snd_seq_set_client_name(s, "MusicBrew");
    port = snd_seq_create_simple_port(s, "Keyboard in", SND_SEQ_PORT_CAP_WRITE | SND_SEQ_PORT_CAP_SUBS_WRITE,
                                      SND_SEQ_PORT_TYPE_MIDI_GENERIC | SND_SEQ_PORT_TYPE_APPLICATION);
    if (port < 0) { snd_seq_close(s); return false; }
    seq = s;
    handler = std::move(onNote);
    // The system tells us when a keyboard is plugged in or pulled out.
    snd_seq_connect_from(s, port, SND_SEQ_CLIENT_SYSTEM, SND_SEQ_PORT_SYSTEM_ANNOUNCE);
    connectAll();
    quit.store(false);
    thread = std::thread([this] { run(); });
    return true;
}

void MidiInput::stop()
{
    if (!thread.joinable()) return;
    quit.store(true);
    thread.join();
    snd_seq_close(handleOf(seq));
    seq = nullptr; port = -1;
}

std::vector<std::string> MidiInput::keyboards() const
{
    std::lock_guard<std::mutex> hold(lock);
    return names;
}

// Listens to every port that sends notes: hardware keyboards and other programs, but not the system's own
// ports nor "Midi Through", which only repeats what is sent to it.
void MidiInput::connectAll()
{
    snd_seq_t* s = handleOf(seq);
    std::vector<std::string> found;
    snd_seq_client_info_t* client; snd_seq_client_info_alloca(&client);
    snd_seq_port_info_t* info; snd_seq_port_info_alloca(&info);
    const int me = snd_seq_client_id(s);
    snd_seq_client_info_set_client(client, -1);
    while (snd_seq_query_next_client(s, client) >= 0)
    {
        const int id = snd_seq_client_info_get_client(client);
        if (id == me || id == SND_SEQ_CLIENT_SYSTEM) continue;
        const std::string clientName = snd_seq_client_info_get_name(client);
        if (clientName.rfind("Midi Through", 0) == 0) continue;
        snd_seq_port_info_set_client(info, id);
        snd_seq_port_info_set_port(info, -1);
        bool any = false;
        while (snd_seq_query_next_port(s, info) >= 0)
        {
            const unsigned caps = snd_seq_port_info_get_capability(info);
            if ((caps & (SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_SUBS_READ)) != (SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_SUBS_READ)) continue;
            if (caps & SND_SEQ_PORT_CAP_NO_EXPORT) continue;
            snd_seq_connect_from(s, port, id, snd_seq_port_info_get_port(info));      // already connected: fails, harmlessly
            any = true;
        }
        if (any) found.push_back(clientName);
    }
    std::lock_guard<std::mutex> hold(lock);
    if (found != names) { names = std::move(found); changed.fetch_add(1); }
}

void MidiInput::run()
{
    snd_seq_t* s = handleOf(seq);
    const int count = snd_seq_poll_descriptors_count(s, POLLIN);
    std::vector<pollfd> fds((size_t) std::max(1, count));
    snd_seq_poll_descriptors(s, fds.data(), (unsigned) fds.size(), POLLIN);
    while (!quit.load())
    {
        if (poll(fds.data(), (nfds_t) fds.size(), 150) <= 0) continue;
        snd_seq_event_t* ev = nullptr;
        while (snd_seq_event_input(s, &ev) >= 0 && ev != nullptr)
        {
            switch (ev->type)
            {
                case SND_SEQ_EVENT_NOTEON:  handler(ev->data.note.note & 127, ev->data.note.velocity & 127); break;      // velocity 0 is a key let go
                case SND_SEQ_EVENT_NOTEOFF: handler(ev->data.note.note & 127, 0); break;
                case SND_SEQ_EVENT_CONTROLLER:
                    if (ev->data.control.param == 64) handler(255, ev->data.control.value >= 64 ? 1 : 0);
                    break;
                case SND_SEQ_EVENT_PORT_START: case SND_SEQ_EVENT_PORT_EXIT:
                case SND_SEQ_EVENT_CLIENT_START: case SND_SEQ_EVENT_CLIENT_EXIT:
                    connectAll();
                    break;
                default: break;
            }
        }
    }
}

} // namespace musicbrew
