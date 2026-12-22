// Kalibre's own Audio Unit hosting (AuHost.h): the Mac's.
#include "Threads.h"
#include "MidiMessage.h"
#include "Locks.h"
#include "System.h"
#include "Maths.h"
#include "AuHost.h"
#include "Messages.h"

#import <AudioToolbox/AudioToolbox.h>
#import <AudioUnit/AUCocoaUIView.h>
#import <CoreAudioKit/CoreAudioKit.h>
#import <CoreMIDI/CoreMIDI.h>
#include <mach/mach_time.h>

#include "Clock.h"
#include "Files.h"
#include "DevicePanel.h"
#include "Plugin.h"

#include "ChannelSetCoreAudio.h"
#if KALIBRE_HOSTS_ARA
 #include <ARA_API/ARAAudioUnit.h>
#endif

#include <array>
#include <map>
#include <algorithm>
#include <cstring>
#include <optional>
#include <vector>

namespace kal::au
{
// The host's words are Kalibre's (0199 layer 7, piece 5c, step 6): the identifiers songs
// save, names, units and preset names, each as songs have always held them.
using String = kf::String;
namespace
{
using kf::audio::ChannelSet;
namespace coreaudio = kf::audio::coreaudio;

// Each bus's speakers, inputs and outputs.
struct SetsLayout
{
    std::vector<ChannelSet> inputBuses, outputBuses;
    const ChannelSet& getChannelSet (bool in, int bus) const { return (in ? inputBuses : outputBuses)[(size_t) bus]; }
};

String fromNS (NSString* s) { return s != nil ? String::fromUTF8 ([s UTF8String]) : String(); }
NSString* toNS (const String& s) { return [NSString stringWithUTF8String: s.toRawUTF8()]; }
// A CFString's UTF-16, up to its end or a nul.
String fromCF (CFStringRef cf)
{
    if (cf == nullptr) return {};
    const auto n = CFStringGetLength (cf);
    std::vector<UniChar> u ((size_t) n + 1, 0);
    CFStringGetCharacters (cf, CFRangeMake (0, n), u.data());
    return String::fromUTF16 (reinterpret_cast<const char16_t*> (u.data()));
}
// Text as a new CFString (UTF-8 in).
CFStringRef toCF (const String& s) { return CFStringCreateWithCString (kCFAllocatorDefault, s.toRawUTF8(), kCFStringEncodingUTF8); }

//==============================================================================
// The four letters of a type, subtype or maker, as the identifiers songs keep spell them.
String letters (OSType t)
{
    // Each byte a character (Latin-1, so a byte past 127 is that code point), up to the first nul.
    std::u32string s;
    for (int shift : { 24, 16, 8, 0 })
    {
        const auto c = (char32_t) ((t >> shift) & 0xff);
        if (c == 0) break;
        s += c;
    }
    return String::fromCharacters (s);
}

OSType osType (String s)
{
    if (s.trim().length() >= 4) s = s.trim();
    s += "    ";
    return (((OSType) (unsigned char) s[0]) << 24) | (((OSType) (unsigned char) s[1]) << 16) | (((OSType) (unsigned char) s[2]) << 8)
         | ((OSType) (unsigned char) s[3]);
}

String identifierOf (const AudioComponentDescription& d)
{
    String s ("AudioUnit:");
    if (d.componentType == kAudioUnitType_MusicDevice) s << "Synths/";
    else if (d.componentType == kAudioUnitType_MusicEffect || d.componentType == kAudioUnitType_Effect) s << "Effects/";
    else if (d.componentType == kAudioUnitType_Generator) s << "Generators/";
    else if (d.componentType == kAudioUnitType_Panner) s << "Panners/";
    else if (d.componentType == kAudioUnitType_Mixer) s << "Mixers/";
    else if (d.componentType == kAudioUnitType_MIDIProcessor) s << "MidiEffects/";
    return s << letters (d.componentType) << "," << letters (d.componentSubType) << "," << letters (d.componentManufacturer);
}

const char* categoryOf (OSType t)
{
    switch (t)
    {
        case kAudioUnitType_Effect:
        case kAudioUnitType_MusicEffect: return "Effect";
        case kAudioUnitType_MusicDevice: return "Synth";
        case kAudioUnitType_Generator: return "Generator";
        case kAudioUnitType_Panner: return "Panner";
        case kAudioUnitType_Mixer: return "Mixer";
        case kAudioUnitType_MIDIProcessor: return "MidiEffects";
        default: return nullptr;
    }
}

void nameAndMaker (AudioComponent c, String& name, String& maker)
{
    CFStringRef cf = nullptr;
    if (AudioComponentCopyName (c, &cf) == noErr && cf != nullptr) { name = fromCF (cf); CFRelease (cf); }
    if (name.containsChar (':'))
    {
        maker = name.upToFirstOccurrenceOf (":", false, false).trim();
        name = name.fromFirstOccurrenceOf (":", false, false).trim();
    }
    if (name.isEmpty()) name = "<Unknown>";
}

// "AudioUnit:Effects/aufx,Sub ,Mkr ": the component, its name, version and maker.
bool fromIdentifier (const String& id, AudioComponentDescription& d, String& name, String& version, String& maker)
{
    if (! id.startsWithIgnoreCase ("AudioUnit:")) return false;
    // Split at each comma, then those empty or only spaces dropped.
    std::vector<String> tokens;
    const auto rest = id.substring (kf::largest (id.lastIndexOfChar (':'), id.lastIndexOfChar ('/')) + 1);
    for (int from = 0; rest.isNotEmpty();)
    {
        const int comma = rest.indexOfChar (from, ',');
        const auto token = rest.substring (from, comma < 0 ? rest.length() : comma);
        if (token.containsNonWhitespaceChars()) tokens.push_back (token);
        if (comma < 0) break;
        from = comma + 1;
    }
    if (tokens.size() != 3) return false;
    d = {};
    d.componentType = osType (tokens[0]);
    d.componentSubType = osType (tokens[1]);
    d.componentManufacturer = osType (tokens[2]);
    auto c = AudioComponentFindNext (nullptr, &d);
    if (c == nullptr) return false;
    nameAndMaker (c, name, maker);
    if (maker.isEmpty()) maker = tokens[2];
    if (version.isEmpty())
        if (UInt32 v = 0; AudioComponentGetVersion (c, &v) == noErr)
            version << (int) (v >> 16) << "." << (int) ((v >> 8) & 0xff) << "." << (int) (v & 0xff);
    return true;
}

// Its .component: the first of the components its Info.plist lists.
bool fromFile (const String& path, AudioComponentDescription& d, String& name, String& version, String& maker)
{
    d = {};
    const kf::File file (path);
    if (! file.hasFileExtension (".component") && ! file.hasFileExtension (".appex")) return false;
    NSBundle* bundle = [NSBundle bundleWithPath: toNS (path)];
    if (bundle == nil) return false;
    if (NSString* n = [bundle objectForInfoDictionaryKey: @"CFBundleName"]; [n isKindOfClass: [NSString class]]) name = fromNS (n);
    if (name.isEmpty()) name = file.getFileNameWithoutExtension();
    if (NSString* v = [bundle objectForInfoDictionaryKey: @"CFBundleVersion"]; [v isKindOfClass: [NSString class]]) version = fromNS (v);
    if (NSString* m = [bundle objectForInfoDictionaryKey: @"CFBundleGetInfoString"]; [m isKindOfClass: [NSString class]]) maker = fromNS (m);
    NSArray* components = [bundle objectForInfoDictionaryKey: @"AudioComponents"];
    if (! [components isKindOfClass: [NSArray class]] || [components count] == 0) return false;
    NSDictionary* dict = [components objectAtIndex: 0];
    d.componentManufacturer = osType (fromNS ((NSString*) [dict valueForKey: @"manufacturer"]));
    d.componentType = osType (fromNS ((NSString*) [dict valueForKey: @"type"]));
    d.componentSubType = osType (fromNS ((NSString*) [dict valueForKey: @"subtype"]));
    return d.componentType != 0 && d.componentSubType != 0;
}

template <class T>
std::optional<T> property (AudioUnit u, AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement e)
{
    T value {};
    auto size = (UInt32) sizeof (value);
    if (AudioUnitGetProperty (u, id, scope, e, &value, &size) != noErr) return {};
    return value;
}

// A property whose size varies (a channel layout): as long as the unit says, at least a T.
template <class T>
std::optional<std::vector<std::uint64_t>> propertyData (AudioUnit u, AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement e)
{
    UInt32 size = 0;
    if (AudioUnitGetPropertyInfo (u, id, scope, e, &size, nullptr) != noErr) return {};
    const auto bytes = kf::largest ((size_t) sizeof (T), (size_t) size);
    std::vector<std::uint64_t> data ((bytes + 7) / 8, 0);   // zeroed, and aligned for any T
    size = (UInt32) bytes;
    if (AudioUnitGetProperty (u, id, scope, e, data.data(), &size) != noErr) return {};
    return data;
}

// True when it failed.
template <class T>
bool setFails (AudioUnit u, AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement e, const T& value)
{
    return AudioUnitSetProperty (u, id, scope, e, &value, sizeof (T)) != noErr;
}

UInt32 elementCount (AudioUnit u, AudioUnitScope scope)
{
    return property<UInt32> (u, kAudioUnitProperty_ElementCount, scope, 0).value_or (0);
}

void busOf (AudioUnit u, bool in, UInt32 i, String& name, ChannelSet& layout)
{
    const AudioUnitScope scope = in ? kAudioUnitScope_Input : kAudioUnitScope_Output;
    name = (in ? "Input #" : "Output #") + String (i + 1);
    CFStringRef cf = nullptr;
    UInt32 size = sizeof (cf);
    if (AudioUnitGetProperty (u, kAudioUnitProperty_ElementName, scope, i, &cf, &size) == noErr && cf != nullptr)
    {
        name = fromNS ((NSString*) cf);
        CFRelease (cf);
    }
    if (auto l = propertyData<AudioChannelLayout> (u, kAudioUnitProperty_AudioChannelLayout, scope, i))
        layout = coreaudio::fromCoreAudio (*reinterpret_cast<const AudioChannelLayout*> (l->data()));
    if (layout.isDisabled())
        if (auto f = property<AudioStreamBasicDescription> (u, kAudioUnitProperty_StreamFormat, scope, i))
            layout = ChannelSet::canonicalChannelSet ((int) f->mChannelsPerFrame);
}

// The plug-in's order of channels, where it says one, for Kalibre's order.
class ChannelOrder
{
public:
    void read (AudioUnit u, bool in)
    {
        channels.clear();
        offsets.clear();
        const auto scope = in ? kAudioUnitScope_Input : kAudioUnitScope_Output;
        for (UInt32 b = 0, n = elementCount (u, scope); b < n; ++b)
        {
            std::vector<size_t> map;
            if (auto l = propertyData<AudioChannelLayout> (u, kAudioUnitProperty_AudioChannelLayout, scope, b))
            {
                const auto& layout = *reinterpret_cast<const AudioChannelLayout*> (l->data());
                const auto kalibre = coreaudio::fromCoreAudio (layout);
                const auto unit = coreaudio::channelsOf (layout);
                for (int c = 0; c < kalibre.size(); ++c)
                {
                    const auto at = std::find (unit.begin(), unit.end(), kalibre.getTypeOfChannel (c));
                    map.push_back (at == unit.end() ? (size_t) -1 : (size_t) (at - unit.begin()));   // -1 if it hasn't it
                }
            }
            offsets.push_back (map.empty() ? unknown : channels.size());
            channels.insert (channels.end(), map.begin(), map.end());
        }
    }
    size_t unitChannel (size_t bus, size_t channel) const noexcept
    {
        if (bus >= offsets.size() || offsets[bus] == unknown) return channel;
        return channels[offsets[bus] + channel];
    }

private:
    static constexpr size_t unknown = std::numeric_limits<size_t>::max();
    std::vector<size_t> offsets, channels;
};

// The plug-in's MIDI out, its bytes made into messages as they come (running
// status, system exclusive across packets), each at the block's start. Never allocates once made.
class MidiBytes
{
public:
    MidiBytes() { sysex.reserve (4096); }
    void push (const uint8* d, int n, kf::midi::Buffer& out)
    {
        for (int i = 0; i < n; ++i)
        {
            const uint8 b = d[i];
            if (b >= 0xf8) { out.addEvent (&b, 1, 0); continue; }   // real time, wherever it falls
            if (inSysex)
            {
                if (b < 0x80 || b == 0xf7)
                {
                    if (sysex.size() < sysex.capacity()) sysex.push_back (b);
                    if (b == 0xf7) { out.addEvent (sysex.data(), (int) sysex.size(), 0); inSysex = false; }
                    continue;
                }
                inSysex = false;   // cut short by another status
            }
            if (b == 0xf0) { inSysex = true; sysex.clear(); sysex.push_back (b); continue; }
            if (b >= 0x80)
            {
                status = b;
                count = 0;
                message[count++] = b;
                need = kf::midi::Message::getMessageLengthFromFirstByte (b);
                if (need == 1) { out.addEvent (message, 1, 0); count = 0; }
                continue;
            }
            if (count == 0)
            {
                if (status == 0 || status >= 0xf0) continue;   // a stray data byte
                message[count++] = status;
                need = kf::midi::Message::getMessageLengthFromFirstByte (status);
            }
            message[count++] = b;
            if (count >= need) { out.addEvent (message, need, 0); count = 0; }
        }
    }

private:
    std::vector<uint8> sysex;
    bool inSysex = false;
    uint8 status = 0, message[3] {};
    int count = 0, need = 0;
};

class Instance;
} // namespace

//==============================================================================
namespace
{
// An Audio Unit as Kalibre's own plug-in (0199 layer 4): held by its DeviceInstance.
class Instance final : public kf::plugins::Plugin
{
public:
    // A parameter: its value kept here, set on the unit at once.
    struct Parameter final : public kf::plugins::PluginParameter
    {
        static kf::audio::ParameterAttributes attributesOf (const String& label, bool automatable)
        {
            kf::audio::ParameterAttributes a;
            a.label = label;
            a.automatable = automatable;
            return a;
        }
        Parameter (Instance& o, UInt32 i, const String& n, float lo, float hi, float def, bool automatable_, bool discrete_, int steps_,
                   bool boolean_, const String& label_, bool hasStrings_)
            : PluginParameter (String (i), 0, n, attributesOf (label_, automatable_)),
              owner (o), id (i), name (n), minValue (lo), maxValue (hi), range (hi - lo), automatable (automatable_), discrete (discrete_),
              steps (steps_), hasStrings (hasStrings_), boolean (boolean_), label (label_), defaultValue (normalise (def))
        {
            if (getNumSteps() <= maxStrings) strings = discreteStrings();
        }

