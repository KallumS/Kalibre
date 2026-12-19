// kf::coremidi: see CoreMidi.h and docs/framework/coremidi.md.
#include "CoreMidi.h"

#if defined(__APPLE__)

#include <CoreMIDI/CoreMIDI.h>
#include <mach/mach_time.h>
#include <algorithm>
#include <cctype>
#include <mutex>

namespace kf::coremidi
{

namespace
{
std::string toString (CFStringRef s)
{
    if (s == nullptr) return {};
    const CFIndex length = CFStringGetLength (s);
    std::string out ((size_t) CFStringGetMaximumSizeForEncoding (length, kCFStringEncodingUTF8) + 1, '\0');
    if (! CFStringGetCString (s, out.data(), (CFIndex) out.size(), kCFStringEncodingUTF8)) return {};
    out.resize (std::char_traits<char>::length (out.c_str()));
    return out;
}

CFStringRef cf (const std::string& s) { return CFStringCreateWithCString (nullptr, s.c_str(), kCFStringEncodingUTF8); }

mach_timebase_info_data_t timebase()
{
    static const auto t = [] { mach_timebase_info_data_t i {}; mach_timebase_info (&i); return i; }();
    return t;
}

double secondsOf (MIDITimeStamp t)
{
    if (t == 0) t = mach_absolute_time();
    const auto tb = timebase();
    return (double) t * tb.numer / tb.denom * 1.0e-9;
}

MIDITimeStamp hostTimeOf (double seconds)
{
    if (seconds <= 0) return 0;
    const auto tb = timebase();
    return (MIDITimeStamp) (seconds * 1.0e9 * tb.denom / tb.numer);
}

// Everyone watching ports, told from CoreMIDI's notifications.
std::mutex watchersLock;
std::vector<std::function<void()>*> watchers;

// One CoreMIDI client for the process, made on the first call (the message thread:
// its notifications arrive on the run loop that made it).
MIDIClientRef client()
{
    static MIDIClientRef c = []
    {
        MIDIClientRef made = 0;
        MIDIClientCreateWithBlock (CFSTR ("Kalibre"), &made, ^(const MIDINotification* n) {
            if (n == nullptr || n->messageID != kMIDIMsgSetupChanged) return;
            std::lock_guard<std::mutex> l (watchersLock);
            for (auto* w : watchers) (*w)();
        });
        return made;
    }();
    return c;
}

// A port's name and identifier, as JUCE gives them (its CoreMIDI code's own rules).
struct Info
{
    std::string name, identifier;
    bool empty() const { return name.empty() && identifier.empty(); }
};

std::string stringProperty (MIDIObjectRef o, CFStringRef p)
{
    CFStringRef s = nullptr;
    if (MIDIObjectGetStringProperty (o, p, &s) != noErr || s == nullptr) return {};
    auto out = toString (s);
    CFRelease (s);
    return out;
}

Info infoOf (MIDIObjectRef o)
{
    Info i;
    i.name = stringProperty (o, kMIDIPropertyName);
    SInt32 id = 0;
    if (MIDIObjectGetIntegerProperty (o, kMIDIPropertyUniqueID, &id) == noErr) i.identifier = std::to_string (id);
    else i.identifier = stringProperty (o, kMIDIPropertyUniqueID);
    return i;
}

bool startsWithIgnoringCase (const std::string& s, const std::string& start)
{
    if (start.size() > s.size()) return false;
    for (size_t k = 0; k < start.size(); ++k)
        if (std::tolower ((unsigned char) s[k]) != std::tolower ((unsigned char) start[k])) return false;
    return true;
}

std::string trimEnd (std::string s)
{
    while (! s.empty() && std::isspace ((unsigned char) s.back())) s.pop_back();
    return s;
}

Info endpointInfo (MIDIEndpointRef e, bool external)
{
    MIDIEntityRef entity = 0;
    MIDIEndpointGetEntity (e, &entity);
    if (entity == 0) return infoOf (e);   // probably virtual
    auto result = infoOf (e);
    if (result.empty()) result = infoOf (entity);
    MIDIDeviceRef device = 0;
    MIDIEntityGetDevice (entity, &device);
    if (device == 0) return result;
    const auto d = infoOf (device);
    if (d.empty()) return result;
    // An external device with one entity: its own name, not the endpoint's.
    if (external && MIDIDeviceGetNumberOfEntities (device) < 2) { result.name = d.name; return result; }
    if (! startsWithIgnoringCase (result.name, d.name))
        return { trimEnd (d.name + " " + result.name), d.identifier + " " + result.identifier };
    return result;
}

Info connectedInfo (MIDIEndpointRef e)
{
    Info result;
    CFDataRef connections = nullptr;
    MIDIObjectGetDataProperty (e, kMIDIPropertyConnectionUniqueID, &connections);
    if (connections != nullptr)
    {
        const auto count = (int) CFDataGetLength (connections) / (int) sizeof (MIDIUniqueID);
        const auto* ids = reinterpret_cast<const std::uint8_t*> (CFDataGetBytePtr (connections));
        for (int k = 0; k < count; ++k)
        {
            const auto* b = ids + k * 4;   // big-endian
            const auto id = (MIDIUniqueID) (((std::uint32_t) b[0] << 24) | ((std::uint32_t) b[1] << 16) | ((std::uint32_t) b[2] << 8) | b[3]);
            MIDIObjectRef o = 0;
            MIDIObjectType type {};
            if (MIDIObjectFindByUniqueID (id, &o, &type) != noErr) continue;
            const auto i = type == kMIDIObjectType_ExternalSource || type == kMIDIObjectType_ExternalDestination
                               ? endpointInfo ((MIDIEndpointRef) o, true) : infoOf (o);
            if (i.empty()) continue;
            result.name += (result.name.empty() ? "" : ", ") + i.name;
            result.identifier += (result.identifier.empty() ? "" : ", ") + i.identifier;
        }
        CFRelease (connections);
    }
    if (result.empty()) return endpointInfo (e, false);
    return result;
}

Port portOf (MIDIEndpointRef e)
{
    const auto i = connectedInfo (e);
    return { i.name, i.identifier, (std::uint32_t) e };
}

// MIDI 1.0 event lists (UMP) to whole messages, a long system exclusive put together.
struct Parser
{
    Receive receive;
    std::vector<std::uint8_t> sysex;
    size_t sysexLength = 0;
    bool inSysex = false;

