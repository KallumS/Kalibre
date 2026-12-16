// The test Audio Unit on Apple's own interfaces (stage 6, 0199 layer 7,
// piece 4; docs/framework/test-plugins.md): Kalibre's own copy
// (Tests/Plugin/Own/Au.cpp) held to the one JUCE's plug-in maker made, as a
// host sees them, through AudioToolbox alone. Each is registered in this
// process under a code of its own, so both can be open at once; the listing
// says "subtype" where that code would show.
//
// Everything a host can ask: every property in every scope (its size, whether
// it can be set, its value), every parameter (its details, words for values
// and values for words), the presets, the window's class and size, the
// state; then eight blocks played (sound, sidechain, notes in and out,
// parameters, latency, bypass, presets, what it told the host) and its state
// given to a fresh one.
#include "Check.h"
#include "BuiltFor.h"

#if KF_MAC && defined (KALIBRE_JUCE_MADE_TEST_AU) && defined (KALIBRE_TEST_AU)

#import <AppKit/AppKit.h>
#import <AudioUnit/AUCocoaUIView.h>
#include <AudioToolbox/AudioToolbox.h>
#include <CoreMIDI/CoreMIDI.h>

#include <juce_events/juce_events.h>

#include <algorithm>
#include <alloca.h>
#include <cmath>
#include <cstdio>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace
{
std::string hex (const void* data, size_t n)
{
    std::string s;
    char b[3];
    for (size_t i = 0; i < n; ++i) { std::snprintf (b, sizeof b, "%02X", ((const uint8_t*) data)[i]); s += b; }
    return s;
}

std::string num (double v)
{
    char b[64];
    std::snprintf (b, sizeof b, "%.9g", v);
    return b;
}

std::string str (CFStringRef s)
{
    if (s == nullptr) return "(null)";
    char b[2048];
    if (! CFStringGetCString (s, b, sizeof b, kCFStringEncodingUTF8)) return "(not UTF-8)";
    return b;
}

std::string fourCC (UInt32 v)
{
    std::string s;
    for (int i = 3; i >= 0; --i) s += (char) ((v >> (i * 8)) & 0xff);
    return s;
}

void settle (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

// A property list written out, its dictionaries' keys in order; the code it was registered under as "subtype".
std::string describe (CFTypeRef v, OSType subtype)
{
    if (v == nullptr) return "(null)";
    const auto t = CFGetTypeID (v);
    if (t == CFStringGetTypeID()) return "\"" + str ((CFStringRef) v) + "\"";
    if (t == CFNumberGetTypeID())
    {
        if (CFNumberIsFloatType ((CFNumberRef) v)) { double d = 0; CFNumberGetValue ((CFNumberRef) v, kCFNumberDoubleType, &d); return num (d); }
        long long i = 0;
        CFNumberGetValue ((CFNumberRef) v, kCFNumberLongLongType, &i);
        if ((OSType) i == subtype) return "subtype";
        return std::to_string (i);
    }
    if (t == CFBooleanGetTypeID()) return CFBooleanGetValue ((CFBooleanRef) v) ? "true" : "false";
    if (t == CFDataGetTypeID()) return "<" + hex (CFDataGetBytePtr ((CFDataRef) v), (size_t) CFDataGetLength ((CFDataRef) v)) + ">";
    if (t == CFArrayGetTypeID())
    {
        std::string s = "[";
        for (CFIndex i = 0; i < CFArrayGetCount ((CFArrayRef) v); ++i) s += (i > 0 ? ", " : "") + describe (CFArrayGetValueAtIndex ((CFArrayRef) v, i), subtype);
        return s + "]";
    }
    if (t == CFDictionaryGetTypeID())
    {
        const auto n = CFDictionaryGetCount ((CFDictionaryRef) v);
        std::vector<const void*> keys ((size_t) n), values ((size_t) n);
        CFDictionaryGetKeysAndValues ((CFDictionaryRef) v, keys.data(), values.data());
        std::map<std::string, std::string> sorted;
        for (CFIndex i = 0; i < n; ++i) sorted[describe (keys[(size_t) i], 0)] = describe (values[(size_t) i], subtype);
        std::string s = "{";
        for (auto& [k, x] : sorted) s += " " + k + ": " + x + ";";
        return s + " }";
    }
    return "(a " + str (CFCopyTypeIDDescription (t)) + ")";
}

// ---- each Audio Unit's code, loaded from its bundle and registered here under a code of its own ----

AudioComponent registered (const char* path, OSType subtype)
{
    static std::map<OSType, AudioComponent> done;
    if (auto i = done.find (subtype); i != done.end()) return i->second;
    NSBundle* bundle = [NSBundle bundleWithPath: [NSString stringWithUTF8String: path]];
    NSArray* components = [bundle objectForInfoDictionaryKey: @"AudioComponents"];
    if (! [components isKindOfClass: NSArray.class] || components.count == 0) return nullptr;
    NSDictionary* info = components[0];
    CFURLRef url = CFURLCreateFromFileSystemRepresentation (nullptr, (const UInt8*) path, (CFIndex) std::strlen (path), true);
    CFBundleRef cf = CFBundleCreate (nullptr, url);
    CFRelease (url);
    if (cf == nullptr || ! CFBundleLoadExecutable (cf)) return nullptr;
    auto factory = (AudioComponentFactoryFunction) CFBundleGetFunctionPointerForName (cf, (__bridge CFStringRef) info[@"factoryFunction"]);
    if (factory == nullptr) return nullptr;
    auto code = [] (NSString* s) { const char* c = s.UTF8String; return (OSType) (((UInt32) c[0] << 24) | ((UInt32) c[1] << 16) | ((UInt32) c[2] << 8) | (UInt32) c[3]); };
    AudioComponentDescription d {};
    d.componentType = code (info[@"type"]);
    d.componentSubType = subtype;
    d.componentManufacturer = code (info[@"manufacturer"]);
    auto* made = AudioComponentRegister (&d, (__bridge CFStringRef) info[@"name"], [info[@"version"] unsignedIntValue], factory);
    return done[subtype] = made;
}

constexpr OSType juceCode = 'KTsJ', ownCode = 'KTsO';

struct Opened
{
    AudioUnit au = nullptr;
    OSType subtype;
    std::vector<std::string> said;
    std::mutex saidLock;
    AUEventListenerRef listener = nullptr;

    Opened (const char* path, OSType code) : subtype (code)
    {
        if (auto* c = registered (path, code)) AudioComponentInstanceNew (c, &au);
    }
    ~Opened()
    {
        if (listener != nullptr) AUListenerDispose (listener);
        if (au != nullptr) AudioComponentInstanceDispose (au);
    }

    void say (const std::string& s) { std::lock_guard<std::mutex> g (saidLock); said.push_back (s); }
    std::vector<std::string> heard()
    {
        std::lock_guard<std::mutex> g (saidLock);
        auto s = std::move (said);
        said.clear();
        return s;
    }

    // What it tells a host: its properties changed, and its parameters' events.
    void listen (const std::vector<AudioUnitParameterID>& ids)
    {
        for (AudioUnitPropertyID p : { kAudioUnitProperty_Latency, kAudioUnitProperty_PresentPreset, kAudioUnitProperty_ClassInfo,
                                       kAudioUnitProperty_ParameterList, kAudioUnitProperty_ParameterInfo, kAudioUnitProperty_BypassEffect,
                                       kAudioUnitProperty_TailTime, kAudioUnitProperty_StreamFormat })
            AudioUnitAddPropertyListener (au, p, [] (void* me, AudioUnit, AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el)
            {
                static_cast<Opened*> (me)->say ("property " + std::to_string (id) + " " + std::to_string (scope) + "/" + std::to_string (el));
            }, this);
        AUEventListenerCreate ([] (void* me, void*, const AudioUnitEvent* e, UInt64, AudioUnitParameterValue v)
        {
            static_cast<Opened*> (me)->say ("event " + std::to_string (e->mEventType) + " " + std::to_string (e->mArgument.mParameter.mParameterID) + " " + num (v));
        }, this, CFRunLoopGetMain(), kCFRunLoopDefaultMode, 0, 0, &listener);
        for (auto id : ids)
            for (auto type : { kAudioUnitEvent_ParameterValueChange, kAudioUnitEvent_BeginParameterChangeGesture, kAudioUnitEvent_EndParameterChangeGesture })
            {
                AudioUnitEvent e {};
                e.mEventType = type;
                e.mArgument.mParameter = { au, id, kAudioUnitScope_Global, 0 };
                AUEventListenerAddEventType (listener, this, &e);
            }
    }

    std::vector<AudioUnitParameterID> parameterIds()
    {
        UInt32 size = 0;
        Boolean w = false;
        if (AudioUnitGetPropertyInfo (au, kAudioUnitProperty_ParameterList, kAudioUnitScope_Global, 0, &size, &w) != noErr) return {};
        std::vector<AudioUnitParameterID> ids (size / sizeof (AudioUnitParameterID));
        AudioUnitGetProperty (au, kAudioUnitProperty_ParameterList, kAudioUnitScope_Global, 0, ids.data(), &size);
        return ids;
    }

    std::string classInfo()
    {
        CFPropertyListRef list = nullptr;
        UInt32 size = sizeof list;
        const auto r = AudioUnitGetProperty (au, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &list, &size);
        auto s = std::to_string (r) + " " + describe (list, subtype);
        if (list != nullptr) CFRelease (list);
        return s;
    }
};

// One property's value, as its type says.
std::string valueOf (Opened& p, AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, UInt32 size)
{
    std::vector<uint8_t> data (std::max<UInt32> (size, 16) + 64, 0);
    UInt32 got = size;
    const auto r = AudioUnitGetProperty (p.au, id, scope, el, data.data(), &got);
    std::string s = "get " + std::to_string (r) + " (" + std::to_string (got) + ")";
    if (r != noErr) return s;
    switch (id)
    {
        case kAudioUnitProperty_ClassInfo: case kAudioUnitProperty_ElementName: case kAudioUnitProperty_ContextName:
        case kAudioUnitProperty_NickName:
        {
            auto v = *(CFTypeRef*) data.data();
            s += " " + describe (v, p.subtype);
            if (v != nullptr) CFRelease (v);
            return s;
        }
        case kAudioUnitProperty_MIDIOutputCallbackInfo:
        {
            auto v = *(CFArrayRef*) data.data();
            s += " " + describe (v, p.subtype);
            if (v != nullptr) CFRelease (v);
            return s;
        }
        case kAudioUnitProperty_FactoryPresets:
        {
            auto v = *(CFArrayRef*) data.data();
            if (v != nullptr)
            {
                for (CFIndex i = 0; i < CFArrayGetCount (v); ++i)
                {
                    auto* preset = (const AUPreset*) CFArrayGetValueAtIndex (v, i);
                    s += " " + std::to_string (preset->presetNumber) + ":" + str (preset->presetName);
                }
                CFRelease (v);
            }
            return s;
        }
        case kAudioUnitProperty_PresentPreset:
        {
            auto* preset = (AUPreset*) data.data();
            s += " " + std::to_string (preset->presetNumber) + ":" + str (preset->presetName);
            if (preset->presetName != nullptr) CFRelease (preset->presetName);
            return s;
        }
        case kAudioUnitProperty_CocoaUI:
        {
            auto* info = (AudioUnitCocoaViewInfo*) data.data();
            const auto name = str (info->mCocoaAUViewClass[0]);
            // Named, and where to find it (JUCE's makes its class as it runs, so its location is the host's own bundle; the window lines below find the class).
            s += " a class " + std::to_string (name.size() > 0) + ", a place " + std::to_string (info->mCocoaAUViewBundleLocation != nullptr);
            if (info->mCocoaAUViewClass[0] != nullptr) CFRelease (info->mCocoaAUViewClass[0]);
            if (info->mCocoaAUViewBundleLocation != nullptr) CFRelease (info->mCocoaAUViewBundleLocation);
            return s;
        }
        case kAudioUnitProperty_RenderContextObserver:
        {
            auto block = *(void**) data.data();
            s += block != nullptr ? " a block" : " none";
            if (block != nullptr) CFRelease (block);
            return s;
        }
        case kAudioUnitProperty_Latency: case kAudioUnitProperty_TailTime: case kAudioUnitProperty_SampleRate:
        case kAudioUnitProperty_PresentationLatency:
            return s + " " + num (*(Float64*) data.data());
        case kAudioUnitProperty_HostCallbacks: case kAudioUnitProperty_MIDIOutputCallback:
            return s;   // the host's own pointers
        default:
            return s + " " + hex (data.data(), got);
    }
}

std::vector<std::string> surface (const char* path, OSType code)
{
    std::vector<std::string> out;
    Opened p (path, code);
    if (p.au == nullptr) { out.push_back ("not opened"); return out; }
    AudioComponentDescription d {};
    AudioComponentGetDescription (AudioComponentInstanceGetComponent (p.au), &d);
    CFStringRef name = nullptr;
    AudioComponentCopyName (AudioComponentInstanceGetComponent (p.au), &name);
    out.push_back ("component " + fourCC (d.componentType) + " " + fourCC (d.componentManufacturer) + " " + str (name));
    if (name != nullptr) CFRelease (name);

    // Every property in every scope: on its own, then once more after it's started.
    for (int round = 0; round < 2; ++round)
    {
        if (round == 1) out.push_back ("initialise " + std::to_string (AudioUnitInitialize (p.au)));
        for (AudioUnitPropertyID id = 0; id < 1012; id = id == 70 ? 1000 : id + 1)
        {
            // Those whose data is a question for it (asked below, per parameter).
            if (id == kAudioUnitProperty_ParameterStringFromValue || id == kAudioUnitProperty_ParameterValueFromString
                || id == kAudioUnitProperty_ParameterIDName || id == kAudioUnitProperty_ParameterClumpName
                || id == kAudioUnitProperty_ParameterValueStrings || id == kAudioUnitProperty_ParameterInfo
                || id == kAudioUnitProperty_FrequencyResponse || id == kAudioUnitProperty_ParameterHistoryInfo
                || id == kAudioUnitProperty_RequestViewController || id == kAudioUnitProperty_ClassInfoFromDocument)
                continue;
            for (AudioUnitScope scope = 0; scope < 3; ++scope)
                for (AudioUnitElement el = 0; el < (scope == 0 ? 1u : 3u); ++el)
                {
                    UInt32 size = 0;
                    Boolean writable = false;
                    const auto r = AudioUnitGetPropertyInfo (p.au, id, scope, el, &size, &writable);
                    if (r == kAudioUnitErr_InvalidProperty) continue;
                    std::string line = "property " + std::to_string (id) + " " + std::to_string (scope) + "/" + std::to_string (el)
                                     + ": " + std::to_string (r) + " size " + std::to_string (size) + (writable ? " writable" : "");
                    if (r == noErr) line += " " + valueOf (p, id, scope, el, size);
                    out.push_back (line);
                }
        }
    }

    // Every parameter.
    for (auto id : p.parameterIds())
    {
        AudioUnitParameterInfo info {};
        UInt32 size = sizeof info;
        const auto r = AudioUnitGetProperty (p.au, kAudioUnitProperty_ParameterInfo, kAudioUnitScope_Global, id, &info, &size);
        const auto n = (info.flags & kAudioUnitParameterFlag_HasCFNameString) != 0 ? str (info.cfNameString) : std::string (info.name);
        out.push_back ("parameter " + std::to_string (id) + ": " + std::to_string (r) + " \"" + n + "\" name \"" + info.name + "\" unit " + std::to_string (info.unit)
                       + " " + num (info.minValue) + ".." + num (info.maxValue) + " default " + num (info.defaultValue)
                       + " flags " + std::to_string (info.flags) + " clump " + std::to_string (info.clumpID)
                       + " unitName " + str (info.unitName));
        if ((info.flags & kAudioUnitParameterFlag_CFNameRelease) != 0 && info.cfNameString != nullptr) CFRelease (info.cfNameString);
        Float32 value = 0;
        out.push_back ("  value " + std::to_string (AudioUnitGetParameter (p.au, id, kAudioUnitScope_Global, 0, &value)) + " " + num (value));
        CFArrayRef strings = nullptr;
        size = sizeof strings;
        const auto rs = AudioUnitGetProperty (p.au, kAudioUnitProperty_ParameterValueStrings, kAudioUnitScope_Global, id, &strings, &size);
        out.push_back ("  strings " + std::to_string (rs) + " " + describe (strings, 0));
        if (strings != nullptr) CFRelease (strings);
        for (int length : { 4, 8, 64 })
        {
            AudioUnitParameterIDName idName { id, length, nullptr };
            size = sizeof idName;
            const auto ri = AudioUnitGetProperty (p.au, kAudioUnitProperty_ParameterIDName, kAudioUnitScope_Global, 0, &idName, &size);
            out.push_back ("  id name " + std::to_string (length) + ": " + std::to_string (ri) + " " + str (idName.outName));
            if (idName.outName != nullptr) CFRelease (idName.outName);
        }
        if (info.clumpID != 0)
        {
            AudioUnitParameterNameInfo clump { info.clumpID, kAudioUnitParameterName_Full, nullptr };
            size = sizeof clump;
            const auto rc = AudioUnitGetProperty (p.au, kAudioUnitProperty_ParameterClumpName, kAudioUnitScope_Global, 0, &clump, &size);
            out.push_back ("  clump " + std::to_string (rc) + " " + str (clump.outName));
            if (clump.outName != nullptr) CFRelease (clump.outName);
        }
        for (double f : { 0.0, 0.13, 0.5, 0.501, 0.87, 1.0 })
        {
            const Float32 v = (Float32) (info.minValue + f * (info.maxValue - info.minValue));
            AudioUnitParameterStringFromValue sv { id, &v, nullptr };
            size = sizeof sv;
            const auto r1 = AudioUnitGetProperty (p.au, kAudioUnitProperty_ParameterStringFromValue, kAudioUnitScope_Global, 0, &sv, &size);
            std::string line = "  " + num (v) + " says " + std::to_string (r1) + " \"" + str (sv.outString) + "\"";
            if (sv.outString != nullptr)
            {
                AudioUnitParameterValueFromString vs { id, sv.outString, 0 };
                size = sizeof vs;
                const auto r2 = AudioUnitGetProperty (p.au, kAudioUnitProperty_ParameterValueFromString, kAudioUnitScope_Global, 0, &vs, &size);
                line += ", back " + std::to_string (r2) + " " + num (vs.outValue);
                CFRelease (sv.outString);
            }
            out.push_back (line);
        }
        for (const char* text : { "1", "0.5", "Square", "On", "nonsense" })
        {
            AudioUnitParameterValueFromString vs { id, CFStringCreateWithCString (nullptr, text, kCFStringEncodingUTF8), 0 };
            size = sizeof vs;
            const auto r2 = AudioUnitGetProperty (p.au, kAudioUnitProperty_ParameterValueFromString, kAudioUnitScope_Global, 0, &vs, &size);
            out.push_back ("  \"" + std::string (text) + "\" is " + std::to_string (r2) + " " + num (vs.outValue));
            CFRelease (vs.inString);
        }
    }

    // Its window: the class a host asks for one, and the view it makes.
    {
        AudioUnitCocoaViewInfo info {};
        UInt32 size = sizeof info;
        if (AudioUnitGetProperty (p.au, kAudioUnitProperty_CocoaUI, kAudioUnitScope_Global, 0, &info, &size) == noErr)
        {
            NSBundle* bundle = [NSBundle bundleWithURL: (__bridge NSURL*) info.mCocoaAUViewBundleLocation];
            Class cls = [bundle classNamed: (__bridge NSString*) info.mCocoaAUViewClass[0]];
            out.push_back (std::string ("window class ") + (cls != nil ? "found" : "missing") + ", the AUCocoaUIBase protocol "
                           + ([cls conformsToProtocol: @protocol (AUCocoaUIBase)] ? "yes" : "no"));
            if (cls != nil)
            {
                id<AUCocoaUIBase> factory = [[cls alloc] init];
                out.push_back ("  interface version " + std::to_string ([factory interfaceVersion]));
                NSView* view = [factory uiViewForAudioUnit: p.au withSize: NSMakeSize (0, 0)];
                out.push_back ("  view " + (view != nil ? num (view.frame.size.width) + " x " + num (view.frame.size.height) : std::string ("none")));
                [view removeFromSuperview];
                view = nil;
                factory = nil;
                settle (20);
            }
            CFRelease (info.mCocoaAUViewClass[0]);
            CFRelease (info.mCocoaAUViewBundleLocation);
        }
    }
    out.push_back ("state " + p.classInfo());
    return out;
}

// ---- played ----

struct Host
{
    int64_t sample = 0;
    int rate = 48000;
};

OSStatus pullInput (void* refCon, AudioUnitRenderActionFlags*, const AudioTimeStamp* ts, UInt32 bus, UInt32 frames, AudioBufferList* data)
{
    (void) refCon;
    for (UInt32 c = 0; c < data->mNumberBuffers; ++c)
    {
        auto* f = (float*) data->mBuffers[c].mData;
        const int k = (int) (bus * 2 + c);
        for (UInt32 i = 0; i < frames; ++i)
            f[i] = 0.3f * (float) std::sin (0.01 * (ts->mSampleTime + i) * (1 + k)) * (k >= 2 ? 0.5f : 1.0f);
    }
    return noErr;
}

std::vector<std::string> played (const char* path, OSType code)
{
    std::vector<std::string> out;
    Opened p (path, code);
    if (p.au == nullptr) { out.push_back ("not opened"); return out; }
    constexpr UInt32 block = 256;
    Host host;
    UInt32 frames = block;
    out.push_back ("frames " + std::to_string (AudioUnitSetProperty (p.au, kAudioUnitProperty_MaximumFramesPerSlice, kAudioUnitScope_Global, 0, &frames, sizeof frames)));
    for (AudioUnitScope scope : { kAudioUnitScope_Input, kAudioUnitScope_Output })
        for (AudioUnitElement el : { 0u, 1u })
        {
            AudioStreamBasicDescription f {};
            f.mSampleRate = host.rate;
            f.mFormatID = kAudioFormatLinearPCM;
            f.mFormatFlags = kAudioFormatFlagsNativeFloatPacked | kAudioFormatFlagIsNonInterleaved;
            f.mBytesPerPacket = f.mBytesPerFrame = 4;
            f.mFramesPerPacket = 1;
            f.mChannelsPerFrame = 2;
            f.mBitsPerChannel = 32;
            out.push_back ("format " + std::to_string (scope) + "/" + std::to_string (el) + " "
                           + std::to_string (AudioUnitSetProperty (p.au, kAudioUnitProperty_StreamFormat, scope, el, &f, sizeof f)));
        }
    for (AudioUnitElement el : { 0u, 1u })
    {
        AURenderCallbackStruct cb { pullInput, &host };
        out.push_back ("input " + std::to_string (el) + " " + std::to_string (AudioUnitSetProperty (p.au, kAudioUnitProperty_SetRenderCallback, kAudioUnitScope_Input, el, &cb, sizeof cb)));
    }
    // Its MIDI out, kept.
    std::vector<std::string> midiOut;
    AUMIDIOutputCallbackStruct midi { [] (void* me, const AudioTimeStamp*, UInt32 output, const MIDIPacketList* list) -> OSStatus
    {
        auto* lines = static_cast<std::vector<std::string>*> (me);
        const MIDIPacket* packet = &list->packet[0];
        for (UInt32 i = 0; i < list->numPackets; ++i)
        {
            lines->push_back ("  midi out " + std::to_string (output) + " at " + std::to_string (packet->timeStamp) + " " + hex (packet->data, packet->length));
            packet = MIDIPacketNext (packet);
        }
        return noErr;
    }, &midiOut };
    out.push_back ("midi out " + std::to_string (AudioUnitSetProperty (p.au, kAudioUnitProperty_MIDIOutputCallback, kAudioUnitScope_Global, 0, &midi, sizeof midi)));
    // The host's clock: playing at 120 beats a minute.
    HostCallbackInfo callbacks {};
    callbacks.hostUserData = &host;
    callbacks.beatAndTempoProc = [] (void* me, Float64* beat, Float64* tempo) -> OSStatus
    {
        auto* h = static_cast<Host*> (me);
        if (beat != nullptr) *beat = (double) h->sample / h->rate * 2.0;
        if (tempo != nullptr) *tempo = 120;
        return noErr;
    };
    callbacks.transportStateProc2 = [] (void* me, Boolean* playing, Boolean* recording, Boolean* changed, Float64* at, Boolean* cycling, Float64* start, Float64* end) -> OSStatus
    {
        auto* h = static_cast<Host*> (me);
        if (playing != nullptr) *playing = true;
        if (recording != nullptr) *recording = false;
        if (changed != nullptr) *changed = false;
        if (at != nullptr) *at = (double) h->sample;
        if (cycling != nullptr) *cycling = false;
        if (start != nullptr) *start = 0;
        if (end != nullptr) *end = 0;
        return noErr;
    };
    out.push_back ("callbacks " + std::to_string (AudioUnitSetProperty (p.au, kAudioUnitProperty_HostCallbacks, kAudioUnitScope_Global, 0, &callbacks, sizeof callbacks)));

    const auto ids = p.parameterIds();
    std::map<std::string, AudioUnitParameterID> id;
    for (auto i : ids)
    {
        AudioUnitParameterInfo info {};
        UInt32 size = sizeof info;
        AudioUnitGetProperty (p.au, kAudioUnitProperty_ParameterInfo, kAudioUnitScope_Global, i, &info, &size);
        id[str (info.cfNameString)] = i;
        if ((info.flags & kAudioUnitParameterFlag_CFNameRelease) != 0 && info.cfNameString != nullptr) CFRelease (info.cfNameString);
    }
    p.listen (ids);
    out.push_back ("initialise " + std::to_string (AudioUnitInitialize (p.au)));
    settle (30);
    for (auto& s : p.heard()) out.push_back ("  said " + s);

    std::vector<std::vector<float>> outData (4, std::vector<float> (block));
    for (int k = 0; k < 8; ++k)
    {
        auto note = [&] (bool on, int pitch, int velocity, UInt32 at)
        {
            out.push_back ("  note " + std::to_string (MusicDeviceMIDIEvent (p.au, on ? 0x90 : 0x80, (UInt32) pitch, (UInt32) velocity, at)));
        };
        auto set = [&] (const std::string& name, Float32 v)
        {
            if (auto i = id.find (name); i != id.end())
                out.push_back ("  set " + name + " " + std::to_string (AudioUnitSetParameter (p.au, i->second, kAudioUnitScope_Global, 0, v, 0)));
        };
        if (k == 0) { note (true, 60, 102, 5); note (true, 67, 64, 100); }
        if (k == 1) { set ("Gain", 0.3f); note (true, 127, 64, 10); }
        if (k == 2) { set ("Mode", 1); note (false, 60, 0, 30); note (true, 126, 64, 0); }
        if (k == 3) { set ("Invert", 1); set ("Mode", 2); }
        if (k == 4) { set ("Latency", 1); set ("Invert", 0); set ("Mode", 0); }
        if (k == 6 || k == 7)
        {
            UInt32 bypass = k == 6 ? 1 : 0;
            out.push_back ("  bypass " + std::to_string (AudioUnitSetProperty (p.au, kAudioUnitProperty_BypassEffect, kAudioUnitScope_Global, 0, &bypass, sizeof bypass)));
        }
        if (k == 7)
        {
            AUPreset preset { 1, nullptr };
            out.push_back ("  preset " + std::to_string (AudioUnitSetProperty (p.au, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &preset, sizeof preset)));
        }
        // On a thread of its own, as a host's audio thread: both outputs, the second after the first, at the same time.
        std::string line = "block " + std::to_string (k) + ":";
        std::thread audio ([&]
        {
            AudioTimeStamp ts {};
            ts.mSampleTime = (Float64) host.sample;
            ts.mFlags = kAudioTimeStampSampleTimeValid;
            for (UInt32 bus = 0; bus < 2; ++bus)
            {
                AudioBufferList* list = (AudioBufferList*) alloca (sizeof (AudioBufferList) + sizeof (AudioBuffer));
                list->mNumberBuffers = 2;
                for (UInt32 c = 0; c < 2; ++c)
                {
                    list->mBuffers[c].mNumberChannels = 1;
                    list->mBuffers[c].mDataByteSize = block * sizeof (float);
                    list->mBuffers[c].mData = outData[bus * 2 + c].data();
                }
                AudioUnitRenderActionFlags flags = 0;
                line += " " + std::to_string (AudioUnitRender (p.au, &flags, &ts, bus, block, list)) + " flags " + std::to_string (flags);
            }
        });
        audio.join();
        for (int c = 0; c < 4; ++c)
        {
            uint64_t h = 1469598103934665603ull;
            for (float v : outData[(size_t) c]) { uint32_t bits; std::memcpy (&bits, &v, 4); h = (h ^ bits) * 1099511628211ull; }
            line += " " + num (outData[(size_t) c][0]) + "/" + num (outData[(size_t) c][block - 1]) + "#" + std::to_string (h % 1000000);
        }
        out.push_back (line);
        for (auto& m : midiOut) out.push_back (m);
        midiOut.clear();
        Float64 latency = -1;
        UInt32 size = sizeof latency;
        AudioUnitGetProperty (p.au, kAudioUnitProperty_Latency, kAudioUnitScope_Global, 0, &latency, &size);
        out.push_back ("  latency " + num (latency));
        settle (30);
        // What it told, in order for each kind (a listener's events may come in either order between kinds).
        auto heard = p.heard();
        std::stable_sort (heard.begin(), heard.end());
        for (auto& s : heard) out.push_back ("  said " + s);
        std::string values = "  values";
        for (auto& [name, i] : id)
        {
            Float32 v = 0;
            AudioUnitGetParameter (p.au, i, kAudioUnitScope_Global, 0, &v);
            values += " " + name + "=" + num (v);
        }
        out.push_back (values);
        host.sample += block;
    }
    // Its state after it all, and that state given to a fresh one.
    CFPropertyListRef state = nullptr;
    UInt32 size = sizeof state;
    AudioUnitGetProperty (p.au, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &state, &size);
    out.push_back ("state " + describe (state, code));
    AudioUnitUninitialize (p.au);
    {
        Opened q (path, code);
        q.listen (q.parameterIds());
        out.push_back ("set state " + std::to_string (AudioUnitSetProperty (q.au, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &state, sizeof state)));
        settle (30);
        auto heard = q.heard();
        std::stable_sort (heard.begin(), heard.end());
        for (auto& s : heard) out.push_back ("  said " + s);
        std::string values = "  values";
        for (auto& [name, i] : id)
        {
            Float32 v = 0;
            AudioUnitGetParameter (q.au, i, kAudioUnitScope_Global, 0, &v);
            values += " " + name + "=" + num (v);
        }
        out.push_back (values);
        UInt32 bypass = 9;
        size = sizeof bypass;
        AudioUnitGetProperty (q.au, kAudioUnitProperty_BypassEffect, kAudioUnitScope_Global, 0, &bypass, &size);
        out.push_back ("  bypass " + std::to_string (bypass));
        out.push_back ("state again " + q.classInfo());
    }
    if (state != nullptr) CFRelease (state);
    return out;
}

int compare (const char* what, const std::vector<std::string>& juce, const std::vector<std::string>& own)
{
    int differ = 0;
    if (std::getenv ("KALIBRE_SHOW_SURFACE") != nullptr)
        for (auto& line : juce) std::printf ("    | %s\n", line.c_str());
    for (size_t i = 0; i < std::max (juce.size(), own.size()); ++i)
    {
        const auto a = i < juce.size() ? juce[i] : std::string ("(nothing)");
        const auto b = i < own.size() ? own[i] : std::string ("(nothing)");
        if (a != b && ++differ <= 40) std::printf ("    %s line %d\n      JUCE's: %s\n      own:    %s\n", what, (int) i + 1, a.c_str(), b.c_str());
    }
    std::printf ("    %s: %d lines, %d differ\n", what, (int) juce.size(), differ);
    return differ;
}
} // namespace

TEST ("test plug-ins (0199, layer 7): Kalibre's own test Audio Unit shows a host everything as JUCE's made one does: every property in every scope, its parameters and their words, presets, window and state")
{
    const auto juce = surface (KALIBRE_JUCE_MADE_TEST_AU, juceCode), own = surface (KALIBRE_TEST_AU, ownCode);
    CHECK (juce.size() > 20);
    CHECK_EQ (compare ("surface", juce, own), 0);
}

TEST ("test plug-ins (0199, layer 7): Kalibre's own test Audio Unit plays as JUCE's made one does, sample for sample: sound, sidechain, notes in and out, parameters, latency, bypass, presets and state")
{
    const auto juce = played (KALIBRE_JUCE_MADE_TEST_AU, juceCode), own = played (KALIBRE_TEST_AU, ownCode);
    CHECK (juce.size() > 10);
    CHECK_EQ (compare ("played", juce, own), 0);
}
#endif