        float getValue() const override { return cached; }
        void syncCached()
        {
            const kf::ScopedLock sl (owner.lock);
            AudioUnitParameterValue v {};
            if (AudioUnitGetParameter (owner.unit, id, kAudioUnitScope_Global, 0, &v) == noErr) cached = normalise (v);
        }
        void fromPlugin (float v)
        {
            cached = v;
            sendValueChangedMessageToListeners (v);
        }
        void setValue (float v) override
        {
            const kf::ScopedLock sl (owner.lock);
            cached = v;
            if (owner.unit == nullptr) return;
            AudioUnitParameter p { owner.unit, id, kAudioUnitScope_Global, 0 };
            AUParameterSet (owner.listener, nullptr, &p, scale (v), 0);
            owner.wake();
        }
        float getDefaultValue() const override { return defaultValue; }
        // The whole name, whatever length is asked for.
        kf::String getName (int) const override { return name; }
        // Its name and unit read again (the unit said they changed).
        void retitle (const String& n, const String& l) { name = n; label = l; setNameAndLabel (n, l); }
        kf::String getText (float v, int most) const override { return text (v, most); }
        String text (float v, int most) const
        {
            if (! strings.empty()) return strings[(size_t) kf::roundToInt (kf::limit (0.0f, 1.0f, v) * (float) ((int) strings.size() - 1))];
            auto scaled = scale (v);
            if (hasStrings && owner.unit != nullptr)
            {
                AudioUnitParameterStringFromValue s { id, &scaled, nullptr };
                UInt32 size = sizeof (s);
                if (AudioUnitGetProperty (owner.unit, kAudioUnitProperty_ParameterStringFromValue, kAudioUnitScope_Global, 0, &s, &size) == noErr
                    && s.outString != nullptr)
                {
                    const auto t = fromCF (s.outString);
                    CFRelease (s.outString);
                    return t.substring (0, most);
                }
            }
            return PluginParameter::getText (scaled, most);
        }
        float getValueForText (const kf::String& words) const override
        {
            const auto& t = words;
            if (! strings.empty())
                if (auto i = std::find (strings.begin(), strings.end(), t); i != strings.end())
                    return (float) (i - strings.begin()) / (float) ((int) strings.size() - 1);
            if (hasStrings && owner.unit != nullptr)
            {
                AudioUnitParameterValueFromString s {};
                s.inParamID = id;
                CFStringRef cf = toCF (t);
                s.inString = cf;
                UInt32 size = sizeof (s);
                const auto err = AudioUnitGetProperty (owner.unit, kAudioUnitProperty_ParameterValueFromString, kAudioUnitScope_Global, 0, &s, &size);
                CFRelease (cf);
                if (err == noErr) return normalise (s.outValue);
            }
            return PluginParameter::getValueForText (words);
        }
        bool isDiscrete() const override { return discrete; }
        bool isBoolean() const override { return boolean; }
        int getNumSteps() const override { return steps; }
        std::vector<kf::String> getAllValueStrings() const override
        {
            std::vector<kf::String> all;
            for (auto& w : ! strings.empty() ? strings : discreteStrings()) all.push_back (w);
            return all;
        }

        float normalise (float v) const noexcept { return (v - minValue) / range; }
        float scale (float v) const noexcept { return minValue + range * v; }

        Instance& owner;
        const UInt32 id;
        String name;
        const float minValue, maxValue, range;
        const bool automatable, discrete;
        const int steps;
        const bool hasStrings, boolean;
        String label;
        const float defaultValue;
        float cached = defaultValue;
        std::vector<String> strings;

    private:
        static constexpr int maxStrings = 10'000;
        std::vector<String> discreteStrings() const
        {
            if (! isDiscrete()) return {};
            std::vector<String> s;
            for (int i = 0; i < getNumSteps(); ++i) s.push_back (text ((float) i / (float) (getNumSteps() - 1), 1024));
            return s;
        }
    };

    // Its own bypass, when it has one (kAudioUnitProperty_BypassEffect).
    struct Bypass final : public kf::plugins::PluginParameter
    {
        static kf::audio::ParameterAttributes attributes() { kf::audio::ParameterAttributes a; a.automatable = true; return a; }
        explicit Bypass (Instance& o) : PluginParameter ({}, 0, "Bypass", attributes()), owner (o), on (fromUnit()) {}
        bool fromUnit() const
        {
            if (! owner.hasBypass) return false;
            UInt32 v = 0, size = sizeof (v);
            return AudioUnitGetProperty (owner.unit, kAudioUnitProperty_BypassEffect, kAudioUnitScope_Global, 0, &v, &size) == noErr
                && size == sizeof (UInt32) && v != 0;
        }
        float getValue() const override { return on ? 1.0f : 0.0f; }
        void setValue (float v) override
        {
            const bool now = v != 0.0f;
            const kf::ScopedLock sl (owner.lock);
            if (now == on) return;
            on = now;
            owner.wake();
            if (! owner.hasBypass) return;
            UInt32 value = now ? 1 : 0;
            AudioUnitSetProperty (owner.unit, kAudioUnitProperty_BypassEffect, kAudioUnitScope_Global, 0, &value, sizeof (value));
            AudioUnitEvent e {};
            e.mEventType = kAudioUnitEvent_PropertyChange;
            e.mArgument.mProperty = { owner.unit, kAudioUnitProperty_BypassEffect, kAudioUnitScope_Global, 0 };
            AUEventListenerNotify (owner.listener, nullptr, &e);
        }
        float getValueForText (const kf::String& words) const override
        {
            // The words as they are (Kalibre translates none).
            const auto& t = words;
            const auto lower = t.toLowerCase();
            for (auto* w : { "on", "yes", "true" }) if (lower == w) return 1.0f;
            for (auto* w : { "off", "no", "false" }) if (lower == w) return 0.0f;
            return t.getIntValue() != 0 ? 1.0f : 0.0f;
        }
        float getDefaultValue() const override { return 0.0f; }
        kf::String getText (float v, int) const override { return v != 0.0f ? "On" : "Off"; }
        bool isDiscrete() const override { return true; }
        bool isBoolean() const override { return true; }
        int getNumSteps() const override { return 2; }
        std::vector<kf::String> getAllValueStrings() const override { return { "Off", "On" }; }
        Instance& owner;
        bool on = false;
    };