    Parser() { sysex.resize (65536); }

    void parse (const MIDIEventList* list)
    {
        if (list == nullptr || ! receive) return;
        const MIDIEventPacket* p = &list->packet[0];
        for (UInt32 k = 0; k < list->numPackets; ++k)
        {
            const double at = secondsOf (p->timeStamp);
            for (UInt32 w = 0; w < p->wordCount;)
            {
                const std::uint32_t w0 = p->words[w];
                const int type = (int) (w0 >> 28);
                const int words = type <= 2 || type == 6 || type == 7 ? 1 : type <= 4 || type == 8 || type == 9 || type == 0xA ? 2 : type == 0xB || type == 0xC ? 3 : 4;
                if (type == 1 || type == 2)
                {
                    const std::uint8_t s = (std::uint8_t) (w0 >> 16), d1 = (std::uint8_t) ((w0 >> 8) & 0x7F), d2 = (std::uint8_t) (w0 & 0x7F);
                    int size = 3;
                    if (type == 2) size = (s & 0xF0) == 0xC0 || (s & 0xF0) == 0xD0 ? 2 : 3;
                    else if (s == 0xF1 || s == 0xF3) size = 2;
                    else if (s == 0xF2) size = 3;
                    else size = 1;
                    const std::uint8_t bytes[3] { s, d1, d2 };
                    receive (bytes, size, at);
                }
                else if (type == 3 && w + 1 < p->wordCount)
                {
                    const std::uint32_t w1 = p->words[w + 1];
                    const int status = (int) ((w0 >> 20) & 0xF), n = std::min (6, (int) ((w0 >> 16) & 0xF));
                    const std::uint8_t data[6] { (std::uint8_t) (w0 >> 8), (std::uint8_t) w0, (std::uint8_t) (w1 >> 24),
                                                 (std::uint8_t) (w1 >> 16), (std::uint8_t) (w1 >> 8), (std::uint8_t) w1 };
                    if (status == 0 || status == 1) { sysex[0] = 0xF0; sysexLength = 1; inSysex = true; }
                    if (inSysex)
                        for (int b = 0; b < n && sysexLength + 1 < sysex.size(); ++b) sysex[sysexLength++] = data[b] & 0x7F;
                    if (inSysex && (status == 0 || status == 3))
                    {
                        sysex[sysexLength++] = 0xF7;
                        receive (sysex.data(), (int) sysexLength, at);
                        inSysex = false;
                    }
                }
                w += (UInt32) words;
            }
            p = MIDIEventPacketNext (p);
        }
    }
};

// Whole messages to MIDI 1.0 event list words, each message's words together.
std::vector<std::vector<std::uint32_t>> wordsOf (const std::uint8_t* bytes, int size)
{
    std::vector<std::vector<std::uint32_t>> out;
    for (int i = 0; i < size;)
    {
        const std::uint8_t s = bytes[i];
        if (s == 0xF0)
        {
            int end = i + 1;
            while (end < size && bytes[end] != 0xF7) ++end;
            const int n = end - (i + 1);
            for (int at = 0; at < n || (n == 0 && at == 0); at += 6)
            {
                const int count = std::min (6, n - at);
                const int status = n <= 6 ? 0 : at == 0 ? 1 : at + 6 >= n ? 3 : 2;
                std::uint8_t d[6] {};
                for (int b = 0; b < count; ++b) d[b] = bytes[i + 1 + at + b];
                out.push_back ({ 0x30000000u | ((std::uint32_t) status << 20) | ((std::uint32_t) count << 16) | ((std::uint32_t) d[0] << 8) | d[1],
                                 ((std::uint32_t) d[2] << 24) | ((std::uint32_t) d[3] << 16) | ((std::uint32_t) d[4] << 8) | d[5] });
                if (n == 0) break;
            }
            i = end + 1;
            continue;
        }
        if (s < 0x80) { ++i; continue; }   // a stray data byte
        int length = 3;
        if (s >= 0xF8 || s == 0xF6) length = 1;
        else if (s == 0xF1 || s == 0xF3) length = 2;
        else if (s >= 0xF0) length = 3;
        else if ((s & 0xF0) == 0xC0 || (s & 0xF0) == 0xD0) length = 2;
        const std::uint8_t d1 = length > 1 && i + 1 < size ? bytes[i + 1] : 0, d2 = length > 2 && i + 2 < size ? bytes[i + 2] : 0;
        const std::uint32_t type = s >= 0xF0 ? 0x10000000u : 0x20000000u;
        out.push_back ({ type | ((std::uint32_t) s << 16) | ((std::uint32_t) d1 << 8) | d2 });
        i += length;
    }
    return out;
}

// An event list of these messages, all at one time.
std::vector<std::uint8_t> listOf (const std::uint8_t* bytes, int size, MIDITimeStamp at)
{
    const auto messages = wordsOf (bytes, size);
    size_t words = 0;
    for (auto& m : messages) words += m.size();
    std::vector<std::uint8_t> storage (sizeof (MIDIEventList) + (messages.size() + 1) * sizeof (MIDIEventPacket) + words * 4 + 256);
    auto* list = reinterpret_cast<MIDIEventList*> (storage.data());
    auto* packet = MIDIEventListInit (list, kMIDIProtocol_1_0);
    for (auto& m : messages)
        packet = MIDIEventListAdd (list, storage.size(), packet, at, m.size(), m.data());
    return storage;
}
} // namespace

std::vector<Port> sources()
{
    client();
    std::vector<Port> out;
    for (ItemCount k = 0, n = MIDIGetNumberOfSources(); k < n; ++k)
        if (auto e = MIDIGetSource (k)) out.push_back (portOf (e));
    return out;
}

std::vector<Port> destinations()
{
    client();
    std::vector<Port> out;
    for (ItemCount k = 0, n = MIDIGetNumberOfDestinations(); k < n; ++k)
        if (auto e = MIDIGetDestination (k)) out.push_back (portOf (e));
    return out;
}

std::shared_ptr<void> watchPorts (std::function<void()> changed)
{
    client();
    auto* f = new std::function<void()> (std::move (changed));
    {
        std::lock_guard<std::mutex> l (watchersLock);
        watchers.push_back (f);
    }
    return std::shared_ptr<void> (f, [] (void* p)
    {
        auto* fn = static_cast<std::function<void()>*> (p);
        {
            std::lock_guard<std::mutex> l (watchersLock);
            watchers.erase (std::remove (watchers.begin(), watchers.end(), fn), watchers.end());
        }
        delete fn;
    });
}

double now() { return secondsOf (mach_absolute_time()); }

//==============================================================================
struct Input::Impl
{
    MIDIPortRef port = 0;
    MIDIEndpointRef source = 0;
    Parser parser;
};

Input::Input() : impl (std::make_unique<Impl>()) {}
Input::~Input() { close(); }

std::string Input::open (const std::string& identifier, Receive r)
{
    close();
    MIDIEndpointRef found = 0;
    for (auto& p : sources()) if (p.identifier == identifier) { found = p.endpoint; break; }
    if (found == 0) return "That MIDI input isn't there.";
    auto& m = *impl;
    m.parser.receive = std::move (r);
    auto* parser = &m.parser;
    if (MIDIInputPortCreateWithProtocol (client(), CFSTR ("Kalibre in"), kMIDIProtocol_1_0, &m.port,
                                         ^(const MIDIEventList* list, void*) { parser->parse (list); }) != noErr)
        return "The MIDI input couldn't be opened.";
    if (MIDIPortConnectSource (m.port, found, nullptr) != noErr)
    {
        MIDIPortDispose (m.port);
        m.port = 0;
        return "The MIDI input couldn't be listened to.";
    }
    m.source = found;
    return {};
}

void Input::close()
{
    auto& m = *impl;
    if (m.port != 0)
    {
        if (m.source != 0) MIDIPortDisconnectSource (m.port, m.source);
        MIDIPortDispose (m.port);   // no more calls once it returns
    }
    m.port = 0;
    m.source = 0;
}

bool Input::isOpen() const { return impl->port != 0; }

//==============================================================================
struct Output::Impl
{
    MIDIPortRef port = 0;
    MIDIEndpointRef destination = 0;
};

Output::Output() : impl (std::make_unique<Impl>()) {}
Output::~Output() { close(); }

std::string Output::open (const std::string& identifier)
{
    close();
    MIDIEndpointRef found = 0;
    for (auto& p : destinations()) if (p.identifier == identifier) { found = p.endpoint; break; }
    if (found == 0) return "That MIDI output isn't there.";
    if (MIDIOutputPortCreate (client(), CFSTR ("Kalibre out"), &impl->port) != noErr) return "The MIDI output couldn't be opened.";
    impl->destination = found;
    return {};
}

void Output::close()
{
    if (impl->port != 0) MIDIPortDispose (impl->port);
    impl->port = 0;
    impl->destination = 0;
}

bool Output::isOpen() const { return impl->port != 0; }

void Output::send (const std::uint8_t* bytes, int size, double seconds)
{
    if (impl->port == 0 || size <= 0) return;
    auto list = listOf (bytes, size, hostTimeOf (seconds));
    MIDISendEventList (impl->port, impl->destination, reinterpret_cast<MIDIEventList*> (list.data()));
}

//==============================================================================
VirtualSource::VirtualSource (const std::string& name)
{
    auto n = cf (name);
    MIDIEndpointRef e = 0;
    MIDISourceCreateWithProtocol (client(), n, kMIDIProtocol_1_0, &e);
    CFRelease (n);
    endpoint = (std::uint32_t) e;
}

VirtualSource::~VirtualSource() { if (endpoint != 0) MIDIEndpointDispose (endpoint); }

void VirtualSource::send (const std::uint8_t* bytes, int size)
{
    if (endpoint == 0 || size <= 0) return;
    auto list = listOf (bytes, size, 0);
    MIDIReceivedEventList (endpoint, reinterpret_cast<MIDIEventList*> (list.data()));
}

std::string VirtualSource::identifier() const { return infoOf (endpoint).identifier; }

struct VirtualDestination::Impl
{
    MIDIEndpointRef endpoint = 0;
    Parser parser;
};

VirtualDestination::VirtualDestination (const std::string& name, Receive r) : impl (std::make_unique<Impl>())
{
    impl->parser.receive = std::move (r);
    auto* parser = &impl->parser;
    auto n = cf (name);
    MIDIDestinationCreateWithProtocol (client(), n, kMIDIProtocol_1_0, &impl->endpoint,
                                       ^(const MIDIEventList* list, void*) { parser->parse (list); });
    CFRelease (n);
}

VirtualDestination::~VirtualDestination() { if (impl->endpoint != 0) MIDIEndpointDispose (impl->endpoint); }

std::string VirtualDestination::identifier() const { return infoOf (impl->endpoint).identifier; }

} // namespace kf::coremidi

#endif
