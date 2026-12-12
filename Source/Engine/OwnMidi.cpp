#include "OwnMidi.h"
#include "OwnAudioDevice.h"

#if JUCE_MAC
#include "CoreMidi.h"
#endif

using namespace juce;

namespace kal::ownmidi
{

bool wanted() { return owndevices::wanted(); }

//==============================================================================
struct Inputs::Impl
{
    Heard heard;
   #if JUCE_MAC
    std::map<std::string, std::unique_ptr<kf::coremidi::Input>> open;
    std::shared_ptr<void> watch;
   #endif
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);
};

Inputs::Inputs (Heard h) : impl (std::make_unique<Impl>())
{
    impl->heard = std::move (h);
   #if JUCE_MAC
    // A port plugged in or out: looked at again on the message thread.
    impl->watch = kf::coremidi::watchPorts ([this, token = std::weak_ptr<bool> (impl->alive)]
    {
        MessageManager::callAsync ([this, token] { if (! token.expired()) refresh(); });
    });
   #endif
    refresh();
}

Inputs::~Inputs()
{
    impl->alive.reset();
   #if JUCE_MAC
    impl->watch.reset();
    impl->open.clear();   // each closed: no more calls once it returns
   #endif
}

void Inputs::refresh()
{
   #if JUCE_MAC
    auto& m = *impl;
    const auto ports = kf::coremidi::sources();
    for (auto it = m.open.begin(); it != m.open.end();)
    {
        const bool still = std::any_of (ports.begin(), ports.end(), [&] (auto& p) { return p.identifier == it->first; });
        it = still ? std::next (it) : m.open.erase (it);
    }
    for (auto& p : ports)
    {
        if (m.open.count (p.identifier) > 0) continue;
        auto in = std::make_unique<kf::coremidi::Input>();
        const auto id = String::fromUTF8 (p.identifier.c_str());
        auto* heard = &m.heard;
        if (in->open (p.identifier, [heard, id] (const std::uint8_t* b, int n, double seconds)
                      { (*heard) (id, MidiMessage (b, n, seconds)); }).empty())
            m.open[p.identifier] = std::move (in);
    }
   #endif
}

int Inputs::count() const
{
   #if JUCE_MAC
    return (int) impl->open.size();
   #else
    return 0;
   #endif
}

//==============================================================================
namespace
{
struct JuceOutput final : public Output
{
    std::unique_ptr<MidiOutput> out;
    explicit JuceOutput (std::unique_ptr<MidiOutput> o) : out (std::move (o)) { out->startBackgroundThread(); }
    void sendMessageNow (const MidiMessage& m) override { out->sendMessageNow (m); }
    void sendBlockOfMessages (const MidiBuffer& b, double startMs, double rate) override { out->sendBlockOfMessages (b, startMs, rate); }
};

#if JUCE_MAC
struct OwnOutput final : public Output
{
    kf::coremidi::Output out;
    void sendMessageNow (const MidiMessage& m) override { out.send (m.getRawData(), m.getRawDataSize()); }
    void sendBlockOfMessages (const MidiBuffer& b, double startMs, double rate) override
    {
        // The same clock (the Mac's), so a time in milliseconds is a time CoreMIDI holds it to.
        for (const auto m : b)
            out.send (m.data, m.numBytes, (startMs + 1000.0 * m.samplePosition / rate) * 0.001);
    }
};
#endif
} // namespace

std::unique_ptr<Output> openOutput (const String& identifier, bool own)
{
   #if JUCE_MAC
    if (own)
    {
        auto o = std::make_unique<OwnOutput>();
        if (! o->out.open (identifier.toStdString()).empty()) return nullptr;
        return o;
    }
   #else
    ignoreUnused (own);
   #endif
    if (auto o = MidiOutput::openDevice (identifier)) return std::make_unique<JuceOutput> (std::move (o));
    return nullptr;
}

} // namespace kal::ownmidi