    explicit Instance (AudioComponentInstance u)
        : component (AudioComponentInstanceGetComponent (u)), unit (u)
    {
        busesOf (u);
        AudioComponentGetDescription (component, &desc);
        v3 = (desc.componentFlags & kAudioComponentFlag_IsV3AudioUnit) != 0;
        wantsMidi = desc.componentType == kAudioUnitType_MusicDevice || desc.componentType == kAudioUnitType_MusicEffect
                 || desc.componentType == kAudioUnitType_MIDIProcessor;
        midiEffect = desc.componentType == kAudioUnitType_MIDIProcessor;
        AudioComponentDescription ignore;
        fromIdentifier (identifierOf (desc), ignore, name, version, maker);
        layoutsSupported();
        incoming.ensureSize (8192);
    }

    ~Instance() override
    {
        const kf::ScopedLock sl (lock);
        if (unit == nullptr) return;
        if (kf::messages::isThisTheMessageThread()) cleanup();
        else
        {
            kf::WaitableEvent done;
            kf::messages::post ([this, &done] { cleanup(); done.signal(); });
            done.wait();
        }
    }

    bool initialise (double rate, int block)
    {
        makesMidi = canMakeMidi();
        setRateAndBlockSize (rate, block);
        setLatencySamples (0);
        refreshParameterList();
        callbacks();
        listen();
        return true;
    }

    //==========================================================================
    // What it says it takes: its layouts by tag, else its channel counts (AUChannelInfo).
    bool supportsBuses (const std::vector<int>& in, const std::vector<int>& out) const override
    {
        const auto layouts = layoutOf (in, out);
        if (in == inputBuses() && out == outputBuses()) return true;
        for (int dir = 0; dir < 2; ++dir)
        {
            const bool in = dir == 0;
            auto& requested = in ? layouts.inputBuses : layouts.outputBuses;
            auto& opposite = in ? layouts.outputBuses : layouts.inputBuses;
            auto& supported = in ? supportedIn : supportedOut;
            for (int b = 0; b < busCount (in); ++b)
            {
                auto& wanted = requested[(size_t) b];
                const int ob = kf::smallest (busCount (! in) - 1, b);
                const bool hasOpposite = ob >= 0;
                auto other = hasOpposite ? opposite[(size_t) ob] : ChannelSet();
                auto& possible = supported[(size_t) b];
                if (wanted.isDisabled()) return false;
                if (! possible.empty() && std::find (possible.begin(), possible.end(), wanted) == possible.end()) return false;
                size_t i = 0;
                for (; i < channelInfos.size(); ++i)
                {
                    const auto& info = channelInfos[i];
                    const int mine = in ? info.inChannels : info.outChannels;
                    const int theirs = in ? info.outChannels : info.inChannels;
                    if (mine == 0) continue;
                    if (mine > 0 && wanted.size() != mine) continue;
                    if (mine < -2 && wanted.size() > -mine) continue;
                    if (theirs == 0 && hasOpposite) continue;
                    if (theirs > 0 && other.size() != theirs) continue;
                    if (theirs < -2 && other.size() > -theirs) continue;
                    if (mine == -2 && theirs == -2) continue;
                    if (mine == -1 && theirs == -1)
                    {
                        int j = 0;
                        for (; j < busCount (! in); ++j)
                            if (wanted.size() != opposite[(size_t) j].size()) break;
                        if (j < busCount (! in)) continue;
                    }
                    break;
                }
                if (i >= channelInfos.size()) return false;
            }
        }
        return true;
    }

    bool canApplyBuses (const std::vector<int>& in, const std::vector<int>& out) const override
    {
        const auto layouts = layoutOf (in, out);
        bool changed = false;
        if (! syncLayouts (layouts, false, changed)) return false;
        if (! changed) return true;
        const bool ok = AudioUnitInitialize (unit) == noErr && syncLayouts (layouts, true, changed);
        AudioUnitUninitialize (unit);
        if (! ok) syncLayouts (currentLayout(), false, changed);
        return ok;
    }

    kf::plugins::Description describePlugin() const override
    {
        kf::plugins::Description d;
        d.name = name;
        d.descriptiveName = name;
        d.fileOrIdentifier = identifierOf (desc);
        d.uniqueId = d.deprecatedUid = ((int) desc.componentType) ^ ((int) desc.componentSubType) ^ ((int) desc.componentManufacturer);
        d.lastFileModTime = 0;
        d.lastInfoUpdateTime = kf::time::nowMs();
        d.pluginFormatName = "AudioUnit";
        d.category = categoryOf (desc.componentType);
        d.manufacturerName = maker;
        d.version = version;
        d.numInputChannels = totalChannels (true);
        d.numOutputChannels = totalChannels (false);
        d.isInstrument = desc.componentType == kAudioUnitType_MusicDevice;
       #if KALIBRE_HOSTS_ARA
        // Whether it offers ARA: the factory property there, read-only, its size.
        UInt32 size = sizeof (ARA::ARAAudioUnitFactory);
        Boolean writable = FALSE;
        d.hasARAExtension = AudioUnitGetPropertyInfo (unit, ARA::kAudioUnitProperty_ARAFactory, kAudioUnitScope_Global, 0, &size, &writable) == noErr
                         && size == sizeof (ARA::ARAAudioUnitFactory) && ! writable;
       #endif
        return d;
    }

    kf::String getName() const override { return name; }
    Layout layout() const override { return busLayout; }
    double getTailLengthSeconds() const override
    {
        Float64 tail = 0;
        UInt32 size = sizeof (tail);
        if (unit != nullptr) AudioUnitGetProperty (unit, kAudioUnitProperty_TailTime, kAudioUnitScope_Global, 0, &tail, &size);
        return tail;
    }
    bool tailNeverEnds() const override { return ! std::isfinite (getTailLengthSeconds()); }
    bool mayRest() const override { return true; }
    bool acceptsMidi() const override { return wantsMidi; }
    bool producesMidi() const override { return makesMidi; }
    bool isMidiEffect() const override { return midiEffect; }

    //==========================================================================
    void prepareToPlay (double rate, int block) override
    {
        if (unit == nullptr) return;
        releaseResources();
        callbacks();
        outputs.clear();
        for (int dir = 0; dir < 2; ++dir)
        {
            const bool in = dir == 0;
            const AudioUnitScope scope = in ? kAudioUnitScope_Input : kAudioUnitScope_Output;
            for (int i = 0; i < busCount (in); ++i)
            {
                Float64 now = 0;
                UInt32 size = sizeof (now);
                AudioUnitGetProperty (unit, kAudioUnitProperty_SampleRate, scope, (UInt32) i, &now, &size);
                if (! kf::approximatelyEqual (now, rate))
                {
                    if (v3)   // an AUv3 won't take its rate alone
                    {
                        if (auto f = property<AudioStreamBasicDescription> (unit, kAudioUnitProperty_StreamFormat, scope, (UInt32) i))
                        {
                            f->mSampleRate = rate;
                            AudioUnitSetProperty (unit, kAudioUnitProperty_StreamFormat, scope, (UInt32) i, &*f, sizeof (*f));
                        }
                    }
                    else AudioUnitSetProperty (unit, kAudioUnitProperty_SampleRate, scope, (UInt32) i, &rate, sizeof (rate));
                }
                if (in)
                {
                    AURenderCallbackStruct cb { renderInput, this };
                    AudioUnitSetProperty (unit, kAudioUnitProperty_SetRenderCallback, kAudioUnitScope_Input, (UInt32) i, &cb, sizeof (cb));
                }
                else outputs.emplace_back ((size_t) busChannels (false, i));
            }
        }
        UInt32 frames = (UInt32) block;
        AudioUnitSetProperty (unit, kAudioUnitProperty_MaximumFramesPerSlice, kAudioUnitScope_Global, 0, &frames, sizeof (frames));
        setRateAndBlockSize (rate, block);
        stamp = {};
        stamp.mSampleTime = 0;
        stamp.mHostTime = mach_absolute_time();
        stamp.mFlags = kAudioTimeStampSampleTimeValid | kAudioTimeStampHostTimeValid;
        wasPlaying = false;
        resetBuses();
        bool ignore = false;
        if (! syncLayouts (currentLayout(), false, ignore)) return;
        prepared = [&]
        {
            if (AudioUnitInitialize (unit) != noErr) return false;
            if (! haveParameters) refreshParameterList();
            if (! syncLayouts (currentLayout(), true, ignore)) { AudioUnitUninitialize (unit); return false; }
            updateLatency();
            return true;
        }();
        inOrder.read (unit, true);
        outOrder.read (unit, false);
        preparedChannels = kf::largest (totalChannels (true), totalChannels (false));
        preparedSamples = block;
        input.setSize (preparedChannels, preparedSamples);
    }

    void releaseResources() override
    {
        if (prepared)
        {
            resetBuses();
            AudioUnitReset (unit, kAudioUnitScope_Global, 0);
            AudioUnitUninitialize (unit);
            outputs.clear();
            prepared = false;
        }
        const kf::SpinLock::ScopedLockType sl (midiLock);
        incoming.clear();
    }

