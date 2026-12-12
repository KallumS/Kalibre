// kf::jack: see Jack.h and docs/framework/jack.md.
#include "Jack.h"

#if defined(__linux__)

#include <dlfcn.h>
#include <algorithm>
#include <cstdint>
#include <mutex>

namespace kf::jack
{

namespace
{
// JACK's interface, as its headers have it: loaded from the library, no headers needed.
struct jack_client_t;
struct jack_port_t;
using jack_nframes_t = std::uint32_t;
using jack_port_id_t = std::uint32_t;
enum : int { JackNoStartServer = 0x01 };
enum : unsigned long { JackPortIsInput = 0x1, JackPortIsOutput = 0x2 };
constexpr const char* audioType = "32 bit float mono audio";
using ProcessCallback = int (*) (jack_nframes_t, void*);
using XRunCallback = int (*) (void*);
using ConnectCallback = void (*) (jack_port_id_t, jack_port_id_t, int, void*);
using ShutdownCallback = void (*) (void*);

struct Api
{
    void* lib = nullptr;
    jack_client_t* (*client_open) (const char*, int, int*, ...) = nullptr;
    int (*client_close) (jack_client_t*) = nullptr;
    int (*activate) (jack_client_t*) = nullptr;
    int (*deactivate) (jack_client_t*) = nullptr;
    jack_nframes_t (*get_buffer_size) (jack_client_t*) = nullptr;
    jack_nframes_t (*get_sample_rate) (jack_client_t*) = nullptr;
    void (*on_shutdown) (jack_client_t*, ShutdownCallback, void*) = nullptr;
    void* (*port_get_buffer) (jack_port_t*, jack_nframes_t) = nullptr;
    jack_nframes_t (*port_get_total_latency) (jack_client_t*, jack_port_t*) = nullptr;
    jack_port_t* (*port_register) (jack_client_t*, const char*, const char*, unsigned long, unsigned long) = nullptr;
    void (*set_error_function) (void (*) (const char*)) = nullptr;
    int (*set_process_callback) (jack_client_t*, ProcessCallback, void*) = nullptr;
    const char** (*get_ports) (jack_client_t*, const char*, const char*, unsigned long) = nullptr;
    int (*connect) (jack_client_t*, const char*, const char*) = nullptr;
    const char* (*port_name) (const jack_port_t*) = nullptr;
    int (*set_port_connect_callback) (jack_client_t*, ConnectCallback, void*) = nullptr;
    int (*port_connected) (const jack_port_t*) = nullptr;
    int (*set_xrun_callback) (jack_client_t*, XRunCallback, void*) = nullptr;
    void (*free_) (void*) = nullptr;

    Api()
    {
        lib = dlopen ("libjack.so.0", RTLD_LAZY);
        if (lib == nullptr) lib = dlopen ("libjack.so", RTLD_LAZY);
        if (lib == nullptr) return;
        auto load = [this] (auto& fn, const char* name) { fn = reinterpret_cast<std::remove_reference_t<decltype (fn)>> (dlsym (lib, name)); return fn != nullptr; };
        const bool all = load (client_open, "jack_client_open") && load (client_close, "jack_client_close")
                      && load (activate, "jack_activate") && load (deactivate, "jack_deactivate")
                      && load (get_buffer_size, "jack_get_buffer_size") && load (get_sample_rate, "jack_get_sample_rate")
                      && load (on_shutdown, "jack_on_shutdown") && load (port_get_buffer, "jack_port_get_buffer")
                      && load (port_get_total_latency, "jack_port_get_total_latency") && load (port_register, "jack_port_register")
                      && load (set_error_function, "jack_set_error_function") && load (set_process_callback, "jack_set_process_callback")
                      && load (get_ports, "jack_get_ports") && load (connect, "jack_connect") && load (port_name, "jack_port_name")
                      && load (set_port_connect_callback, "jack_set_port_connect_callback") && load (port_connected, "jack_port_connected")
                      && load (set_xrun_callback, "jack_set_xrun_callback") && load (free_, "jack_free");
        if (! all) { dlclose (lib); lib = nullptr; }
    }
};

const Api& api()
{
    static const Api a;
    return a;
}

void quietly (const char*) {}

// The ports of a direction ("input" ports are the ones Kalibre plays into), as "client:port".
std::vector<std::string> ports (jack_client_t* c, unsigned long flags)
{
    std::vector<std::string> out;
    if (c == nullptr) return out;
    if (const char** p = api().get_ports (c, nullptr, nullptr, flags))
    {
        for (const char** q = p; *q != nullptr; ++q) out.emplace_back (*q);
        api().free_ (p);
    }
    return out;
}

std::string clientOf (const std::string& port) { return port.substr (0, port.find (':')); }
std::string channelOf (const std::string& port) { const auto k = port.find (':'); return k == std::string::npos ? std::string() : port.substr (k + 1); }

std::vector<std::string> portsOfClient (jack_client_t* c, const std::string& client, unsigned long flags)
{
    std::vector<std::string> out;
    for (auto& p : ports (c, flags)) if (clientOf (p) == client) out.push_back (p);
    return out;
}
} // namespace

bool available() { return api().lib != nullptr; }

Listing list()
{
    Listing l;
    if (! available()) return l;
    int status = 0;
    auto* c = api().client_open ("KalibreList", JackNoStartServer, &status);
    if (c == nullptr) return l;
    // Clients with ports that send (Kalibre hears them) are inputs; those that take, outputs.
    for (auto& p : ports (c, JackPortIsOutput))
        if (const auto n = clientOf (p); n != clientName && std::find (l.inputs.begin(), l.inputs.end(), n) == l.inputs.end()) l.inputs.push_back (n);
    for (auto& p : ports (c, JackPortIsInput))
        if (const auto n = clientOf (p); n != clientName && std::find (l.outputs.begin(), l.outputs.end(), n) == l.outputs.end()) l.outputs.push_back (n);
    api().client_close (c);
    return l;
}

//==============================================================================
struct Client::Impl
{
    jack_client_t* client = nullptr;
    std::string inputClient, outputClient;
    std::vector<jack_port_t*> inPorts, outPorts;
    std::vector<const float*> insNow;
    std::vector<float*> outsNow;
    std::vector<int> activeIns, activeOuts;   // read on JACK's thread: changed only while stopped
    mutable std::mutex callbackLock;
    Callback callback;
    std::atomic<bool> hasCallback { false }, active { false }, dead { false };
    std::atomic<int> xruns { 0 };
    std::function<void()> connectionsChanged, shutdown;

