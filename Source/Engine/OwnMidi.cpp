#include "Maths.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "OwnMidi.h"
#include "Messages.h"
#include "OwnAudioDevice.h"

#if KF_MAC
 #include "CoreMidi.h"
 #define KAL_OWN_MIDI 1
namespace md = kf::coremidi;
#elif KF_WINDOWS
 #include "WinMidi.h"
 #define KAL_OWN_MIDI 1
namespace md = kf::winmidi;
#elif KF_LINUX && defined(KF_HAS_ALSA)
 #include "AlsaMidi.h"
 #define KAL_OWN_MIDI 1
namespace md = kf::alsamidi;
#else
 #define KAL_OWN_MIDI 0
#endif


namespace kal::ownmidi
{

bool wanted() { return KAL_OWN_MIDI; }   // JUCE's ports and KALIBRE_JUCE_DEVICES are gone (0199 layer 7, piece 5b)

//==============================================================================
struct Inputs::Impl
{
    Heard heard;
   #if KAL_OWN_MIDI
    std::map<std::string, std::unique_ptr<md::Input>> open;
    std::shared_ptr<void> watch;
   #endif
    std::set<std::string> off;   // switched off on the Audio tab
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);
};

Inputs::Inputs (Heard h) : impl (std::make_unique<Impl>())
{
    impl->heard = std::move (h);
   #if KAL_OWN_MIDI
    // A port plugged in or out: looked at again on the message thread.
    impl->watch = md::watchPorts ([this, token = std::weak_ptr<bool> (impl->alive)]
    {
        kf::messages::post ([this, token] { if (! token.expired()) refresh(); });
    });
   #endif
    refresh();
}

Inputs::~Inputs()
{
    impl->alive.reset();
   #if KAL_OWN_MIDI
    impl->watch.reset();
    impl->open.clear();   // each closed: no more calls once it returns
   #endif
}

void Inputs::refresh()
{
   #if KAL_OWN_MIDI
    auto& m = *impl;
    const auto ports = md::sources();
    for (auto it = m.open.begin(); it != m.open.end();)
    {
        const bool still = m.off.count (it->first) == 0
                        && std::any_of (ports.begin(), ports.end(), [&] (auto& p) { return p.identifier == it->first; });
        it = still ? std::next (it) : m.open.erase (it);
    }
    for (auto& p : ports)
    {
        if (m.open.count (p.identifier) > 0 || m.off.count (p.identifier) > 0) continue;
        auto in = std::make_unique<md::Input>();
        const auto id = kf::String (p.identifier);
        auto* heard = &m.heard;
        if (in->open (p.identifier, [heard, id] (const std::uint8_t* b, int n, double seconds)
                      { (*heard) (id, kf::midi::Message (b, n, seconds)); }).empty())
            m.open[p.identifier] = std::move (in);
    }
   #endif
}

std::vector<Inputs::Port> Inputs::ports() const
{
    std::vector<Port> list;
   #if KAL_OWN_MIDI
    for (auto& p : md::sources())
        list.push_back ({ kf::String (p.name), kf::String (p.identifier), impl->off.count (p.identifier) == 0 });
   #endif
    return list;
}

void Inputs::setOn (const kf::String& identifier, bool on)
{
    if (on) impl->off.erase (identifier.toStdString());
    else impl->off.insert (identifier.toStdString());
    refresh();
}

int Inputs::count() const
{
   #if KAL_OWN_MIDI
    return (int) impl->open.size();
   #else
    return 0;
   #endif
}

//==============================================================================
namespace
{
#if KAL_OWN_MIDI
struct OwnOutput final : public Output
{
    md::Output out;
    void sendMessageNow (const kf::midi::Message& m) override { out.send (m.getRawData(), m.getRawDataSize()); }
    void sendBlockOfMessages (const kf::midi::Buffer& b, double startMs, double rate) override
    {
        // The same clock as JUCE's, so a time in milliseconds is a time the output holds it to
        // (CoreMIDI itself on the Mac; on Windows and Linux, the output's own thread).
        for (const auto m : b)
            out.send (m.data, m.numBytes, (startMs + 1000.0 * m.samplePosition / rate) * 0.001);
    }
};

std::vector<PortInfo> infos (const std::vector<md::Port>& ports)
{
    std::vector<PortInfo> v;
    for (auto& p : ports) v.push_back ({ p.name, p.identifier });
    return v;
}
#endif
std::unique_ptr<Ports>& tests() { static std::unique_ptr<Ports> p; return p; }
} // namespace

void listPortsForTests (std::unique_ptr<Ports> p) { tests() = std::move (p); }

std::vector<PortInfo> inputPorts()
{
    if (tests() != nullptr) return tests()->inputs;
   #if KAL_OWN_MIDI
    return infos (md::sources());
   #else
    return {};
   #endif
}

std::vector<PortInfo> outputPorts()
{
    if (tests() != nullptr) return tests()->outputs;
   #if KAL_OWN_MIDI
    return infos (md::destinations());
   #else
    return {};
   #endif
}

std::unique_ptr<Output> openOutput (const kf::String& identifier)
{
   #if KAL_OWN_MIDI
    auto o = std::make_unique<OwnOutput>();
    if (! o->out.open (identifier.toStdString()).empty()) return nullptr;
    return o;
   #else
    kf::ignoreUnused (identifier);
    return nullptr;
   #endif
}

} // namespace kal::ownmidi