    void processBlock (kf::audio::Buffer<float>& buffer, kf::midi::Buffer& midi) override { process (buffer, midi, false); }
    // Bypassed: by its own bypass if it has one, else as any processor (by its holder).
    bool processBlockBypassed (kf::audio::Buffer<float>& buffer, kf::midi::Buffer& midi) override
    {
        if (! hasBypass) { lastWasBypassed = false; return false; }
        process (buffer, midi, true);
        return true;
    }
    kf::audio::Parameter* getBypassParameter() const override { return hasBypass ? bypass.get() : nullptr; }

    //==========================================================================
    // Programs: its factory presets.
    int getNumPrograms() const override
    {
        CFArrayRef presets = factoryPresets();
        const int n = presets != nullptr ? (int) CFArrayGetCount (presets) : 0;
        if (presets != nullptr) CFRelease (presets);
        return n;
    }
    int getCurrentProgram() const override
    {
        AUPreset now {};
        UInt32 size = sizeof (now);
        AudioUnitGetProperty (unit, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &now, &size);
        if (now.presetName != nullptr) CFRelease (now.presetName);
        return (int) now.presetNumber;
    }
    void setCurrentProgram (int i) override
    {
        CFArrayRef presets = factoryPresets();
        if (presets != nullptr && i < (int) CFArrayGetCount (presets))
        {
            AUPreset now {};
            now.presetNumber = i;
            if (auto* p = static_cast<const AUPreset*> (CFArrayGetValueAtIndex (presets, i))) now.presetName = p->presetName;
            AudioUnitSetProperty (unit, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &now, sizeof (now));
            allParametersChanged();
        }
        if (presets != nullptr) CFRelease (presets);
    }
    kf::String getProgramName (int i) const override { return programName (i); }
    String programName (int i) const
    {
        if (i == -1)
        {
            AUPreset now {};
            now.presetNumber = -1;
            UInt32 size = sizeof (now);
            AudioUnitGetProperty (unit, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &now, &size);
            String n = now.presetName != nullptr ? fromCF (now.presetName) : String();
            if (now.presetName != nullptr) CFRelease (now.presetName);
            return n;
        }
        String found;
        CFArrayRef presets = factoryPresets();
        if (presets != nullptr)
        {
            for (CFIndex k = 0; k < CFArrayGetCount (presets); ++k)
                if (auto* p = static_cast<const AUPreset*> (CFArrayGetValueAtIndex (presets, k)); p != nullptr && p->presetNumber == i)
                {
                    found = fromCF (p->presetName);
                    break;
                }
            CFRelease (presets);
        }
        return found;
    }

    //==========================================================================
    // The state as songs have always kept it: the unit's ClassInfo, as a binary property list.
    std::vector<std::uint8_t> getState() const override
    {
        std::vector<std::uint8_t> out;
        stateInto (out);
        return out;
    }
    void stateInto (std::vector<std::uint8_t>& out) const
    {
        CFPropertyListRef list = nullptr;
        UInt32 size = sizeof (list);
        if (AudioUnitGetProperty (unit, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &list, &size) != noErr) return;
        CFWriteStreamRef stream = CFWriteStreamCreateWithAllocatedBuffers (kCFAllocatorDefault, kCFAllocatorDefault);
        CFWriteStreamOpen (stream);
        const auto written = CFPropertyListWrite (list, stream, kCFPropertyListBinaryFormat_v1_0, 0, nullptr);
        CFWriteStreamClose (stream);
        auto data = (CFDataRef) CFWriteStreamCopyProperty (stream, kCFStreamPropertyDataWritten);
        out.assign ((size_t) kf::largest ((CFIndex) 0, written), 0);
        if (data != nullptr) { std::memcpy (out.data(), CFDataGetBytePtr (data), kf::smallest (out.size(), (size_t) CFDataGetLength (data))); CFRelease (data); }
        CFRelease (stream);
        if (list != nullptr) CFRelease (list);
    }
    void setState (const std::uint8_t* data, std::size_t size) override
    {
        CFReadStreamRef stream = CFReadStreamCreateWithBytesNoCopy (kCFAllocatorDefault, (const UInt8*) data, (CFIndex) size, kCFAllocatorNull);
        CFReadStreamOpen (stream);
        CFPropertyListFormat format = kCFPropertyListBinaryFormat_v1_0;
        CFPropertyListRef list = CFPropertyListCreateWithStream (kCFAllocatorDefault, stream, 0, kCFPropertyListImmutable, &format, nullptr);
        CFRelease (stream);
        if (list == nullptr) return;
        AudioUnitSetProperty (unit, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &list, sizeof (list));
        allParametersChanged();
        CFRelease (list);
    }

    //==========================================================================
    // Its parameters, in its own groups (clumps), in the order the unit lists them.
    void refreshParameterList()
    {
        byId.clear();
        kf::plugins::ParameterGroup tree;
        if (unit != nullptr)
        {
            UInt32 size = 0;
            haveParameters = AudioUnitGetPropertyInfo (unit, kAudioUnitProperty_ParameterList, kAudioUnitScope_Global, 0, &size, nullptr) == noErr
                          && size > 0;
            if (! haveParameters) return;
            std::vector<UInt32> ids (size / sizeof (int), 0);
            AudioUnitGetProperty (unit, kAudioUnitProperty_ParameterList, kAudioUnitScope_Global, 0, ids.data(), &size);
            std::map<UInt32, kf::plugins::ParameterGroup*> groups;
            for (auto id : ids)
            {
                AudioUnitParameterInfo info {};
                UInt32 isz = sizeof (info);
                if (AudioUnitGetProperty (unit, kAudioUnitProperty_ParameterInfo, kAudioUnitScope_Global, id, &info, &isz) != noErr) continue;
                const bool discrete = info.unit == kAudioUnitParameterUnit_Indexed || info.unit == kAudioUnitParameterUnit_Boolean;
                auto p = std::make_unique<Parameter> (*this, id, nameOf (info), info.minValue, info.maxValue, info.defaultValue,
                                                      (info.flags & kAudioUnitParameterFlag_NonRealTime) == 0, discrete,
                                                      discrete ? (int) (info.maxValue - info.minValue + 1.0f) : kf::audio::Parameter::defaultNumSteps(),
                                                      info.unit == kAudioUnitParameterUnit_Boolean, labelOf (info),
                                                      (info.flags & kAudioUnitParameterFlag_ValuesHaveStrings) != 0);
                byId.emplace (id, p.get());
                if ((info.flags & kAudioUnitParameterFlag_HasClump) != 0)
                {
                    if (auto g = groups.find (info.clumpID); g != groups.end()) g->second->add (std::move (p));
                    else
                    {
                        auto& group = tree.addGroup (String (info.clumpID), clumpName (info.clumpID), {});
                        group.add (std::move (p));
                        groups[info.clumpID] = &group;
                    }
                }
                else tree.add (std::move (p));
                release (info);
            }
        }
        setParameterTree (std::move (tree));
        // As the unit has them now: Apple's say they start at one value and start at another
        // (AUReverb2's mix, UAT 22 December).
        for (auto [id, p] : byId) p->syncCached();
        UInt32 size = 0;
        Boolean writable = false;
        hasBypass = AudioUnitGetPropertyInfo (unit, kAudioUnitProperty_BypassEffect, kAudioUnitScope_Global, 0, &size, &writable) == noErr
                 && size >= sizeof (UInt32) && writable;
        bypass = std::make_unique<Bypass> (*this);
    }

    bool hasWindow() const override { return true; }
    std::unique_ptr<kf::plugins::PluginView> openView() override;
    AudioUnit handle() const { return unit; }
    // Whoever holds it for the graph (its window is that one's editor), set by create.
    DeviceInstance* holder = nullptr;   // the device holding it

    kf::CriticalSection lock;
    AudioUnit unit = nullptr;
    AUEventListenerRef listener = nullptr;
    bool hasBypass = false;
    // Its latency, heard straight from the unit and passed on through Kalibre's own
    // messages (0199, layer 4): AUEventListener's notice of it, when the unit tells it
    // from another thread, waited until the message thread next woke by itself, a
    // second later in a plug-in's helper. Lock-free, so the unit may tell it from its
    // playing thread.
    struct LatencyTold final : kf::AsyncUpdater
    {
        explicit LatencyTold (Instance& i) : owner (i) {}
        void handleAsyncUpdate() override { owner.updateLatency(); }
        Instance& owner;
    } latencyTold { *this };
    static void latencyChanged (void* self, AudioUnit, AudioUnitPropertyID, AudioUnitScope, AudioUnitElement)
    {
        static_cast<Instance*> (self)->latencyTold.triggerAsyncUpdate();
    }

    // ARA (0199, layer 4): the factory property, and the binding property with roles,
    // each checked before it's used.
    const void* araFactory() override
    {
       #if KALIBRE_HOSTS_ARA
        ARA::ARAAudioUnitFactory f { ARA::kARAAudioUnitMagic, nullptr };
        UInt32 size = sizeof (f);
        if (unit != nullptr && AudioUnitGetProperty (unit, ARA::kAudioUnitProperty_ARAFactory, kAudioUnitScope_Global, 0, &f, &size) == noErr
            && size == sizeof (f) && f.inOutMagicNumber == ARA::kARAAudioUnitMagic)
            return f.outFactory;
       #endif
        return nullptr;
    }
    const void* joinAraDocument (const void* documentController, std::uint32_t knownRoles, std::uint32_t assignedRoles) override
    {
       #if KALIBRE_HOSTS_ARA
        const auto dc = (ARA::ARADocumentControllerRef) documentController;
        ARA::ARAAudioUnitPlugInExtensionBinding b { ARA::kARAAudioUnitMagic, dc, nullptr,
                                                    (ARA::ARAPlugInInstanceRoleFlags) knownRoles, (ARA::ARAPlugInInstanceRoleFlags) assignedRoles };
        UInt32 size = sizeof (b);
        if (unit != nullptr && AudioUnitGetProperty (unit, ARA::kAudioUnitProperty_ARAPlugInExtensionBindingWithRoles, kAudioUnitScope_Global, 0, &b, &size) == noErr
            && size == sizeof (b) && b.inOutMagicNumber == ARA::kARAAudioUnitMagic && b.inDocumentControllerRef == dc)
            return b.outPlugInExtension;
       #else
        (void) documentController; (void) knownRoles; (void) assignedRoles;
       #endif
        return nullptr;
    }

private:
    AudioComponentDescription desc {};
    AudioComponent component = nullptr;
    String name, maker, version;
    bool wantsMidi = false, makesMidi = false, wasPlaying = false, prepared = false, v3 = false, midiEffect = false;
    bool haveParameters = false, lastWasBypassed = false;
    std::map<UInt32, Parameter*> byId;
    Layout busLayout;                                   // its buses as it gives them, all on at first
    std::array<std::vector<ChannelSet>, 2> atFirst; // each bus's own layout, as the unit first said
    std::unique_ptr<Bypass> bypass;
    std::vector<std::vector<ChannelSet>> supportedIn, supportedOut;
    std::vector<AUChannelInfo> channelInfos;
    ChannelOrder inOrder, outOrder;
    AudioTimeStamp stamp {};
    kf::audio::Buffer<float> input;
    int inputSamples = 0;
    int preparedChannels = 0, preparedSamples = 0;
    kf::SpinLock midiLock;
    kf::midi::Buffer incoming;
    MidiBytes midiBytes;