    static int process (jack_nframes_t n, void* arg)
    {
        auto& m = *static_cast<Impl*> (arg);
        // Never waits: if the message thread holds the lock (choosing channels), a quiet block.
        std::unique_lock<std::mutex> l (m.callbackLock, std::try_to_lock);
        if (! l.owns_lock() || ! m.hasCallback.load())
        {
            for (auto* p : m.outPorts)
                if (auto* b = (float*) api().port_get_buffer (p, n)) std::fill (b, b + n, 0.0f);
            return 0;
        }
        size_t ni = 0, no = 0;
        for (int i : m.activeIns)
            if (auto* b = (const float*) api().port_get_buffer (m.inPorts[(size_t) i], n)) m.insNow[ni++] = b;
        for (int o : m.activeOuts)
            if (auto* b = (float*) api().port_get_buffer (m.outPorts[(size_t) o], n)) m.outsNow[no++] = b;
        if (ni + no > 0) m.callback (m.insNow.data(), (int) ni, m.outsNow.data(), (int) no, (int) n);
        return 0;
    }
    static int xrun (void* arg) { static_cast<Impl*> (arg)->xruns.fetch_add (1); return 0; }
    static void connections (jack_port_id_t, jack_port_id_t, int, void* arg)
    {
        auto& m = *static_cast<Impl*> (arg);
        if (m.connectionsChanged) m.connectionsChanged();
    }
    static void gone (void* arg)
    {
        // The server went: the client isn't to be touched again (not even closed), as JUCE's.
        auto& m = *static_cast<Impl*> (arg);
        m.dead = true;
        m.active = false;
        if (m.shutdown) m.shutdown();
    }
};

Client::Client (const std::string& inputClient, const std::string& outputClient) : impl (std::make_unique<Impl>())
{
    auto& m = *impl;
    m.inputClient = inputClient;
    m.outputClient = outputClient;
    if (! available()) return;
    int status = 0;
    m.client = api().client_open (clientName, JackNoStartServer, &status);
    if (m.client == nullptr) return;
    api().set_error_function (&quietly);
    // A port of Kalibre's own for each of the other client's channels, as JUCE registers them.
    const auto ins = inputChannelNames(), outs = outputChannelNames();
    for (size_t i = 0; i < ins.size(); ++i)
        m.inPorts.push_back (api().port_register (m.client, ("in_" + std::to_string (i + 1)).c_str(), audioType, JackPortIsInput, 0));
    for (size_t i = 0; i < outs.size(); ++i)
        m.outPorts.push_back (api().port_register (m.client, ("out_" + std::to_string (i + 1)).c_str(), audioType, JackPortIsOutput, 0));
    m.insNow.assign (m.inPorts.size() + 2, nullptr);
    m.outsNow.assign (m.outPorts.size() + 2, nullptr);
}

Client::~Client()
{
    close();
    if (impl->client != nullptr && ! impl->dead.load()) api().client_close (impl->client);
}

bool Client::connected() const { return impl->client != nullptr && ! impl->dead.load(); }

std::vector<std::string> Client::outputChannelNames() const
{
    std::vector<std::string> out;
    if (! connected()) return out;
    for (auto& p : portsOfClient (impl->client, impl->outputClient, JackPortIsInput)) out.push_back (channelOf (p));
    return out;
}

std::vector<std::string> Client::inputChannelNames() const
{
    std::vector<std::string> out;
    if (! connected()) return out;
    for (auto& p : portsOfClient (impl->client, impl->inputClient, JackPortIsOutput)) out.push_back (channelOf (p));
    return out;
}

double Client::rate() const { return connected() ? (double) api().get_sample_rate (impl->client) : 0.0; }
int Client::bufferSize() const { return connected() ? (int) api().get_buffer_size (impl->client) : 0; }

std::string Client::open (const std::vector<int>& ins, const std::vector<int>& outs)
{
    auto& m = *impl;
    if (! connected()) return "No JACK client running";
    close();
    m.xruns = 0;
    api().set_process_callback (m.client, &Impl::process, &m);
    api().set_port_connect_callback (m.client, &Impl::connections, &m);
    api().on_shutdown (m.client, &Impl::gone, &m);
    api().set_xrun_callback (m.client, &Impl::xrun, &m);
    m.activeIns.clear();
    m.activeOuts.clear();
    if (api().activate (m.client) != 0) return "Failed to activate JACK client";
    m.active = true;
    std::string error;
    const auto from = portsOfClient (m.client, m.inputClient, JackPortIsOutput);
    for (int i : ins)
        if (i >= 0 && (size_t) i < from.size() && (size_t) i < m.inPorts.size()
            && api().connect (m.client, from[(size_t) i].c_str(), api().port_name (m.inPorts[(size_t) i])) != 0)
            error = "Cannot connect input port " + std::to_string (i) + " (" + from[(size_t) i] + ")";
    const auto to = portsOfClient (m.client, m.outputClient, JackPortIsInput);
    for (int o : outs)
        if (o >= 0 && (size_t) o < to.size() && (size_t) o < m.outPorts.size()
            && api().connect (m.client, api().port_name (m.outPorts[(size_t) o]), to[(size_t) o].c_str()) != 0)
            error = "Cannot connect output port " + std::to_string (o) + " (" + to[(size_t) o] + ")";
    // Played: what's connected now, as JUCE does (the musician may connect more themself).
    {
        std::lock_guard<std::mutex> l (m.callbackLock);
        m.activeIns = connectedInputs();
        m.activeOuts = connectedOutputs();
    }
    return error;
}

void Client::close()
{
    auto& m = *impl;
    stop();
    if (m.client != nullptr && m.active.exchange (false) && ! m.dead.load())
    {
        api().deactivate (m.client);   // JACK's thread is done with us once it returns
        api().set_xrun_callback (m.client, &Impl::xrun, nullptr);
        api().set_process_callback (m.client, &Impl::process, nullptr);
        api().set_port_connect_callback (m.client, &Impl::connections, nullptr);
        api().on_shutdown (m.client, &Impl::gone, nullptr);
    }
}

void Client::start (Callback cb)
{
    std::lock_guard<std::mutex> l (impl->callbackLock);
    impl->callback = std::move (cb);
    impl->hasCallback = (bool) impl->callback;
}

void Client::stop()
{
    std::lock_guard<std::mutex> l (impl->callbackLock);   // waits for a block in the callback
    impl->hasCallback = false;
    impl->callback = nullptr;
}

bool Client::isOpen() const { return impl->active.load(); }

bool Client::useConnected()
{
    auto ins = connectedInputs(), outs = connectedOutputs();
    std::lock_guard<std::mutex> l (impl->callbackLock);
    if (ins == impl->activeIns && outs == impl->activeOuts) return false;
    impl->activeIns = std::move (ins);
    impl->activeOuts = std::move (outs);
    return true;
}

std::vector<int> Client::activeInputs() const { std::lock_guard<std::mutex> l (impl->callbackLock); return impl->activeIns; }
std::vector<int> Client::activeOutputs() const { std::lock_guard<std::mutex> l (impl->callbackLock); return impl->activeOuts; }

std::vector<int> Client::connectedOutputs() const
{
    std::vector<int> v;
    if (! connected()) return v;
    for (size_t i = 0; i < impl->outPorts.size(); ++i) if (impl->outPorts[i] != nullptr && api().port_connected (impl->outPorts[i])) v.push_back ((int) i);
    return v;
}

std::vector<int> Client::connectedInputs() const
{
    std::vector<int> v;
    if (! connected()) return v;
    for (size_t i = 0; i < impl->inPorts.size(); ++i) if (impl->inPorts[i] != nullptr && api().port_connected (impl->inPorts[i])) v.push_back ((int) i);
    return v;
}

void Client::onConnectionsChanged (std::function<void()> f) { impl->connectionsChanged = std::move (f); }
void Client::onShutdown (std::function<void()> f) { impl->shutdown = std::move (f); }

int Client::inputLatency() const
{
    int most = 0;
    if (! connected()) return most;
    for (auto* p : impl->inPorts) if (p != nullptr) most = std::max (most, (int) api().port_get_total_latency (impl->client, p));
    return most;
}

int Client::outputLatency() const
{
    int most = 0;
    if (! connected()) return most;
    for (auto* p : impl->outPorts) if (p != nullptr) most = std::max (most, (int) api().port_get_total_latency (impl->client, p));
    return most;
}

int Client::xruns() const { return impl->xruns.load(); }

} // namespace kf::jack

#endif
