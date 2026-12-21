// kf::alsamidi: see AlsaMidi.h and docs/framework/alsamidi.md. Lists ports by the names
// and identifiers Kalibre has always given them on Linux, so a song's saved ports and
// the musician's chosen ones are found again.
#include "AlsaMidi.h"

#if defined(__linux__) && defined(KF_HAS_ALSA)

#include "MidiTimed.h"

#include <alsa/asoundlib.h>
#include <poll.h>
#include <time.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cstring>
#include <map>
#include <mutex>
#include <thread>
#include <utility>

// The sequencer's port direction and MIDI 2.0 endpoints came with alsa-lib 1.2.10.
#if defined(SND_LIB_VERSION) && SND_LIB_VERSION >= 0x01020a
 #define KF_ALSA_UMP 1
#else
 #define KF_ALSA_UMP 0
#endif

namespace kf::alsamidi
{

namespace
{
constexpr const char* clientName = "Kalibre";
constexpr std::size_t maxEventSize = 16 * 1024, maxSysex = 64 * 1024;

std::string identifierOf (int client, int port) { return std::to_string (client) + "-" + std::to_string (port); }

bool parse (const std::string& id, int& client, int& port)
{
    const auto dash = id.find ('-');
    if (dash == std::string::npos || dash == 0) return false;
    try
    {
        std::size_t a = 0, b = 0;
        client = std::stoi (id.substr (0, dash), &a);
        port = std::stoi (id.substr (dash + 1), &b);
        return a == dash && b == id.size() - dash - 1;
    }
    catch (...) { return false; }
}

struct Seq
{
    snd_seq_t* seq = nullptr;
    Seq()
    {
        if (snd_seq_open (&seq, "default", SND_SEQ_OPEN_DUPLEX, 0) < 0) { seq = nullptr; return; }
        snd_seq_set_client_name (seq, clientName);
    }
    ~Seq() { if (seq != nullptr) snd_seq_close (seq); }
    Seq (const Seq&) = delete;
    Seq& operator= (const Seq&) = delete;
    int client() const { return snd_seq_client_id (seq); }
};

// One listed endpoint: keyed by (source id, destination id), up to 16 groups, each with
// a name for each direction. Listed in the keys' order, one endpoint per key.
struct Endpoint
{
    std::string src[16], dst[16], srcName[16], dstName[16];
};
using Endpoints = std::map<std::pair<std::string, std::string>, Endpoint>;

std::string joined (const std::string& endpoint, const std::string& block)
{
    return endpoint + (endpoint.empty() || block.empty() ? "" : " ") + block;
}

Endpoints findEndpoints (snd_seq_t* seq)
{
    Endpoints result;
    snd_seq_client_info_t* client = nullptr;
    snd_seq_port_info_t* port = nullptr;
    snd_seq_client_info_alloca (&client);
    snd_seq_port_info_alloca (&port);
    // From the client after 0 onwards: the System client (0) isn't listed.
    while (snd_seq_query_next_client (seq, client) == 0)
    {
        const int clientId = snd_seq_client_info_get_client (client);
        const std::string clientNameNow = snd_seq_client_info_get_name (client);
       #if KF_ALSA_UMP
        {
            snd_ump_endpoint_info_t* ep = nullptr;
            snd_ump_endpoint_info_alloca (&ep);
            if (snd_seq_get_ump_endpoint_info (seq, clientId, ep) == 0)
            {
                // A MIDI 2.0 endpoint: one per client, its groups' ports named by their blocks.
                const auto legacy = identifierOf (clientId, 0);
                Endpoint e;
                const int numPorts = snd_seq_client_info_get_num_ports (client);
                for (int i = 0; i < numPorts; ++i)
                {
                    if (snd_seq_get_any_port_info (seq, clientId, i, port) != 0) continue;
                    const int group = snd_seq_port_info_get_ump_group (port);
                    if (group == 0 || group > 16) continue;
                    if ((snd_seq_port_info_get_capability (port) & SND_SEQ_PORT_CAP_INACTIVE) != 0) continue;
                    const auto d = snd_seq_port_info_get_direction (port);
                    const auto id = identifierOf (clientId, i);
                    if (d == SND_SEQ_PORT_DIR_BIDIRECTION || d == SND_SEQ_PORT_DIR_INPUT) e.dst[group - 1] = id;
                    if (d == SND_SEQ_PORT_DIR_BIDIRECTION || d == SND_SEQ_PORT_DIR_OUTPUT) e.src[group - 1] = id;
                }
                // Which block names each group, each way (sender: a source; receiver: a destination).
                bool srcNamed[16] {}, dstNamed[16] {};
                snd_ump_block_info_t* block = nullptr;
                snd_ump_block_info_alloca (&block);
                const unsigned numBlocks = snd_ump_endpoint_info_get_num_blocks (ep);
                for (unsigned b = 0; b < numBlocks; ++b)
                {
                    if (snd_seq_get_ump_block_info (seq, clientId, (int) b, block) != 0) continue;
                    if (snd_ump_block_info_get_num_groups (block) != 1) continue;
                    const unsigned g = snd_ump_block_info_get_first_group (block);
                    if (g >= 16) continue;
                    const auto dir = snd_ump_block_info_get_direction (block);
                    const std::string name = joined (clientNameNow, snd_ump_block_info_get_name (block));
                    const bool sends = dir != SND_UMP_DIR_INPUT, receives = dir != SND_UMP_DIR_OUTPUT;   // unknown: both
                    if (sends && ! srcNamed[g]) { e.srcName[g] = name; srcNamed[g] = true; }
                    if (receives && ! dstNamed[g]) { e.dstName[g] = name; dstNamed[g] = true; }
                }
                for (int g = 0; g < 16; ++g)
                {
                    if (! srcNamed[g]) e.src[g].clear();
                    if (! dstNamed[g]) e.dst[g].clear();
                }
                result.emplace (std::make_pair (legacy, legacy), std::move (e));
                continue;
            }
        }
       #endif
        // Each port its own endpoint, named by the port.
        snd_seq_port_info_set_client (port, clientId);
        snd_seq_port_info_set_port (port, -1);
        while (snd_seq_query_next_port (seq, port) == 0)
        {
            const unsigned caps = snd_seq_port_info_get_capability (port);
            if ((caps & (SND_SEQ_PORT_CAP_SUBS_READ | SND_SEQ_PORT_CAP_SUBS_WRITE)) == 0) continue;
            const auto id = identifierOf (clientId, snd_seq_port_info_get_port (port));
            bool sends = false, receives = false, known = true;
           #if KF_ALSA_UMP
            switch (snd_seq_port_info_get_direction (port))
            {
                case SND_SEQ_PORT_DIR_INPUT: sends = true; break;
                case SND_SEQ_PORT_DIR_OUTPUT: receives = true; break;
                case SND_SEQ_PORT_DIR_BIDIRECTION: sends = receives = true; break;
                default: known = false; break;
            }
           #else
            sends = (caps & SND_SEQ_PORT_CAP_READ) != 0;
            receives = (caps & SND_SEQ_PORT_CAP_WRITE) != 0;
            known = sends || receives;
           #endif
            Endpoint e;
            const std::string name = snd_seq_port_info_get_name (port);
            // A port whose direction can't be told is listed both ways, under an empty key.
            if (sends || ! known) { e.src[0] = id; e.srcName[0] = name; }
            if (receives || ! known) { e.dst[0] = id; e.dstName[0] = name; }
            const auto key = ! known ? std::make_pair (std::string(), std::string())
                                     : std::make_pair (sends ? id : std::string(), receives ? id : std::string());
            result.emplace (key, std::move (e));
        }
    }
    return result;
}

std::vector<Port> portsOf (bool sources)
{
    Seq s;
    std::vector<Port> ports;
    if (s.seq == nullptr) return ports;
    for (auto& [key, e] : findEndpoints (s.seq))
        for (int g = 0; g < 16; ++g)
        {
            const auto& id = sources ? e.src[g] : e.dst[g];
            if (! id.empty()) ports.push_back ({ sources ? e.srcName[g] : e.dstName[g], id });
        }
    return ports;
}

double secondsNow()
{
    timespec t;
    clock_gettime (CLOCK_MONOTONIC, &t);
    return (double) t.tv_sec + (double) (t.tv_nsec / 1000) * 0.000001;   // in whole microseconds, as the other systems' MIDI times are
}

// A thread reading one client's events until stopped; each MIDI event decoded to bytes,
// a system exclusive's pieces put back together, whole messages handed on.
struct Reader
{
    snd_seq_t* seq;
    Receive receive;
    std::function<void (const snd_seq_event_t&)> other;
    std::atomic<bool> stopping { false };
    std::thread thread;
    snd_midi_event_t* decoder = nullptr;
    std::vector<std::uint8_t> buffer = std::vector<std::uint8_t> (maxEventSize), sysex = std::vector<std::uint8_t> (maxSysex);
    std::size_t sysexSize = 0;
    bool inSysex = false;