    // One output bus's list of channels for the unit to render into.
    struct Outputs
    {
        explicit Outputs (size_t channels)
            : memory (offsetof (AudioBufferList, mBuffers) + sizeof (::AudioBuffer) * kf::largest ((size_t) 1, channels), 0)
        {
            list()->mNumberBuffers = (UInt32) channels;
        }
        AudioBufferList* list() { return reinterpret_cast<AudioBufferList*> (memory.data()); }
        std::vector<char> memory;
    };
    std::vector<Outputs> outputs;

    void cleanup()
    {
        if (listener != nullptr) { AUListenerDispose (listener); listener = nullptr; }
        AudioUnitRemovePropertyListenerWithUserData (unit, kAudioUnitProperty_Latency, latencyChanged, this);
        latencyTold.cancelPendingUpdate();
        if (prepared) releaseResources();
        AudioComponentInstanceDispose (unit);
        unit = nullptr;
    }

    // Its buses: the first each way its main one, all on.
    void busesOf (AudioComponentInstance u)
    {
        busLayout.inputs = busLayout.outputs = 0;
        std::vector<int> on[2];
        for (const bool in : { true, false })
            for (UInt32 i = 0, n = elementCount (u, in ? kAudioUnitScope_Input : kAudioUnitScope_Output); i < n; ++i)
            {
                String busName;
                ChannelSet layout;
                busOf (u, in, i, busName, layout);
                atFirst[in ? 0 : 1].push_back (layout);
                on[in ? 0 : 1].push_back (layout.size());
                if (i == 0)
                {
                    (in ? busLayout.inputs : busLayout.outputs) = layout.size();
                    (in ? busLayout.inputName : busLayout.outputName) = busName;
                }
                else (in ? busLayout.moreInputs : busLayout.moreOutputs).push_back ({ busName, layout.size(), true });
            }
        setBuses (on[0], on[1]);
    }

    int busCount (bool in) const noexcept { return (int) atFirst[in ? 0 : 1].size(); }
    int totalChannels (bool in) const noexcept { int n = 0; for (auto c : in ? inputBuses() : outputBuses()) n += c; return n; }
    // A bus's layout for so many channels: its own, if that many; else the usual one for that many.
    ChannelSet setFor (bool in, int bus, int channels) const
    {
        if (channels <= 0) return ChannelSet::disabled();
        const auto& first = atFirst[in ? 0 : 1];
        if (bus < (int) first.size() && first[(size_t) bus].size() == channels) return first[(size_t) bus];
        return ChannelSet::canonicalChannelSet (channels);
    }
    SetsLayout layoutOf (const std::vector<int>& in, const std::vector<int>& out) const
    {
        SetsLayout l;
        for (int b = 0; b < busCount (true); ++b) l.inputBuses.push_back (setFor (true, b, b < (int) in.size() ? in[(size_t) b] : 0));
        for (int b = 0; b < busCount (false); ++b) l.outputBuses.push_back (setFor (false, b, b < (int) out.size() ? out[(size_t) b] : 0));
        return l;
    }
    SetsLayout currentLayout() const { return layoutOf (inputBuses(), outputBuses()); }

    bool countWritable (bool in) const noexcept
    {
        UInt32 size = 0;
        Boolean writable = false;
        return AudioUnitGetPropertyInfo (unit, kAudioUnitProperty_ElementCount, in ? kAudioUnitScope_Input : kAudioUnitScope_Output, 0, &size,
                                         &writable) == noErr
            && writable != 0 && size == sizeof (UInt32);
    }


    void layoutsSupported()
    {
        supportedIn.clear();
        supportedOut.clear();
        channelInfos.clear();
        for (const bool in : { true, false })
        {
            const AudioUnitScope scope = in ? kAudioUnitScope_Input : kAudioUnitScope_Output;
            for (UInt32 b = 0, n = elementCount (unit, scope); b < n; ++b)
            {
                std::vector<ChannelSet> supported;
                auto addOnce = [&supported] (const ChannelSet& set) { if (std::find (supported.begin(), supported.end(), set) == supported.end()) supported.push_back (set); };
                String ignored;
                ChannelSet current;
                busOf (unit, in, b, ignored, current);
                UInt32 size = 0;
                Boolean writable = false;
                if (AudioUnitGetPropertyInfo (unit, kAudioUnitProperty_SupportedChannelLayoutTags, scope, b, &size, &writable) == noErr && size > 0)
                {
                    std::vector<AudioChannelLayoutTag> tags (size / sizeof (AudioChannelLayoutTag));
                    size = (UInt32) (sizeof (AudioChannelLayoutTag) * tags.size());
                    if (AudioUnitGetProperty (unit, kAudioUnitProperty_SupportedChannelLayoutTags, scope, b, tags.data(), &size) == noErr)
                    {
                        for (auto tag : tags)
                            if (tag != kAudioChannelLayoutTag_UseChannelDescriptions)
                            {
                                AudioChannelLayout l {};
                                l.mChannelLayoutTag = tag;
                                addOnce (coreaudio::fromCoreAudio (l));
                            }
                        if (! supported.empty()) addOnce (current);
                    }
                }
                (in ? supportedIn : supportedOut).push_back (supported);
            }
        }
        UInt32 size = 0;
        Boolean writable = false;
        if (AudioUnitGetPropertyInfo (unit, kAudioUnitProperty_SupportedNumChannels, kAudioUnitScope_Global, 0, &size, &writable) == noErr && size > 0)
        {
            channelInfos.resize (size / sizeof (AUChannelInfo));
            size = (UInt32) (sizeof (AUChannelInfo) * channelInfos.size());
            if (AudioUnitGetProperty (unit, kAudioUnitProperty_SupportedNumChannels, kAudioUnitScope_Global, 0, channelInfos.data(), &size) != noErr)
                channelInfos.clear();
        }
        else channelInfos.push_back ({ -1, -1 });
    }

    // Kalibre's layout given to the unit: its bus count, each bus's channels, and its layout once it's set up.
    bool syncLayouts (const SetsLayout& layouts, bool initialised, bool& changed) const
    {
        changed = false;
        for (const auto scope : { kAudioUnitScope_Input, kAudioUnitScope_Output })
        {
            const bool in = scope == kAudioUnitScope_Input;
            const auto count = (UInt32) busCount (in);
            if (elementCount (unit, scope) != count && countWritable (in))
            {
                changed = true;
                setFails (unit, kAudioUnitProperty_ElementCount, scope, 0, count);
            }
            for (UInt32 b = 0; b < count; ++b)
            {
                const auto& set = layouts.getChannelSet (in, (int) b);
                const auto stream = property<AudioStreamBasicDescription> (unit, kAudioUnitProperty_StreamFormat, scope, b);
                if (! stream) return false;
                if ((int) stream->mChannelsPerFrame != set.size())
                {
                    const auto rate = property<Float64> (unit, kAudioUnitProperty_SampleRate, scope, b);
                    changed = true;
                    AudioStreamBasicDescription f {};
                    f.mSampleRate = rate.value_or (44100.0);
                    f.mFormatID = kAudioFormatLinearPCM;
                    f.mFormatFlags = (int) kAudioFormatFlagsNativeFloatPacked | (int) kAudioFormatFlagIsNonInterleaved | (int) kAudioFormatFlagsNativeEndian;
                    f.mFramesPerPacket = 1;
                    f.mBytesPerPacket = 4;
                    f.mBytesPerFrame = 4;
                    f.mBitsPerChannel = 32;
                    f.mChannelsPerFrame = (UInt32) set.size();
                    if (setFails (unit, kAudioUnitProperty_StreamFormat, scope, b, f)) return false;
                }
                if (initialised && ! set.isDiscreteLayout())
                    if (auto l = propertyData<AudioChannelLayout> (unit, kAudioUnitProperty_AudioChannelLayout, scope, b))
                    {
                        const auto wanted = coreaudio::toCoreAudio (set);
                        const auto actual = coreaudio::toCoreAudio (coreaudio::fromCoreAudio (*reinterpret_cast<const AudioChannelLayout*> (l->data())));
                        if (actual != wanted)
                        {
                            AudioChannelLayout next {};
                            next.mChannelLayoutTag = wanted;
                            if (setFails (unit, kAudioUnitProperty_AudioChannelLayout, scope, b, next)) return false;
                        }
                    }
            }
        }
        return true;
    }

    void resetBuses()
    {
        for (int i = 0; i < busCount (true); ++i) AudioUnitReset (unit, kAudioUnitScope_Input, (UInt32) i);
        for (int i = 0; i < busCount (false); ++i) AudioUnitReset (unit, kAudioUnitScope_Output, (UInt32) i);
    }

    void updateLatency()
    {
        Float64 seconds = 0;
        UInt32 size = sizeof (seconds);
        AudioUnitGetProperty (unit, kAudioUnitProperty_Latency, kAudioUnitScope_Global, 0, &seconds, &size);
        setLatencySamples (kf::roundToInt (seconds * getSampleRate()));
    }

