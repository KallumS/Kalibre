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

using namespace juce;

namespace kal::ownmidi
{

bool wanted() { return KAL_OWN_MIDI && owndevices::wanted(); }

//==============================================================================
struct Inputs::Impl
{
    Heard heard;
   #if KAL_OWN_MIDI
    std::map<std::string, std::unique_ptr<md::Input>> open;
    std::shared_ptr<void> watch;
   #endif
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
        const bool still = std::any_of (ports.begin(), ports.end(), [&] (auto& p) { return p.identifier == it->first; });
        it = still ? std::next (it) : m.open.erase (it);
    }
    for (auto& p : ports)
    {
        if (m.open.count (p.identifier) > 0) continue;
        auto in = std::make_unique<md::Input>();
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
   #if KAL_OWN_MIDI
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

#if KAL_OWN_MIDI
struct OwnOutput final : public Output
{
    md::Output out;
    void sendMessageNow (const MidiMessage& m) override { out.send (m.getRawData(), m.getRawDataSize()); }
    void sendBlockOfMessages (const MidiBuffer& b, double startMs, double rate) override
    {
        // The same clock as JUCE's, so a time in milliseconds is a time the output holds it to
        // (CoreMIDI itself on the Mac; on Windows and Linux, the output's own thread).
        for (const auto m : b)
            out.send (m.data, m.numBytes, (startMs + 1000.0 * m.samplePosition / rate) * 0.001);
    }
};
#endif
} // namespace

std::unique_ptr<Output> openOutput (const String& identifier, bool own)
{
   #if KAL_OWN_MIDI
    if (own)
    {
        auto o = std::make_unique<OwnOutput>();
        if (! o->out.open (identifier.toStdString()).empty()) return nullptr;
        return o;
    }
   #else
    kf::ignoreUnused (own);
   #endif
    if (auto o = MidiOutput::openDevice (identifier)) return std::make_unique<JuceOutput> (std::move (o));
    return nullptr;
}

} // namespace kal::ownmidi