    Reader (snd_seq_t* s, Receive r, std::function<void (const snd_seq_event_t&)> o = {})
        : seq (s), receive (std::move (r)), other (std::move (o))
    {
        snd_midi_event_new (maxEventSize, &decoder);
        snd_midi_event_no_status (decoder, 1);
        snd_seq_nonblock (seq, 1);
        thread = std::thread ([this] { run(); });
    }

    ~Reader()
    {
        stopping = true;
        if (thread.joinable()) thread.join();
        if (decoder != nullptr) snd_midi_event_free (decoder);
    }

    void handle (const snd_seq_event_t& ev)
    {
        if (ev.type >= SND_SEQ_EVENT_CLIENT_START && ev.type <= SND_SEQ_EVENT_PORT_UNSUBSCRIBED)
        {
            if (other) other (ev);
            return;
        }
        if (! receive || decoder == nullptr) return;
        const long n = snd_midi_event_decode (decoder, buffer.data(), (long) buffer.size(), &ev);
        snd_midi_event_reset_decode (decoder);
        if (n <= 0) return;
        const double t = secondsNow();
        const auto* b = buffer.data();
        for (long i = 0; i < n;)
        {
            if (inSysex || b[i] == 0xf0)
            {
                // Up to its F7, perhaps over several events.
                if (b[i] == 0xf0) { inSysex = true; sysexSize = 0; }
                for (; i < n; ++i)
                {
                    if (b[i] >= 0x80 && b[i] != 0xf0 && b[i] != 0xf7 && b[i] < 0xf8) { inSysex = false; break; }   // cut short
                    if (sysexSize < sysex.size()) sysex[sysexSize++] = b[i];
                    if (b[i] == 0xf7)
                    {
                        ++i;
                        inSysex = false;
                        receive (sysex.data(), (int) sysexSize, t);
                        break;
                    }
                }
                continue;
            }
            const int len = miditimed::lengthOf (b + i, (int) (n - i));
            if (b[i] >= 0x80) receive (b + i, len, t);
            i += len;
        }
    }