    //==========================================================================
    // A block: Kalibre's input kept for the unit to
    // pull, the unit rendering into Kalibre's buffer in place, its MIDI sent as it comes.
    void process (kf::audio::Buffer<float>& buffer, kf::midi::Buffer& midi, bool bypassed)
    {
        auto* head = getPlayHead();
        const auto position = head != nullptr ? head->getPosition() : std::optional<kf::audio::Position>();
        if (position && position->hostTimeNs)
        {
            stamp.mHostTime = *position->hostTimeNs;
            stamp.mFlags |= kAudioTimeStampHostTimeValid;
        }
        else
        {
            stamp.mHostTime = 0;
            stamp.mFlags &= ~kAudioTimeStampHostTimeValid;
        }
        const auto n = buffer.getNumSamples();
        // Kalibre's input kept for the unit to pull (room made when it was set up).
        for (int c = 0; c < input.getNumChannels(); ++c)
            if (c < buffer.getNumChannels() && n <= input.getNumSamples()) input.copyFrom (c, 0, buffer.getReadPointer (c), n);
            else input.clear (c, 0, input.getNumSamples());
        inputSamples = n;
        if (hasBypass)
        {
            if (bypassed && bypass != nullptr) { if (bypass->getValue() == 0.0f || ! lastWasBypassed) bypass->setValue (1.0f); }
            else if (lastWasBypassed && bypass != nullptr) bypass->setValue (0.0f);
            lastWasBypassed = bypassed;
        }
        if (prepared)
        {
            for (int i = 0; i < busCount (false) && i < (int) outputs.size(); ++i)
            {
                auto& list = *outputs[(size_t) i].list();
                const int channels = busChannels (false, i);
                const int first = busChannel (false, i);
                for (int c = 0; c < channels; ++c)
                {
                    const auto at = outOrder.unitChannel ((size_t) i, (size_t) c);
                    list.mBuffers[at].mNumberChannels = 1;
                    list.mBuffers[at].mDataByteSize = (UInt32) ((size_t) n * sizeof (float));
                    list.mBuffers[at].mData = buffer.getWritePointer (first + c);
                }
            }
            if (wantsMidi)
            {
                for (const auto m : midi)
                {
                    if (m.numBytes <= 3)
                        MusicDeviceMIDIEvent (unit, m.data[0], m.numBytes > 1 ? m.data[1] : 0, m.numBytes > 2 ? m.data[2] : 0, (UInt32) m.samplePosition);
                    else MusicDeviceSysEx (unit, m.data, (UInt32) m.numBytes);
                }
                midi.clear();
            }
            for (int i = 0; i < busCount (false) && i < (int) outputs.size(); ++i)
            {
                AudioUnitRenderActionFlags flags = 0;
                AudioUnitRender (unit, &flags, &stamp, (UInt32) i, (UInt32) n, outputs[(size_t) i].list());
            }
            stamp.mSampleTime += n;
        }
        else
            for (int i = kf::smallest (totalChannels (false), buffer.getNumChannels()); --i >= 0;) buffer.clear (i, 0, n);
        if (makesMidi)
        {
            const kf::SpinLock::ScopedLockType sl (midiLock);
            midi.clear();
            for (const auto m : incoming) midi.addEvent (m.data, m.numBytes, m.samplePosition);
            incoming.clear();
        }
    }

    OSStatus pullInput (UInt32 bus, UInt32 frames, AudioBufferList* io)
    {
        if (input.getNumChannels() <= 0 || inputSamples != (int) frames) return noErr;
        // Its bus's channels in Kalibre's input: the buses' channels one after another.
        const int channels = (int) bus < busCount (true) ? busChannels (true, (int) bus) : 0;
        const int first = (int) bus < busCount (true) ? busChannel (true, (int) bus) : 0;
        for (int c = 0; c < channels; ++c)
        {
            const auto at = (int) inOrder.unitChannel (bus, (size_t) c);
            if (at < channels && first + c < input.getNumChannels()) std::memcpy (io->mBuffers[at].mData, input.getReadPointer (first + c), sizeof (float) * frames);
            else std::memset (io->mBuffers[at].mData, 0, sizeof (float) * frames);
        }
        return noErr;
    }

    OSStatus midiOut (const MIDIPacketList* packets)
    {
        if (packets == nullptr || packets->numPackets == 0) return noErr;
        const kf::SpinLock::ScopedLockType sl (midiLock);
        const MIDIPacket* p = &packets->packet[0];
        for (UInt32 i = 0; i < packets->numPackets; ++i)
        {
            midiBytes.push (p->data, (int) p->length, incoming);
            p = MIDIPacketNext (p);
        }
        return noErr;
    }

    // Where the song is, for the unit's questions: what Kalibre's play head knows, else none.
    std::optional<kf::audio::Position> where() const
    {
        if (auto* h = getPlayHead()) return h->getPosition();
        return {};
    }
    template <class A, class B> static void put (A* p, B v) noexcept { if (p != nullptr) *p = v; }

    static OSStatus renderInput (void* self, AudioUnitRenderActionFlags*, const AudioTimeStamp*, UInt32 bus, UInt32 frames, AudioBufferList* io)
    {
        return static_cast<Instance*> (self)->pullInput (bus, frames, io);
    }
    static OSStatus renderMidi (void* self, const AudioTimeStamp*, UInt32, const MIDIPacketList* packets)
    {
        return static_cast<Instance*> (self)->midiOut (packets);
    }
    static OSStatus beatAndTempo (void* self, Float64* beat, Float64* tempo)
    {
        const auto pos = static_cast<Instance*> (self)->where();
        put (beat, pos && pos->ppq ? *pos->ppq : 0.0);
        put (tempo, pos && pos->bpm ? *pos->bpm : 120.0);
        return noErr;
    }
    static OSStatus musicalTime (void* self, UInt32* toNextBeat, Float32* numerator, UInt32* denominator, Float64* downBeat)
    {
        const auto pos = static_cast<Instance*> (self)->where();
        put (toNextBeat, (UInt32) 0);
        put (downBeat, pos && pos->barStartPpq ? *pos->barStartPpq : 0.0);
        const auto metre = pos && pos->metre ? *pos->metre : kf::audio::Position::Metre {};
        put (numerator, (Float32) metre.numerator);
        put (denominator, (UInt32) metre.denominator);
        return noErr;
    }
    static OSStatus transport (void* self, Boolean* playing, Boolean* changed, Float64* sample, Boolean* cycling, Float64* cycleStart, Float64* cycleEnd)
    {
        auto& me = *static_cast<Instance*> (self);
        const auto pos = me.where();
        const bool now = pos && pos->playing;
        put (playing, now);
        put (changed, std::exchange (me.wasPlaying, now) != now);
        put (sample, (double) (pos && pos->samples ? *pos->samples : 0));
        put (cycling, pos && pos->looping);
        const auto loop = pos && pos->loop ? *pos->loop : kf::audio::Position::Loop {};
        put (cycleStart, loop.ppqStart);
        put (cycleEnd, loop.ppqEnd);
        return noErr;
    }

    bool canMakeMidi()
    {
        UInt32 size = 0;
        Boolean writable = false;
        if (AudioUnitGetPropertyInfo (unit, kAudioUnitProperty_MIDIOutputCallbackInfo, kAudioUnitScope_Global, 0, &size, &writable) != noErr || size == 0)
            return false;
        CFArrayRef names = nullptr;
        if (AudioUnitGetProperty (unit, kAudioUnitProperty_MIDIOutputCallbackInfo, kAudioUnitScope_Global, 0, &names, &size) != noErr || names == nullptr)
            return false;
        const bool any = CFArrayGetCount (names) > 0;
        CFRelease (names);
        return any;
    }

    void callbacks()
    {
        if (unit == nullptr) return;
        if (makesMidi)
        {
            AUMIDIOutputCallbackStruct cb { renderMidi, this };
            makesMidi = AudioUnitSetProperty (unit, kAudioUnitProperty_MIDIOutputCallback, kAudioUnitScope_Global, 0, &cb, sizeof (cb)) == noErr;
        }
        HostCallbackInfo info {};
        info.hostUserData = this;
        info.beatAndTempoProc = beatAndTempo;
        info.musicalTimeLocationProc = musicalTime;
        info.transportStateProc = transport;
        AudioUnitSetProperty (unit, kAudioUnitProperty_HostCallbacks, kAudioUnitScope_Global, 0, &info, sizeof (info));
    }

    // The unit's own changes (its window, its presets), heard on the message thread.
    void listen()
    {
        if (unit == nullptr) return;
        if (listener != nullptr) { AUListenerDispose (listener); listener = nullptr; }
        AudioUnitRemovePropertyListenerWithUserData (unit, kAudioUnitProperty_Latency, latencyChanged, this);
        AudioUnitAddPropertyListener (unit, kAudioUnitProperty_Latency, latencyChanged, this);
        AUEventListenerCreate (heard, this, CFRunLoopGetMain(), kCFRunLoopDefaultMode, 0, 0, &listener);
        for (auto [id, p] : byId)
        {
            AudioUnitEvent e {};
            e.mArgument.mParameter = { unit, id, kAudioUnitScope_Global, 0 };
            for (auto type : { kAudioUnitEvent_ParameterValueChange, kAudioUnitEvent_BeginParameterChangeGesture, kAudioUnitEvent_EndParameterChangeGesture })
            {
                e.mEventType = type;
                AUEventListenerAddEventType (listener, nullptr, &e);
            }
        }
        for (auto id : { kAudioUnitProperty_PresentPreset, kAudioUnitProperty_ParameterList, kAudioUnitProperty_Latency, kAudioUnitProperty_BypassEffect })
        {
            AudioUnitEvent e {};
            e.mEventType = kAudioUnitEvent_PropertyChange;
            e.mArgument.mProperty = { unit, id, kAudioUnitScope_Global, 0 };
            AUEventListenerAddEventType (listener, nullptr, &e);
        }
    }

    static void heard (void* self, void*, const AudioUnitEvent* e, UInt64, AudioUnitParameterValue v)
    {
        if (e != nullptr) static_cast<Instance*> (self)->onEvent (*e, v);
    }
    void onEvent (const AudioUnitEvent& e, AudioUnitParameterValue v)
    {
        if (e.mEventType == kAudioUnitEvent_PropertyChange)
        {
            switch (e.mArgument.mProperty.mPropertyID)
            {
                case kAudioUnitProperty_ParameterList:
                    for (auto [id, p] : byId)
                    {
                        AudioUnitParameterInfo info {};
                        UInt32 size = sizeof (info);
                        if (AudioUnitGetProperty (unit, kAudioUnitProperty_ParameterInfo, kAudioUnitScope_Global, id, &info, &size) != noErr) continue;
                        p->retitle (nameOf (info), labelOf (info));
                        release (info);
                    }
                    tellStateChanged (Changed::parameterNames);
                    break;
                case kAudioUnitProperty_PresentPreset:
                    allParametersChanged();
                    tellStateChanged (Changed::all);
                    break;
                case kAudioUnitProperty_Latency: updateLatency(); break;
                case kAudioUnitProperty_BypassEffect:
                    if (bypass != nullptr) bypass->setValueNotifyingHost (bypass->getValue());
                    break;
                default: break;
            }
            return;
        }
        auto it = byId.find (e.mArgument.mParameter.mParameterID);
        if (it == byId.end()) return;
        auto* p = it->second;
        if (e.mEventType == kAudioUnitEvent_ParameterValueChange) p->fromPlugin (p->normalise (v));
        else if (e.mEventType == kAudioUnitEvent_BeginParameterChangeGesture) p->beginChangeGesture();
        else if (e.mEventType == kAudioUnitEvent_EndParameterChangeGesture) p->endChangeGesture();
    }

    void allParametersChanged()
    {
        for (auto [id, p] : byId) p->syncCached();
        AudioUnitParameter any { unit, kAUParameterListener_AnyParameter, 0, 0 };
        AUParameterListenerNotify (nullptr, nullptr, &any);
    }

    CFArrayRef factoryPresets() const
    {
        CFArrayRef presets = nullptr;
        UInt32 size = sizeof (presets);
        AudioUnitGetProperty (unit, kAudioUnitProperty_FactoryPresets, kAudioUnitScope_Global, 0, &presets, &size);
        return presets;
    }

    String clumpName (UInt32 clump) const
    {
        AudioUnitParameterNameInfo info {};
        info.inID = clump;
        info.inDesiredLength = 256;
        UInt32 size = sizeof (info);
        if (AudioUnitGetProperty (unit, kAudioUnitProperty_ParameterClumpName, kAudioUnitScope_Global, 0, &info, &size) == noErr)
        {
            const auto n = fromCF (info.outName);
            if (info.outName != nullptr) CFRelease (info.outName);
            return n;
        }
        return String (clump);
    }

    static String nameOf (const AudioUnitParameterInfo& i)
    {
        if ((i.flags & kAudioUnitParameterFlag_HasCFNameString) == 0) return String (i.name, strnlen (i.name, sizeof (i.name)));   // to the first nul
        return fromCF (i.cfNameString);
    }
    static String labelOf (const AudioUnitParameterInfo& i)
    {
        if (i.unit == kAudioUnitParameterUnit_CustomUnit) return fromCF (i.unitName);
        if (i.unit == kAudioUnitParameterUnit_Percent) return "%";
        if (i.unit == kAudioUnitParameterUnit_Seconds) return "s";
        if (i.unit == kAudioUnitParameterUnit_Hertz) return "Hz";
        if (i.unit == kAudioUnitParameterUnit_Decibels) return "dB";
        if (i.unit == kAudioUnitParameterUnit_Milliseconds) return "ms";
        return {};
    }
    static void release (AudioUnitParameterInfo& i)
    {
        if ((i.flags & kAudioUnitParameterFlag_CFNameRelease) == 0) return;
        if (i.cfNameString != nullptr) CFRelease (i.cfNameString);
        if (i.unit == kAudioUnitParameterUnit_CustomUnit && i.unitName != nullptr) CFRelease (i.unitName);
    }
};

//==============================================================================
// The AU's own window (0199 layer 4): its NSView (its Cocoa view, or an AUv3's
// view controller's, which may come later; Apple's generic view when it has
// neither) put in the view Kalibre made for it (kf::ui::NativeChild), which
// Kalibre's window puts where it shows it. Its size is the AU's view's, followed
// as it changes; a size it's given is given to the AU's view, which may take it
// or not. Not resizable by hand.
class OwnView final : public kf::plugins::PluginView
{
public:
    OwnView (Instance& p, bool generic) : plugin (p) { makeView (generic); }
    // A plug-in may give one window at a time: this one gone when it's closed, not when the Mac's
    // turn ends, or the next, opened at once in a window of its own, is Apple's plain one (UAT 22 December).
    ~OwnView() override
    {
        @autoreleasepool { letGo(); }
    }
    void letGo()
    {
        if (watching != nil) [[NSNotificationCenter defaultCenter] removeObserver: watching];
        if (shown != nil)
        {
            [shown removeFromSuperview];   // the AU's view let go of while its window is still where it was (0186)
            [shown release];
        }
        alive->store (false);
    }
    bool valid() const { return shown != nil || waiting; }

    int width() const override { return w; }
    int height() const override { return h; }
    bool resizable() const override { return false; }
    // Behind it: an AU's view draws its words for the Mac's light or dark mode, and may leave what's
    // behind them to its window. White in light mode, as JUCE's; the Mac's own dark window in dark
    // mode (AUReverb2's words were white on white, UAT 21 December). Asked each time it's drawn.
    std::uint32_t background() const override
    {
        NSAppearance* a = shown != nil ? [shown effectiveAppearance] : [NSApp effectiveAppearance];
        if (! [[a bestMatchFromAppearancesWithNames: @[NSAppearanceNameAqua, NSAppearanceNameDarkAqua]] isEqualToString: NSAppearanceNameDarkAqua])
            return 0xffffffff;
        __block std::uint32_t argb = 0xff1e1e1e;
        [a performAsCurrentDrawingAppearance: ^{
            if (NSColor* c = [[NSColor windowBackgroundColor] colorUsingColorSpace: [NSColorSpace sRGBColorSpace]])
            {
                const auto part = [] (CGFloat v) { return (std::uint32_t) std::lround (std::min (1.0, std::max (0.0, (double) v)) * 255.0); };
                argb = 0xff000000u | part ([c redComponent]) << 16 | part ([c greenComponent]) << 8 | part ([c blueComponent]);
            }
        }];
        return argb;
    }
    void allowed (int&, int&) override {}
    void resize (int width, int height) override
    {
        if (shown == nil || (width == w && height == h)) return;
        w = width;
        h = height;
        [shown setFrameSize: NSMakeSize (width, height)];
        fit();   // what it took
    }

private:
    Instance& plugin;
    NSView* shown = nil;
    id watching = nil;
    bool waiting = false;
    int w = 100, h = 100;
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);

    void embed (NSView* view)
    {
        waiting = false;
        if (view == nil) return;
        shown = [view retain];
        auto* home = (NSView*) area().handle();
        // Sized by resize() and by itself, never by stretching with what holds it, which is made
        // its size: Apple's own views ask to, and each made the other bigger for ever (UAT 21 December).
        [shown setAutoresizingMask: NSViewNotSizable];
        [shown setFrameOrigin: NSMakePoint (0, 0)];
        [home addSubview: shown];
        fit();
        // Its size followed as the AU changes it.
        [shown setPostsFrameChangedNotifications: YES];
        auto life = alive;
        watching = [[NSNotificationCenter defaultCenter] addObserverForName: NSViewFrameDidChangeNotification object: shown queue: nil
                                                                 usingBlock: ^(NSNotification*) {
                                                                     auto again = life;
                                                                     kf::messages::post ([this, again] { if (again->load()) fit(); });
                                                                 }];
    }
    void fit()
    {
        if (shown == nil) return;
        const auto f = [shown frame];
        const int nw = kf::largest (1, kf::roundToInt (f.size.width)), nh = kf::largest (1, kf::roundToInt (f.size.height));
        if (f.origin.x != 0 || f.origin.y != 0) [shown setFrameOrigin: NSMakePoint (0, 0)];
        if (nw == w && nh == h) return;
        w = nw;
        h = nh;
        if (onResized) onResized (w, h);
    }