    void run()
    {
        const int count = snd_seq_poll_descriptors_count (seq, POLLIN);
        std::vector<pollfd> fds ((std::size_t) std::max (1, count));
        snd_seq_poll_descriptors (seq, fds.data(), (unsigned) count, POLLIN);
        while (! stopping.load())
        {
            if (poll (fds.data(), (nfds_t) count, 50) <= 0) continue;
            snd_seq_event_t* ev = nullptr;
            while (snd_seq_event_input (seq, &ev) >= 0 && ev != nullptr)
            {
                handle (*ev);
                ev = nullptr;
            }
        }
    }
};
struct Writer
{
    std::unique_ptr<Seq> s;
    int port = -1;
    snd_midi_event_t* encoder = nullptr;

    std::mutex sending;   // the timed thread and a message sent now

    void sendNow (const std::uint8_t* bytes, int size)
    {
        std::lock_guard<std::mutex> l (sending);
        if (s == nullptr || encoder == nullptr) return;
        for (int at = 0; at < size;)
        {
            const int len = miditimed::lengthOf (bytes + at, size - at);
            long left = len;
            const auto* data = bytes + at;
            snd_seq_event_t ev;
            snd_seq_ev_clear (&ev);
            while (left > 0)
            {
                const long used = snd_midi_event_encode (encoder, data, left, &ev);
                if (used <= 0) break;
                left -= used;
                data += used;
                if (ev.type == SND_SEQ_EVENT_NONE) continue;
                snd_seq_ev_set_source (&ev, (unsigned char) port);
                snd_seq_ev_set_subs (&ev);
                snd_seq_ev_set_direct (&ev);
                if (snd_seq_event_output_direct (s->seq, &ev) < 0) break;
                snd_seq_ev_clear (&ev);
            }
            snd_midi_event_reset_encode (encoder);
            at += len;
        }
    }
};
} // namespace

bool available()
{
    Seq s;
    return s.seq != nullptr;
}

std::vector<Port> sources() { return portsOf (true); }
std::vector<Port> destinations() { return portsOf (false); }
double now() { return secondsNow(); }

std::shared_ptr<void> watchPorts (std::function<void()> changed)
{
    struct Watch
    {
        Seq s;
        std::unique_ptr<Reader> reader;
    };
    auto w = std::make_shared<Watch>();
    if (w->s.seq == nullptr) return w;
    const int port = snd_seq_create_simple_port (w->s.seq, "Kalibre Watch", SND_SEQ_PORT_CAP_WRITE | SND_SEQ_PORT_CAP_NO_EXPORT,
                                                 SND_SEQ_PORT_TYPE_MIDI_GENERIC | SND_SEQ_PORT_TYPE_APPLICATION);
    if (port < 0) return w;
    snd_seq_connect_from (w->s.seq, port, SND_SEQ_CLIENT_SYSTEM, SND_SEQ_PORT_SYSTEM_ANNOUNCE);
    w->reader = std::make_unique<Reader> (w->s.seq, Receive(), [changed = std::move (changed)] (const snd_seq_event_t& ev)
    {
        if (ev.type == SND_SEQ_EVENT_CLIENT_START || ev.type == SND_SEQ_EVENT_CLIENT_EXIT || ev.type == SND_SEQ_EVENT_CLIENT_CHANGE
            || ev.type == SND_SEQ_EVENT_PORT_START || ev.type == SND_SEQ_EVENT_PORT_EXIT || ev.type == SND_SEQ_EVENT_PORT_CHANGE)
            changed();
    });
    return w;
}

//==============================================================================
struct Input::Impl
{
    std::unique_ptr<Seq> s;
    std::unique_ptr<Reader> reader;
};

Input::Input() : impl (std::make_unique<Impl>()) {}
Input::~Input() { close(); }

std::string Input::open (const std::string& identifier, Receive receive)
{
    close();
    int c = 0, p = 0;
    if (! parse (identifier, c, p)) return "No MIDI input called " + identifier + ".";
    impl->s = std::make_unique<Seq>();
    auto* seq = impl->s->seq;
    if (seq == nullptr) { close(); return "The MIDI sequencer isn't there."; }
    const int mine = snd_seq_create_simple_port (seq, "Kalibre Input", SND_SEQ_PORT_CAP_WRITE | SND_SEQ_PORT_CAP_NO_EXPORT,
                                                 SND_SEQ_PORT_TYPE_MIDI_GENERIC | SND_SEQ_PORT_TYPE_APPLICATION);
    if (mine < 0 || snd_seq_connect_from (seq, mine, c, p) < 0) { close(); return "Couldn't listen to MIDI input " + identifier + "."; }
    impl->reader = std::make_unique<Reader> (seq, std::move (receive));
    return {};
}

void Input::close()
{
    impl->reader.reset();
    impl->s.reset();
}

bool Input::isOpen() const { return impl->reader != nullptr; }

//==============================================================================
struct Output::Impl : Writer
{
    std::unique_ptr<miditimed::Sender> timed;
};

Output::Output() : impl (std::make_unique<Impl>()) {}
Output::~Output() { close(); }

std::string Output::open (const std::string& identifier)
{
    close();
    int c = 0, p = 0;
    if (! parse (identifier, c, p)) return "No MIDI output called " + identifier + ".";
    auto& m = *impl;
    m.s = std::make_unique<Seq>();
    if (m.s->seq == nullptr) { close(); return "The MIDI sequencer isn't there."; }
    m.port = snd_seq_create_simple_port (m.s->seq, "Kalibre Output", SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_NO_EXPORT,
                                         SND_SEQ_PORT_TYPE_MIDI_GENERIC | SND_SEQ_PORT_TYPE_APPLICATION);
    if (m.port < 0 || snd_seq_connect_to (m.s->seq, m.port, c, p) < 0) { close(); return "Couldn't send to MIDI output " + identifier + "."; }
    snd_midi_event_new (maxSysex, &m.encoder);
    m.timed = std::make_unique<miditimed::Sender> ([this] (const std::uint8_t* b, int n) { impl->sendNow (b, n); }, &secondsNow);
    return {};
}

void Output::close()
{
    auto& m = *impl;
    m.timed.reset();
    if (m.encoder != nullptr) snd_midi_event_free (m.encoder);
    m.encoder = nullptr;
    m.s.reset();
    m.port = -1;
}

bool Output::isOpen() const { return impl->s != nullptr && impl->encoder != nullptr; }

void Output::send (const std::uint8_t* bytes, int size, double seconds)
{
    auto& m = *impl;
    if (! isOpen()) return;
    if (seconds <= 0) { m.sendNow (bytes, size); return; }
    for (int at = 0; at < size;)
    {
        const int len = miditimed::lengthOf (bytes + at, size - at);
        m.timed->push (bytes + at, len, seconds);
        at += len;
    }
}

//==============================================================================
struct VirtualSource::Impl
{
    Writer out;
};

VirtualSource::VirtualSource (const std::string& name) : impl (std::make_unique<Impl>())
{
    auto& o = impl->out;
    o.s = std::make_unique<Seq>();
    if (o.s->seq == nullptr) return;
    o.port = snd_seq_create_simple_port (o.s->seq, name.c_str(), SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_SUBS_READ,
                                         SND_SEQ_PORT_TYPE_MIDI_GENERIC | SND_SEQ_PORT_TYPE_APPLICATION);
    snd_midi_event_new (maxSysex, &o.encoder);
}

VirtualSource::~VirtualSource()
{
    if (impl->out.encoder != nullptr) snd_midi_event_free (impl->out.encoder);
}

void VirtualSource::send (const std::uint8_t* bytes, int size) { impl->out.sendNow (bytes, size); }

std::string VirtualSource::identifier() const
{
    return impl->out.s != nullptr && impl->out.s->seq != nullptr && impl->out.port >= 0 ? identifierOf (impl->out.s->client(), impl->out.port) : std::string();
}

struct VirtualDestination::Impl
{
    std::unique_ptr<Seq> s;
    int port = -1;
    std::unique_ptr<Reader> reader;
};

VirtualDestination::VirtualDestination (const std::string& name, Receive receive) : impl (std::make_unique<Impl>())
{
    impl->s = std::make_unique<Seq>();
    if (impl->s->seq == nullptr) return;
    impl->port = snd_seq_create_simple_port (impl->s->seq, name.c_str(), SND_SEQ_PORT_CAP_WRITE | SND_SEQ_PORT_CAP_SUBS_WRITE,
                                             SND_SEQ_PORT_TYPE_MIDI_GENERIC | SND_SEQ_PORT_TYPE_APPLICATION);
    impl->reader = std::make_unique<Reader> (impl->s->seq, std::move (receive));
}

VirtualDestination::~VirtualDestination() { impl->reader.reset(); }

std::string VirtualDestination::identifier() const
{
    return impl->s != nullptr && impl->s->seq != nullptr && impl->port >= 0 ? identifierOf (impl->s->client(), impl->port) : std::string();
}

} // namespace kf::alsamidi

#endif