    bool makeView (bool generic)
    {
        @autoreleasepool { return makeViewHere (generic); }   // held by its window alone, not the turn it's made in
    }
    bool makeViewHere (bool generic)
    {
        NSView* view = nil;
        auto unit = plugin.handle();
        UInt32 size = 0;
        Boolean writable = false;
        if (AudioUnitGetPropertyInfo (unit, kAudioUnitProperty_CocoaUI, kAudioUnitScope_Global, 0, &size, &writable) == noErr && size != 0)
        {
            std::vector<std::uint64_t> room ((size + 7) / 8, 0);   // zeroed, aligned
            auto* info = reinterpret_cast<AudioUnitCocoaViewInfo*> (room.data());
            if (AudioUnitGetProperty (unit, kAudioUnitProperty_CocoaUI, kAudioUnitScope_Global, 0, info, &size) == noErr)
            {
                NSString* className = (NSString*) info->mCocoaAUViewClass[0];
                CFStringRef path = CFURLCopyPath (info->mCocoaAUViewBundleLocation);
                NSString* unescaped = (NSString*) CFURLCreateStringByReplacingPercentEscapes (nullptr, path, CFSTR (""));
                CFRelease (path);
                NSBundle* bundle = [NSBundle bundleWithPath: [unescaped autorelease]];
                Class viewClass = [bundle classNamed: className];
                if ([viewClass conformsToProtocol: @protocol (AUCocoaUIBase)] && [viewClass instancesRespondToSelector: @selector (interfaceVersion)]
                    && [viewClass instancesRespondToSelector: @selector (uiViewForAudioUnit:withSize:)])
                {
                    id factory = [[[viewClass alloc] init] autorelease];
                    view = [factory uiViewForAudioUnit: unit withSize: NSMakeSize (w, h)];
                }
                for (int i = (int) ((size - sizeof (CFURLRef)) / sizeof (CFStringRef)); --i >= 0;) CFRelease (info->mCocoaAUViewClass[i]);
                CFRelease (info->mCocoaAUViewBundleLocation);
            }
        }
        size = 0;
        writable = false;
        using Block = void (^) (AUViewControllerBase*);
        if (AudioUnitGetPropertyInfo (unit, kAudioUnitProperty_RequestViewController, kAudioUnitScope_Global, 0, &size, &writable) == noErr
            && size == sizeof (Block))
        {
            waiting = true;
            auto life = alive;
            Block cb = ^(AUViewControllerBase* controller) {
                NSView* v = [[controller view] retain];
                kf::messages::post ([this, life, v] {
                    if (life->load()) embed (v);
                    [v release];
                });
            };
            if (AudioUnitSetProperty (unit, kAudioUnitProperty_RequestViewController, kAudioUnitScope_Global, 0, &cb, size) == noErr) return true;
            waiting = false;
        }
        if (generic && view == nil) view = [[[AUGenericView alloc] initWithAudioUnit: unit] autorelease];
        embed (view);
        return view != nil;
    }
};

std::unique_ptr<kf::plugins::PluginView> Instance::openView()
{
    auto v = std::make_unique<OwnView> (*this, false);
    if (! v->valid()) v = std::make_unique<OwnView> (*this, true);   // else Apple's generic view
    return v;
}

// A choice of hosting: 1 Kalibre's, 0 not; -1 none, the default. Nothing sets it now.
std::atomic<int>& choice()
{
    static std::atomic<int> c { -1 };
    return c;
}
} // namespace

//==============================================================================
std::unique_ptr<DeviceInstance> create (const kf::plugins::Description& d, double rate, int block, kf::String& error)
{
    AudioComponentDescription cd {};
    String n, v, m;
    const auto& where = d.fileOrIdentifier;
    if (! fromIdentifier (where, cd, n, v, m) && ! fromFile (where, cd, n, v, m))
    {
        error = d.name + ": Cannot find AudioUnit from description";
        return nullptr;
    }
    AudioComponent c = AudioComponentFindNext (nullptr, &cd);
    if (c == nullptr || AudioComponentGetDescription (c, &cd) != noErr)
    {
        error = d.name + ": Cannot find AudioUnit from description";
        return nullptr;
    }
    AudioComponentInstance unit = nullptr;
    OSStatus err = noErr;
    if ((cd.componentFlags & kAudioComponentFlag_IsV3AudioUnit) != 0)
    {
        // An AUv3, made out of Kalibre's process; its answer may come on another thread.
        auto done = std::make_shared<kf::WaitableEvent>();
        auto result = std::make_shared<std::pair<AudioComponentInstance, OSStatus>> (nullptr, noErr);
        AudioComponentInstantiate (c, kAudioComponentInstantiation_LoadOutOfProcess, ^(AudioComponentInstance u, OSStatus e) {
            *result = { u, e };
            done->signal();
        });
        for (int waited = 0; waited < 30'000 && ! done->wait (10); waited += 10)
            if (kf::messages::isThisTheMessageThread()) CFRunLoopRunInMode (kCFRunLoopDefaultMode, 0.01, true);
        unit = result->first;
        err = result->second;
        if (unit == nullptr && err == noErr) err = -1;
    }
    else err = AudioComponentInstanceNew (c, &unit);
    if (err != noErr || unit == nullptr)
    {
        error = d.name + ": An OS error occurred during initialisation of the plug-in (" + kf::String (std::to_string ((int) err)) + ")";
        return nullptr;
    }
    auto p = std::make_unique<Instance> (unit);
    if (! p->initialise (rate, block))
    {
        error = d.name + ": Unable to initialise the AudioUnit plug-in";
        return nullptr;
    }
    auto* instance = p.get();
    auto held = std::make_unique<DeviceInstance> (std::move (p));
    held->setRateAndBufferSizeDetails (rate, block);
    instance->holder = held.get();
    return held;
}

bool isOwn (DeviceInstance& d) { return kfOf<Instance> (&d) != nullptr; }
bool chosen()
{
    // Kalibre's own: the only hosting since 0199 layer 7, piece 5c, so true unless a choice says otherwise.
    if (const auto c = choice().load(); c >= 0) return c == 1;
    return true;
}
void choose (std::optional<bool> own) { choice() = own.has_value() ? (*own ? 1 : 0) : -1; }

std::vector<kf::String> findIdentifiers (bool withAUv3)
{
    std::vector<kf::String> out;
    for (AudioComponent c = nullptr;;)
    {
        AudioComponentDescription d {};
        c = AudioComponentFindNext (c, &d);
        if (c == nullptr) break;
        if (AudioComponentGetDescription (c, &d) != noErr) continue;
        switch (d.componentType)
        {
            case kAudioUnitType_MusicDevice: case kAudioUnitType_MusicEffect: case kAudioUnitType_Effect:
            case kAudioUnitType_Generator: case kAudioUnitType_Panner: case kAudioUnitType_Mixer: case kAudioUnitType_MIDIProcessor:
                if (withAUv3 || (d.componentFlags & kAudioComponentFlag_IsV3AudioUnit) == 0) out.push_back (identifierOf (d));
                break;
            default: break;
        }
    }
    return out;
}

bool mightBe (const kf::String& id)
{
    AudioComponentDescription d {};
    String n, v, m;
    if (fromIdentifier (id, d, n, v, m)) return AudioComponentFindNext (nullptr, &d) != nullptr;
    const auto f = kf::File::createFileWithoutCheckingPath (id);
    return (f.hasFileExtension (".component") || f.hasFileExtension (".appex")) && f.isDirectory();
}

kf::String nameOf (const kf::String& id)
{
    AudioComponentDescription d {};
    String n, v, m;
    fromIdentifier (id, d, n, v, m);
    return n.isEmpty() ? id : n;
}

std::vector<kf::plugins::Description> describe (const kf::String& id)
{
    if (! mightBe (id)) return {};
    // An AUv3 is made with the message thread free to answer: never from it.
    AudioComponentDescription d {};
    String n, v, m;
    if (kf::messages::isThisTheMessageThread()
        && (fromIdentifier (id, d, n, v, m) || fromFile (id, d, n, v, m)))
        if (AudioComponent c = AudioComponentFindNext (nullptr, &d); c != nullptr && AudioComponentGetDescription (c, &d) == noErr
                                                                        && (d.componentFlags & kAudioComponentFlag_IsV3AudioUnit) != 0)
            return {};
    kf::plugins::Description named;
    named.fileOrIdentifier = id;
    kf::String error;
    auto p = create (named, 44100.0, 512, error);
    if (p == nullptr) return {};
    return { p->getPluginDescription() };
}

bool needsRescanning (const kf::plugins::Description& desc)
{
    AudioComponentDescription d {};
    String n, v, m;
    return ! (fromIdentifier (desc.fileOrIdentifier, d, n, v, m) && v == desc.version);
}

bool stillExists (const kf::plugins::Description& desc)
{
    if (desc.fileOrIdentifier.startsWithIgnoreCase ("AudioUnit:")) return mightBe (desc.fileOrIdentifier);
    return kf::File (desc.fileOrIdentifier).exists();
}

bool registerFile (const kf::File& file, kf::plugins::Description& found, kf::String& error)
{
    NSBundle* bundle = [NSBundle bundleWithPath: [NSString stringWithUTF8String: file.getFullPathName().toRawUTF8()]];
    NSArray* components = bundle != nil ? [bundle objectForInfoDictionaryKey: @"AudioComponents"] : nil;
    if (! [components isKindOfClass: [NSArray class]] || [components count] == 0) { error = "It lists no Audio Units."; return false; }
    NSDictionary* info = [components objectAtIndex: 0];
    NSString* factoryName = [info valueForKey: @"factoryFunction"];
    // Its code, loaded and kept (as a unit's code is once made).
    const auto path = file.getFullPathName();
    CFURLRef url = CFURLCreateFromFileSystemRepresentation (nullptr, (const UInt8*) path.toRawUTF8(), (CFIndex) path.getNumBytesAsUTF8(), true);
    CFBundleRef cf = url != nullptr ? CFBundleCreate (nullptr, url) : nullptr;
    if (url != nullptr) CFRelease (url);
    if (cf == nullptr || ! CFBundleLoadExecutable (cf)) { error = "Its code couldn't be loaded."; return false; }
    auto factory = (AudioComponentFactoryFunction) CFBundleGetFunctionPointerForName (cf, (CFStringRef) factoryName);
    if (factory == nullptr) { error = "It has no factory function."; return false; }
    AudioComponentDescription d {};
    d.componentType = osType (fromNS ([info valueForKey: @"type"]));
    d.componentSubType = osType (fromNS ([info valueForKey: @"subtype"]));
    d.componentManufacturer = osType (fromNS ([info valueForKey: @"manufacturer"]));
    NSString* name = [info valueForKey: @"name"];
    const UInt32 version = (UInt32) [[info valueForKey: @"version"] unsignedIntValue];
    // Once a process: a second registration of the same unit would be a second component.
    if (AudioComponentFindNext (nullptr, &d) == nullptr)
        if (AudioComponentRegister (&d, (CFStringRef) name, version, factory) == nullptr) { error = "It couldn't be registered."; return false; }
    found = {};
    String n, v, m;
    fromIdentifier (identifierOf (d), d, n, v, m);
    found.name = found.descriptiveName = n;
    found.manufacturerName = m;
    found.version = v;
    found.pluginFormatName = "AudioUnit";
    found.fileOrIdentifier = identifierOf (d);
    found.uniqueId = found.deprecatedUid = ((int) d.componentType) ^ ((int) d.componentSubType) ^ ((int) d.componentManufacturer);
    found.category = categoryOf (d.componentType);
    found.isInstrument = d.componentType == kAudioUnitType_MusicDevice;
    return true;
}
} // namespace kal::au
