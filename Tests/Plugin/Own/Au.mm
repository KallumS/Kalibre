/*
    Kalibre Test Plugin as an Audio Unit (version 2), on Apple's own Audio Unit
    SDK (ThirdParty/AudioUnitSDK; stage 6, 0199 layer 7, piece 4;
    docs/framework/test-plugins.md): what JUCE's Audio Unit wrapper adds to
    Apple's base classes, for this plug-in, kept: the same properties, its
    parameters (IDs from their names, as JUCE makes them), words, presets,
    state (Apple's, with the plug-in's own bytes under "jucePluginState"),
    buses, MIDI in and out, and the same calls back to the host at the same
    moments (Tests/App/TestOwnTestPluginsAu.mm compares them).
*/
#include "Core.h"
#include "View.h"

#import <AppKit/AppKit.h>
#import <AudioUnit/AUCocoaUIView.h>
#include <AudioToolbox/AudioUnitUtilities.h>
#include <CoreMIDI/CoreMIDI.h>
#include <AudioUnitSDK/MusicDeviceBase.h>

#include <map>
#include <mutex>
#include <set>

#ifndef KT_AU_FACTORY_CLASS
 #define KT_AU_FACTORY_CLASS KalibreTestPluginAUViewFactory
#endif

@interface KT_AU_FACTORY_CLASS : NSObject <AUCocoaUIBase>
@end

namespace kaltest
{
namespace
{
// JUCE's own property: the wrapper itself, for its window's maker.
constexpr AudioUnitPropertyID wrapperPropertyID = 0x1a45ffe9;
constexpr const char* stateKey = "jucePluginState";

thread_local bool inParameterChangedCallback = false;

// What JUCE's AU wrapper lists as each bus's layouts (its CoreAudioLayouts): stereo's four, and a
// second bus may be off as well.
const std::vector<AudioChannelLayoutTag> mainTags { kAudioChannelLayoutTag_Stereo, kAudioChannelLayoutTag_StereoHeadphones,
                                                    kAudioChannelLayoutTag_MatrixStereo, kAudioChannelLayoutTag_Binaural };
bool isStereo (AudioChannelLayoutTag t) { return std::find (mainTags.begin(), mainTags.end(), t) != mainTags.end(); }

struct Holder
{
    TestPlugin plugin;
};

class Unit;
std::mutex unitsLock;
std::set<Unit*> units;

class Unit final : public Holder, public ausdk::MusicDeviceBase
{
public:
    explicit Unit (AudioComponentInstance component) : MusicDeviceBase (component, 2, 2)
    {
        rememberMessageThread();
        channelInfo.push_back ({ 2, 2 });
        addParameters();
        auEvent = {};
        auEvent.mArgument.mParameter.mAudioUnit = GetComponentInstance();
        auEvent.mArgument.mParameter.mScope = kAudioUnitScope_Global;
        auEvent.mArgument.mParameter.mElement = 0;
        midiCallback = {};
        plugin.latencyChanged = [this] { processorChanged (latencyFlag); };
        plugin.askForMenu = [this] { plugin.brightness->setValueNotifyingHost (0.0f); };   // no menu to ask for in an Audio Unit
        CreateElements();
        syncAudioUnitWithProcessor();
        std::lock_guard<std::mutex> g (unitsLock);
        units.insert (this);
    }
    ~Unit() override
    {
        {
            std::lock_guard<std::mutex> g (unitsLock);
            units.erase (this);
        }
        forgetViews();
        clearPresetsArray();
        if (eventListBlock != nil) eventListBlock = nil;
    }

    static bool alive (Unit* u)
    {
        std::lock_guard<std::mutex> g (unitsLock);
        return units.count (u) > 0;
    }

    // ---- started and stopped ----

    OSStatus Initialize() override
    {
        if (auto err = syncProcessorWithAudioUnit(); err != noErr) return err;
        if (auto err = MusicDeviceBase::Initialize(); err != noErr) return err;
        pulledSucceeded.assign (2, false);
        prepareToPlay();
        return noErr;
    }
    void Cleanup() override
    {
        MusicDeviceBase::Cleanup();
        pulledSucceeded.clear();
        scratch.clear();
        midiEvents.clear();
        {
            std::lock_guard<std::mutex> g (midiLock);
            incomingEvents.clear();
        }
        prepared = false;
    }
    OSStatus Reset (AudioUnitScope scope, AudioUnitElement element) override
    {
        if (! prepared) prepareToPlay();
        plugin.reset();
        return MusicDeviceBase::Reset (scope, element);
    }
    void prepareToPlay()
    {
        const auto frames = (int) GetMaxFramesPerSlice() + 32;
        scratch.assign (4, std::vector<float> ((size_t) frames, 0.0f));
        channels.assign (4, nullptr);
        plugin.prepareToPlay (getSampleRate());
        midiEvents.clear();
        midiEvents.reserve (2048);
        {
            std::lock_guard<std::mutex> g (midiLock);
            incomingEvents.clear();
            incomingEvents.reserve (2048);
        }
        prepared = true;
    }

    // ---- buses: two in, two out, each stereo ----

    bool BusCountWritable (AudioUnitScope) override { return false; }
    OSStatus SetBusCount (AudioUnitScope scope, UInt32 count) override
    {
        if (scope != kAudioUnitScope_Input && scope != kAudioUnitScope_Output) return kAudioUnitErr_InvalidScope;
        return count != 2 ? (OSStatus) kAudioUnitErr_PropertyNotWritable : (OSStatus) noErr;
    }
    UInt32 SupportedNumChannels (const AUChannelInfo** out) override
    {
        if (out != nullptr) *out = channelInfo.data();
        return (UInt32) channelInfo.size();
    }
    UInt32 GetAudioChannelLayout (AudioUnitScope scope, AudioUnitElement element, AudioChannelLayout* layout, bool& writable) override
    {
        writable = false;
        if (elementError (scope, element) != noErr) return 0;
        writable = true;
        const size_t size = sizeof (AudioChannelLayout) - sizeof (AudioChannelDescription);
        if (layout != nullptr)
        {
            std::memset (layout, 0, size);
            layout->mChannelLayoutTag = currentLayout (scope == kAudioUnitScope_Input, (int) element);
        }
        return (UInt32) size;
    }
    std::vector<AudioChannelLayoutTag> GetChannelLayoutTags (AudioUnitScope scope, AudioUnitElement element) override
    {
        if (elementError (scope, element) != noErr) return {};
        auto tags = mainTags;
        if (element == 1) tags.push_back (kAudioChannelLayoutTag_DiscreteInOrder | 0);
        std::sort (tags.begin(), tags.end());
        return tags;
    }
    OSStatus SetAudioChannelLayout (AudioUnitScope scope, AudioUnitElement element, const AudioChannelLayout* layout) override
    {
        if (auto err = elementError (scope, element); err != noErr) return err;
        if (layout == nullptr) return kAudioUnitErr_InvalidPropertyValue;
        auto& io = IOElement (scope, element);
        const int now = (int) io.NumberChannels();
        const int asked = layout->mChannelLayoutTag == kAudioChannelLayoutTag_UseChannelDescriptions ? (int) layout->mNumberChannelDescriptions
                        : layout->mChannelLayoutTag == kAudioChannelLayoutTag_UseChannelBitmap ? __builtin_popcount (layout->mChannelBitmap)
                        : (int) AudioChannelLayoutTag_GetNumberOfChannels (layout->mChannelLayoutTag);
        if (now != asked) return kAudioUnitErr_InvalidPropertyValue;
        if (! layoutIsStereo (*layout)) return kAudioUnitErr_FormatNotSupported;
        currentLayout (scope == kAudioUnitScope_Input, (int) element) = kAudioChannelLayoutTag_Stereo;
        return noErr;
    }
    bool StreamFormatWritable (AudioUnitScope scope, AudioUnitElement element) override
    {
        return ! IsInitialized() && elementError (scope, element) == noErr;
    }
    bool ValidFormat (AudioUnitScope scope, AudioUnitElement element, const AudioStreamBasicDescription& format) override
    {
        if (scope == kAudioUnitScope_Global)
            return ValidFormat (kAudioUnitScope_Input, element, format) || ValidFormat (kAudioUnitScope_Output, element, format);
        if (elementError (scope, element) != noErr) return false;
        return format.mChannelsPerFrame == 2;   // each bus stereo, and only stereo
    }
    OSStatus ChangeStreamFormat (AudioUnitScope scope, AudioUnitElement element, const AudioStreamBasicDescription& before,
                                 const AudioStreamBasicDescription& after) override
    {
        if (auto err = elementError (scope, element); err != noErr) return err;
        if (after.mChannelsPerFrame != 2) return kAudioUnitErr_FormatNotSupported;
        const auto err = MusicDeviceBase::ChangeStreamFormat (scope, element, before, after);
        if (err == noErr) currentLayout (scope == kAudioUnitScope_Input, (int) element) = kAudioChannelLayoutTag_Stereo;
        return err;
    }

    // ---- properties ----

    OSStatus GetPropertyInfo (AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement element, UInt32& size, bool& writable) override
    {
        if (scope == kAudioUnitScope_Global)
        {
            switch (id)
            {
                case wrapperPropertyID: writable = false; size = sizeof (Unit*); return noErr;
                case kAudioUnitProperty_OfflineRender: writable = true; size = sizeof (UInt32); return noErr;
                case kMusicDeviceProperty_InstrumentCount: size = sizeof (UInt32); writable = false; return noErr;
                case kAudioUnitProperty_CocoaUI: size = sizeof (AudioUnitCocoaViewInfo); writable = true; return noErr;
                case kAudioUnitProperty_AudioUnitMIDIProtocol: size = sizeof (SInt32); writable = false; return noErr;
                case kAudioUnitProperty_HostMIDIProtocol: size = sizeof (SInt32); writable = true; return noErr;
                case kAudioUnitProperty_RenderContextObserver: size = sizeof (AURenderContextObserver); writable = false; return noErr;
                case kAudioUnitProperty_MIDIOutputCallbackInfo: size = sizeof (CFArrayRef); writable = false; return noErr;
                case kAudioUnitProperty_MIDIOutputCallback: size = sizeof (AUMIDIOutputCallbackStruct); writable = true; return noErr;
                case kAudioUnitProperty_MIDIOutputEventListCallback: size = sizeof (AUMIDIEventListBlock); writable = true; return noErr;
                case kAudioUnitProperty_ParameterStringFromValue: size = sizeof (AudioUnitParameterStringFromValue); writable = false; return noErr;
                case kAudioUnitProperty_ParameterValueFromString: size = sizeof (AudioUnitParameterValueFromString); writable = false; return noErr;
                case kAudioUnitProperty_BypassEffect: size = sizeof (UInt32); writable = true; return noErr;
                case kAudioUnitProperty_SupportsMPE: size = sizeof (UInt32); writable = false; return noErr;
                default: break;
            }
        }
        return MusicDeviceBase::GetPropertyInfo (id, scope, element, size, writable);
    }

    OSStatus GetProperty (AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement element, void* data) override
    {
        if (scope == kAudioUnitScope_Global)
        {
            switch (id)
            {
                case kAudioUnitProperty_ParameterClumpName:
                    if (auto* info = (AudioUnitParameterNameInfo*) data; info != nullptr && info->inID == 1)
                    {
                        info->outName = CFStringCreateWithCString (nullptr, TestPlugin::groupName, kCFStringEncodingUTF8);
                        return noErr;
                    }
                    break;
                case wrapperPropertyID: *static_cast<Unit**> (data) = this; return noErr;
                case kAudioUnitProperty_OfflineRender: *(UInt32*) data = nonRealtime ? 1 : 0; return noErr;
                case kMusicDeviceProperty_InstrumentCount: *(UInt32*) data = 1; return noErr;
                case kAudioUnitProperty_BypassEffect: *(UInt32*) data = isBypassed ? 1 : 0; return noErr;
                case kAudioUnitProperty_SupportsMPE: *(UInt32*) data = 0; return noErr;
                case kAudioUnitProperty_CocoaUI:
                {
                    auto* info = static_cast<AudioUnitCocoaViewInfo*> (data);
                    NSBundle* bundle = [NSBundle bundleForClass: KT_AU_FACTORY_CLASS.class];
                    info->mCocoaAUViewClass[0] = (CFStringRef) CFBridgingRetain (NSStringFromClass (KT_AU_FACTORY_CLASS.class));
                    info->mCocoaAUViewBundleLocation = (CFURLRef) CFBridgingRetain ([NSURL fileURLWithPath: bundle.bundlePath]);
                    return noErr;
                }
                case kAudioUnitProperty_AudioUnitMIDIProtocol: *static_cast<SInt32*> (data) = kMIDIProtocol_1_0; return noErr;
                case kAudioUnitProperty_RenderContextObserver:
                {
                    AURenderContextObserver observer = ^(const AudioUnitRenderContext*) {};   // the plug-in doesn't join workgroups
                    *(void**) data = (__bridge_retained void*) [observer copy];
                    return noErr;
                }
                case kAudioUnitProperty_MIDIOutputCallbackInfo:
                {
                    CFStringRef names[1] = { CFSTR ("MIDI Callback") };
                    *(CFArrayRef*) data = CFArrayCreate (nullptr, (const void**) names, 1, &kCFTypeArrayCallBacks);
                    return noErr;
                }
                case kAudioUnitProperty_ParameterValueFromString:
                    if (auto* pv = (AudioUnitParameterValueFromString*) data)
                        if (auto* p = paramFor (pv->inParamID))
                        {
                            pv->outValue = p->getValueForText (toUtf8 (pv->inString)) * maximumOf (*p);
                            return noErr;
                        }
                    break;
                case kAudioUnitProperty_ParameterStringFromValue:
                    if (auto* pv = (AudioUnitParameterStringFromValue*) data)
                        if (auto* p = paramFor (pv->inParamID))
                        {
                            const float v = (float) *pv->inValue;
                            pv->outString = CFStringCreateWithCString (nullptr, p->getText (v / maximumOf (*p), 0).c_str(), kCFStringEncodingUTF8);
                            return noErr;
                        }
                    break;
                default: break;
            }
        }
        return MusicDeviceBase::GetProperty (id, scope, element, data);
    }

    OSStatus SetProperty (AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement element, const void* data, UInt32 size) override
    {
        if (scope == kAudioUnitScope_Global)
        {
            switch (id)
            {
                case kAudioUnitProperty_MIDIOutputCallback:
                    if (size < sizeof (AUMIDIOutputCallbackStruct)) return kAudioUnitErr_InvalidPropertyValue;
                    if (auto* cb = (const AUMIDIOutputCallbackStruct*) data) midiCallback = *cb;
                    return noErr;
                case kAudioUnitProperty_MIDIOutputEventListCallback:
                    if (size != sizeof (AUMIDIEventListBlock)) return kAudioUnitErr_InvalidPropertyValue;
                    eventListBlock = [*static_cast<const AUMIDIEventListBlock __unsafe_unretained*> (data) copy];
                    return noErr;
                case kAudioUnitProperty_HostMIDIProtocol:
                    if (size != sizeof (SInt32)) return kAudioUnitErr_InvalidPropertyValue;
                    return noErr;
                case kAudioUnitProperty_BypassEffect:
                {
                    if (size < sizeof (UInt32)) return kAudioUnitErr_InvalidPropertyValue;
                    const bool bypass = *((const UInt32*) data) != 0;
                    const bool was = isBypassed;
                    if (bypass != was)
                    {
                        isBypassed = bypass;
                        if (! was && IsInitialized()) Reset (0, 0);
                    }
                    return noErr;
                }
                case kAudioUnitProperty_OfflineRender:
                {
                    const bool offline = *reinterpret_cast<const UInt32*> (data) != 0;
                    if (offline != nonRealtime)
                    {
                        nonRealtime = offline;
                        if (prepared) plugin.prepareToPlay (getSampleRate());
                    }
                    return noErr;
                }
                case kAudioUnitProperty_AUHostIdentifier:
                    if (size < sizeof (AUHostVersionIdentifier)) return kAudioUnitErr_InvalidPropertyValue;
                    return noErr;
                default: break;
            }
        }
        return MusicDeviceBase::SetProperty (id, scope, element, data, size);
    }

    // ---- state: Apple's, with the plug-in's own bytes ----

    OSStatus SaveState (CFPropertyListRef* out) override
    {
        if (auto err = MusicDeviceBase::SaveState (out); err != noErr) return err;
        auto dict = (CFMutableDictionaryRef) *out;
        const auto bytes = plugin.getState();
        if (! bytes.empty())
        {
            CFDataRef ours = CFDataCreate (kCFAllocatorDefault, (const UInt8*) bytes.data(), (CFIndex) bytes.size());
            CFStringRef key = CFStringCreateWithCString (kCFAllocatorDefault, stateKey, kCFStringEncodingUTF8);
            CFDictionarySetValue (dict, key, ours);
            CFRelease (key);
            CFRelease (ours);
        }
        return noErr;
    }

    OSStatus RestoreState (CFPropertyListRef in) override
    {
        const bool was = restoringState;
        restoringState = true;
        struct Back { bool& flag; bool to; ~Back() { flag = to; } } back { restoringState, was };
        {
            CFMutableDictionaryRef copy = CFDictionaryCreateMutableCopy (nullptr, 0, (CFDictionaryRef) in);
            CFDictionaryRemoveValue (copy, CFSTR (kAUPresetDataKey));
            auto* version = static_cast<CFNumberRef> (CFDictionaryGetValue (copy, CFSTR (kAUPresetVersionKey)));
            if (version != nullptr && CFGetTypeID (version) == CFNumberGetTypeID())
            {
                SInt32 value = 0;
                CFNumberGetValue (version, kCFNumberSInt32Type, &value);
                if (value == 1)
                {
                    const SInt32 zero = 0;
                    CFNumberRef v0 = CFNumberCreate (nullptr, kCFNumberSInt32Type, &zero);
                    CFDictionarySetValue (copy, CFSTR (kAUPresetVersionKey), v0);
                    CFRelease (v0);
                }
            }
            const auto err = MusicDeviceBase::RestoreState (copy);
            CFRelease (copy);
            if (err != noErr) return err;
        }
        CFDataRef data = nullptr;
        CFStringRef key = CFStringCreateWithCString (kCFAllocatorDefault, stateKey, kCFStringEncodingUTF8);
        const bool present = CFDictionaryGetValueIfPresent ((CFDictionaryRef) in, key, (const void**) &data);
        CFRelease (key);
        if (present && data != nullptr && CFDataGetLength (data) > 0)
            plugin.setState (CFDataGetBytePtr (data), (size_t) CFDataGetLength (data));
        return noErr;
    }

    // ---- parameters ----

    OSStatus GetParameterList (AudioUnitScope scope, AudioUnitParameterID* list, UInt32& count) override
    {
        if (scope != kAudioUnitScope_Global) return MusicDeviceBase::GetParameterList (scope, list, count);
        count = (UInt32) params.size();
        if (list == nullptr) return noErr;
        auto sorted = ids;
        std::sort (sorted.begin(), sorted.end());
        std::copy (sorted.begin(), sorted.end(), list);
        return noErr;
    }

    OSStatus GetParameterInfo (AudioUnitScope scope, AudioUnitParameterID id, AudioUnitParameterInfo& info) override
    {
        if (scope == kAudioUnitScope_Global)
            if (auto* p = paramFor (id))
            {
                info.unit = kAudioUnitParameterUnit_Generic;
                info.flags = (UInt32) (kAudioUnitParameterFlag_IsWritable | kAudioUnitParameterFlag_IsReadable | kAudioUnitParameterFlag_HasCFNameString
                                       | kAudioUnitParameterFlag_ValuesHaveStrings | kAudioUnitParameterFlag_IsHighResolution);
                const auto name = p->getName (1024);
                if (name.empty()) info.flags |= kAudioUnitParameterFlag_NonRealTime;
                const bool discrete = p->isDiscrete();
                if (! discrete) info.flags |= kAudioUnitParameterFlag_CanRamp;
                if (p->group == 1)
                {
                    info.flags |= kAudioUnitParameterFlag_HasClump;
                    info.clumpID = 1;
                }
                if (discrete) info.unit = p->kind == Param::Kind::boolean ? kAudioUnitParameterUnit_Boolean : kAudioUnitParameterUnit_Indexed;
                FillInParameterName (info, CFStringCreateWithCString (nullptr, name.c_str(), kCFStringEncodingUTF8), true);
                info.minValue = 0.0f;
                info.maxValue = maximumOf (*p);
                info.defaultValue = p->getDefaultValue() * maximumOf (*p);
                return noErr;
            }
        return kAudioUnitErr_InvalidParameter;
    }

    OSStatus GetParameterValueStrings (AudioUnitScope scope, AudioUnitParameterID id, CFArrayRef* out) override
    {
        if (out == nullptr) return noErr;
        if (scope == kAudioUnitScope_Global)
            if (auto* p = paramFor (id); p != nullptr && p->isDiscrete())
            {
                auto& strings = valueStrings[(size_t) p->index];
                *out = CFArrayCreate (nullptr, (const void**) strings.data(), (CFIndex) strings.size(), nullptr);
                return noErr;
            }
        return kAudioUnitErr_InvalidParameter;
    }

    OSStatus GetParameter (AudioUnitParameterID id, AudioUnitScope scope, AudioUnitElement element, Float32& value) override
    {
        if (scope == kAudioUnitScope_Global)
            if (auto* p = paramFor (id))
            {
                value = p->getValue() * maximumOf (*p);
                return noErr;
            }
        return MusicDeviceBase::GetParameter (id, scope, element, value);
    }

    OSStatus SetParameter (AudioUnitParameterID id, AudioUnitScope scope, AudioUnitElement element, Float32 value, UInt32 offset) override
    {
        if (scope == kAudioUnitScope_Global)
            if (auto* p = paramFor (id))
            {
                const auto v = value / maximumOf (*p);
                if (! approximatelyEqual (v, p->getValue()))
                {
                    inParameterChangedCallback = true;
                    p->setValueNotifyingHost (v);
                }
                return noErr;
            }
        return MusicDeviceBase::SetParameter (id, scope, element, value, offset);
    }

    bool CanScheduleParameters() const override { return false; }
    bool SupportsTail() override { return true; }
    Float64 GetTailTime() override { return 0; }
    Float64 GetLatency() override
    {
        const double rate = getSampleRate();
        return rate > 0 ? plugin.reportedLatency() / rate : 0;
    }

    // ---- presets: the plug-in's programs ----

    OSStatus GetPresets (CFArrayRef* out) const override
    {
        if (out != nullptr)
        {
            const int n = plugin.getNumPrograms();
            clearPresetsArray();
            presets.assign ((size_t) n, AUPreset {});
            CFMutableArrayRef list = CFArrayCreateMutable (nullptr, n, nullptr);
            for (int i = 0; i < n; ++i)
            {
                auto name = plugin.getProgramName (i);
                if (name.empty()) name = "Untitled";
                auto& p = presets[(size_t) i];
                p.presetNumber = i;
                p.presetName = CFStringCreateWithCString (nullptr, name.c_str(), kCFStringEncodingUTF8);
                CFArrayAppendValue (list, &p);
            }
            *out = (CFArrayRef) list;
        }
        return noErr;
    }

    OSStatus NewFactoryPresetSet (const AUPreset& preset) override
    {
        const int n = plugin.getNumPrograms();
        const SInt32 chosen = (int) preset.presetNumber;
        if (chosen >= n) return kAudioUnitErr_InvalidProperty;
        AUPreset now;
        now.presetNumber = chosen;
        now.presetName = CFStringCreateWithCString (nullptr, plugin.getProgramName (chosen).c_str(), kCFStringEncodingUTF8);
        plugin.setCurrentProgram (chosen);
        SetAFactoryPresetAsCurrent (now);
        return noErr;
    }

    // ---- MIDI in ----

    OSStatus StartNote (MusicDeviceInstrumentID, MusicDeviceGroupID, NoteInstanceID*, UInt32, const MusicDeviceNoteParams&) override { return noErr; }
    OSStatus StopNote (MusicDeviceGroupID, NoteInstanceID, UInt32) override { return noErr; }

    OSStatus HandleMIDIEvent (UInt8 status, UInt8 channel, UInt8 d1, UInt8 d2, UInt32 startFrame) override
    {
        MidiEvent e;
        e.position = (int) startFrame;
        e.bytes[0] = (uint8_t) (status | channel);
        e.bytes[1] = d1;
        e.bytes[2] = d2;
        std::lock_guard<std::mutex> g (midiLock);
        addMidi (incomingEvents, e);
        return noErr;
    }
    OSStatus HandleSysEx (const UInt8*, UInt32) override { return noErr; }   // the plug-in takes no system exclusive

    OSStatus MIDIEventList (UInt32 offset, const struct MIDIEventList* list) override
    {
        std::lock_guard<std::mutex> g (midiLock);
        auto* packet = &list->packet[0];
        for (uint32_t i = 0; i < list->numPackets; ++i)
        {
            for (UInt32 w = 0; w < packet->wordCount;)
            {
                const uint32_t word = packet->words[w];
                const int type = (int) (word >> 28);
                const int words = type <= 2 ? 1 : type <= 4 ? 2 : type == 5 ? 4 : type <= 0xa ? 2 : type <= 0xc ? 3 : 4;   // UMP's sizes
                MidiEvent e;
                e.position = (int) (packet->timeStamp + offset);
                if (type == 2)   // MIDI 1.0 channel voice
                {
                    e.bytes[0] = (uint8_t) (word >> 16);
                    e.bytes[1] = (uint8_t) ((word >> 8) & 0x7f);
                    e.bytes[2] = (uint8_t) (word & 0x7f);
                    addMidi (incomingEvents, e);
                }
                else if (type == 4 && w + 1 < packet->wordCount)   // MIDI 2.0 channel voice, as JUCE's dispatcher turns it into MIDI 1.0
                {
                    const uint32_t second = packet->words[w + 1];
                    const uint8_t status = (uint8_t) ((word >> 16) & 0xf0), ch = (uint8_t) ((word >> 16) & 0x0f), index = (uint8_t) ((word >> 8) & 0x7f);
                    e.bytes[0] = (uint8_t) (status | ch);
                    e.bytes[1] = index;
                    bool keep = true;
                    switch (status)
                    {
                        case 0x80: case 0x90: e.bytes[2] = (uint8_t) (second >> 25); if (status == 0x90 && e.bytes[2] == 0) e.bytes[2] = 1; break;
                        case 0xa0: case 0xb0: e.bytes[2] = (uint8_t) (second >> 25); break;
                        case 0xd0: e.bytes[1] = (uint8_t) (second >> 25); e.bytes[2] = 0; break;
                        case 0xe0: { const uint32_t v = second >> 18; e.bytes[1] = (uint8_t) (v & 0x7f); e.bytes[2] = (uint8_t) (v >> 7); break; }
                        case 0xc0: e.bytes[1] = (uint8_t) ((second >> 24) & 0x7f); e.bytes[2] = 0; break;
                        default: keep = false; break;
                    }
                    if (keep) addMidi (incomingEvents, e);
                }
                w += (UInt32) words;
            }
            packet = MIDIEventPacketNext (packet);
        }
        return noErr;
    }

    // ---- playing ----

    OSStatus Render (AudioUnitRenderActionFlags& flags, const AudioTimeStamp& timeStamp, UInt32 frames) override
    {
        lastTimeStamp = timeStamp;
        pullInputAudio (flags, timeStamp, frames);
        prepareOutputBuffers (frames);
        std::fill (channels.begin(), channels.end(), nullptr);
        flags &= ~kAudioUnitRenderAction_OutputIsSilence;

        // The outputs' own buffers, in order (one already used, or none, gets one of the wrapper's).
        int at = 0;
        for (UInt32 bus = 0; bus < 2; ++bus)
        {
            auto& list = Output (bus).GetBufferList();
            const bool interleaved = list.mNumberBuffers == 1 && list.mBuffers[0].mNumberChannels > 1;
            const int n = (int) (interleaved ? list.mBuffers[0].mNumberChannels : list.mNumberBuffers);
            for (int c = 0; c < n && at < 4; ++c) setBuffer (at++, interleaved ? nullptr : static_cast<float*> (list.mBuffers[c].mData));
        }
        // Then the inputs copied in (or silence, where one couldn't be pulled).
        for (UInt32 bus = 0; bus < 2; ++bus)
        {
            if (pulledSucceeded[bus]) copyIn ((int) bus, Input (bus).GetBufferList());
            else for (int c = 0; c < 2; ++c) std::memset (channels[(size_t) (bus * 2 + (UInt32) c)], 0, frames * sizeof (float));
        }
        {
            std::lock_guard<std::mutex> g (midiLock);
            midiEvents.clear();
            std::swap (incomingEvents, midiEvents);
        }
        // The host's clock, as JUCE's play head reads it.
        std::optional<double> ppq;
        Float64 beat = 0, tempo = 0;
        if (CallHostBeatAndTempo (&beat, &tempo) == noErr) ppq = beat;
        if (isBypassed) plugin.processBlockBypassed (channels.data(), 4, (int) frames, 2);
        else plugin.processBlock (channels.data(), 4, (int) frames, 2, 2, 2, 2, ppq, midiEvents);
        for (UInt32 bus = 0; bus < 2; ++bus) copyOut ((int) bus, Output (bus).GetBufferList(), frames);
        pushMidiOutput();
        midiEvents.clear();
        return noErr;
    }

    // ---- told by the plug-in ----

    void parameterChanged (int index)
    {
        if (inParameterChangedCallback)
        {
            inParameterChangedCallback = false;
            return;
        }
        sendAUEvent (kAudioUnitEvent_ParameterValueChange, index);
    }

    // Views made for it, let go of when it goes.
    std::vector<NSView*> views;
    void forgetViews()
    {
        for (NSView* v : views) forgetTestPluginView (v);
        views.clear();
    }

private:
    std::vector<AUChannelInfo> channelInfo;
    std::vector<Param*> params;
    std::vector<AudioUnitParameterID> ids;
    std::map<AudioUnitParameterID, Param*> byId;
    std::vector<std::vector<CFStringRef>> valueStrings;
    AudioUnitEvent auEvent;
    AUMIDIOutputCallbackStruct midiCallback;
    AUMIDIEventListBlock eventListBlock = nil;
    AudioTimeStamp lastTimeStamp {};
    AudioChannelLayoutTag current[2][2] = { { kAudioChannelLayoutTag_Stereo, kAudioChannelLayoutTag_Stereo }, { kAudioChannelLayoutTag_Stereo, kAudioChannelLayoutTag_Stereo } };
    std::vector<bool> pulledSucceeded;
    std::vector<std::vector<float>> scratch;
    std::vector<float*> channels;
    std::mutex midiLock;
    std::vector<MidiEvent> midiEvents, incomingEvents;
    mutable std::vector<AUPreset> presets;
    bool prepared = false, isBypassed = false, restoringState = false, nonRealtime = false;
    std::atomic<int> callbackFlags { 0 };
    static constexpr int latencyFlag = 1;
    static constexpr UInt32 packetListBytes = 65536;
    std::vector<uint8_t> packetList = std::vector<uint8_t> (packetListBytes);

    double getSampleRate() { return Output (0).GetStreamFormat().mSampleRate; }

    static std::string toUtf8 (CFStringRef s)
    {
        if (s == nullptr) return {};
        const auto n = CFStringGetMaximumSizeForEncoding (CFStringGetLength (s), kCFStringEncodingUTF8) + 1;
        std::string out ((size_t) n, '\0');
        if (! CFStringGetCString (s, out.data(), n, kCFStringEncodingUTF8)) return {};
        out.resize (std::strlen (out.c_str()));
        return out;
    }

    static float maximumOf (const Param& p) { return p.isDiscrete() ? (float) (p.getNumSteps() - 1) : 1.0f; }
    Param* paramFor (AudioUnitParameterID id) const { auto i = byId.find (id); return i != byId.end() ? i->second : nullptr; }

    void addParameters()
    {
        for (auto& p : plugin.params)
        {
            // Its name's hash, the top bit cleared (JUCE's JUCE_USE_STUDIO_ONE_COMPATIBLE_PARAMETERS, on by default).
            const auto id = (AudioUnitParameterID) hashCode (p->id) & 0x7fffffffu;
            params.push_back (p.get());
            ids.push_back (id);
            byId[id] = p.get();
            Globals()->SetParameter (id, p->getValue());
            const int index = p->index;
            p->changed = [this, index] (Param&, float) { parameterChanged (index); };
        }
        for (auto* p : params)
        {
            std::vector<CFStringRef> strings;
            if (p->isDiscrete())
                for (int i = 0; i < p->getNumSteps(); ++i)
                    strings.push_back (CFStringCreateWithCString (nullptr, p->getText ((float) i / maximumOf (*p), 256).c_str(), kCFStringEncodingUTF8));
            valueStrings.push_back (strings);
        }
    }

    void sendAUEvent (AudioUnitEventType type, int index)
    {
        if (restoringState) return;
        auEvent.mEventType = type;
        auEvent.mArgument.mParameter.mParameterID = ids[(size_t) index];
        AUEventListenerNotify (nullptr, nullptr, &auEvent);
    }

    // JUCE's AudioProcessorChangedUpdater: told on the message thread, at once there or a moment later.
    void processorChanged (int flags)
    {
        callbackFlags.fetch_or (flags);
        if (onMessageThread()) handleChanged();
        else later ([this] { if (alive (this)) handleChanged(); });
    }
    void handleChanged()
    {
        const auto flags = callbackFlags.exchange (0);
        if ((flags & latencyFlag) != 0) PropertyChanged (kAudioUnitProperty_Latency, kAudioUnitScope_Global, 0);
        PropertyChanged (kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0);
    }

    void clearPresetsArray() const
    {
        for (auto& p : presets) CFRelease (p.presetName);
        presets.clear();
    }

    static void addMidi (std::vector<MidiEvent>& list, const MidiEvent& e)
    {
        auto it = std::upper_bound (list.begin(), list.end(), e.position, [] (int at, const MidiEvent& m) { return at < m.position; });
        list.insert (it, e);
    }

    OSStatus elementError (AudioUnitScope scope, AudioUnitElement element) const
    {
        if (scope != kAudioUnitScope_Input && scope != kAudioUnitScope_Output) return kAudioUnitErr_InvalidScope;
        return element < 2 ? (OSStatus) noErr : (OSStatus) kAudioUnitErr_InvalidElement;
    }
    AudioChannelLayoutTag& currentLayout (bool input, int bus) { return current[input ? 0 : 1][bus]; }

    static bool layoutIsStereo (const AudioChannelLayout& l)
    {
        if (isStereo (l.mChannelLayoutTag)) return true;
        if (l.mChannelLayoutTag == kAudioChannelLayoutTag_UseChannelBitmap)
            return l.mChannelBitmap == (kAudioChannelBit_Left | kAudioChannelBit_Right);
        if (l.mChannelLayoutTag == kAudioChannelLayoutTag_UseChannelDescriptions && l.mNumberChannelDescriptions == 2)
        {
            std::set<AudioChannelLabel> labels { l.mChannelDescriptions[0].mChannelLabel, l.mChannelDescriptions[1].mChannelLabel };
            return labels == std::set<AudioChannelLabel> { kAudioChannelLabel_Left, kAudioChannelLabel_Right }
                || labels == std::set<AudioChannelLabel> { kAudioChannelLabel_HeadphonesLeft, kAudioChannelLabel_HeadphonesRight }
                || labels == std::set<AudioChannelLabel> { kAudioChannelLabel_LeftTotal, kAudioChannelLabel_RightTotal }
                || labels == std::set<AudioChannelLabel> { kAudioChannelLabel_BinauralLeft, kAudioChannelLabel_BinauralRight };
        }
        return false;
    }

    // JUCE's syncAudioUnitWithProcessor: two buses each way, each named and stereo.
    void syncAudioUnitWithProcessor()
    {
        MusicDeviceBase::SetBusCount (kAudioUnitScope_Input, 2);
        MusicDeviceBase::SetBusCount (kAudioUnitScope_Output, 2);
        const char* names[2][2] = { { "Input", "Sidechain" }, { "Output", "Second" } };
        for (int dir = 0; dir < 2; ++dir)
            for (int bus = 0; bus < 2; ++bus)
            {
                currentLayout (dir == 0, bus) = kAudioChannelLayoutTag_Stereo;
                auto& element = IOElement (dir == 0 ? kAudioUnitScope_Input : kAudioUnitScope_Output, (UInt32) bus);
                CFStringRef name = CFStringCreateWithCString (nullptr, names[dir][bus], kCFStringEncodingUTF8);
                element.SetName (name);
                CFRelease (name);
                element.SetStreamFormat (ausdk::ASBD::CreateCommonFloat32 (getSampleRate(), 2));
            }
    }
    OSStatus syncProcessorWithAudioUnit()
    {
        for (int dir = 0; dir < 2; ++dir)
            for (int bus = 0; bus < 2; ++bus)
            {
                const auto& element = IOElement (dir == 0 ? kAudioUnitScope_Input : kAudioUnitScope_Output, (UInt32) bus);
                if ((int) element.NumberChannels() != (int) (currentLayout (dir == 0, bus) & 0xffff)) return kAudioUnitErr_FormatNotSupported;
            }
        return noErr;
    }

    void pullInputAudio (AudioUnitRenderActionFlags& flags, const AudioTimeStamp& ts, UInt32 frames)
    {
        const auto n = GetScope (kAudioUnitScope_Input).GetNumberOfElements();
        for (UInt32 i = 0; i < n; ++i)
        {
            auto& input = Input (i);
            const bool ok = input.PullInput (flags, ts, i, frames) == noErr;
            if ((flags & kAudioUnitRenderAction_OutputIsSilence) != 0 && ok)
            {
                auto& list = input.GetBufferList();
                for (UInt32 c = 0; c < list.mNumberBuffers; ++c) std::memset (list.mBuffers[c].mData, 0, list.mBuffers[c].mDataByteSize);
            }
            if (i < pulledSucceeded.size()) pulledSucceeded[i] = ok;
        }
    }
    void prepareOutputBuffers (UInt32 frames)
    {
        const auto n = GetScope (kAudioUnitScope_Output).GetNumberOfElements();
        for (UInt32 bus = 0; bus < n; ++bus)
        {
            auto& output = Output (bus);
            if (output.WillAllocateBuffer()) output.PrepareBuffer (frames);
        }
    }
    void setBuffer (int index, float* p)
    {
        if (p != nullptr)
            for (int c = 0; c < index; ++c)
                if (channels[(size_t) c] == p) { p = nullptr; break; }
        channels[(size_t) index] = p != nullptr ? p : scratch[(size_t) index].data();
    }
    void copyIn (int bus, const AudioBufferList& list)
    {
        if (list.mNumberBuffers == 0) return;
        const UInt32 n = list.mBuffers[0].mDataByteSize / (list.mBuffers[0].mNumberChannels * sizeof (float));
        const bool interleaved = list.mNumberBuffers == 1 && list.mBuffers[0].mNumberChannels > 1;
        const int count = (int) (interleaved ? list.mBuffers[0].mNumberChannels : list.mNumberBuffers);
        for (int c = 0; c < count && c < 2; ++c)
        {
            float* to = channels[(size_t) (bus * 2 + c)];
            if (interleaved)
            {
                const auto* from = static_cast<const float*> (list.mBuffers[0].mData);
                for (UInt32 i = 0; i < n; ++i) to[i] = from[i * (UInt32) count + (UInt32) c];
            }
            else if (list.mBuffers[c].mData != to) std::memcpy (to, list.mBuffers[c].mData, n * sizeof (float));
        }
    }
    void copyOut (int bus, AudioBufferList& list, UInt32 frames)
    {
        if (list.mNumberBuffers == 0) return;
        const UInt32 n = list.mBuffers[0].mDataByteSize / (list.mBuffers[0].mNumberChannels * sizeof (float));
        const bool interleaved = list.mNumberBuffers == 1 && list.mBuffers[0].mNumberChannels > 1;
        const int count = (int) (interleaved ? list.mBuffers[0].mNumberChannels : list.mNumberBuffers);
        (void) frames;
        for (int c = 0; c < count && c < 2; ++c)
        {
            float* from = channels[(size_t) (bus * 2 + c)];
            if (! interleaved && from == list.mBuffers[c].mData) continue;
            if (! interleaved && list.mBuffers[c].mData == nullptr) list.mBuffers[c].mData = from;
            else if (interleaved)
            {
                auto* to = static_cast<float*> (list.mBuffers[0].mData);
                for (UInt32 i = 0; i < n; ++i) to[i * (UInt32) count + (UInt32) c] = from[i];
            }
            else std::memcpy (list.mBuffers[c].mData, from, n * sizeof (float));
        }
    }

    static int lengthOf (const MidiEvent& m)
    {
        switch (m.bytes[0] & 0xf0)
        {
            case 0xc0: case 0xd0: return 2;
            default: return 3;
        }
    }

    // MIDI out: as Apple's newer event lists when the host asked for them, else as packets.
    void pushMidiOutput()
    {
        if (midiEvents.empty()) return;
        if (eventListBlock != nil)
        {
            struct MIDIEventList list = {};
            MIDIEventPacket* end = MIDIEventListInit (&list, kMIDIProtocol_1_0);
            auto send = [&] { eventListBlock ((AUEventSampleTime) lastTimeStamp.mSampleTime, 0, &list); };
            for (auto& m : midiEvents)
            {
                const UInt32 word = (0x2u << 28) | ((UInt32) m.bytes[0] << 16) | ((UInt32) m.bytes[1] << 8) | (lengthOf (m) == 3 ? (UInt32) m.bytes[2] : 0u);
                end = MIDIEventListAdd (&list, sizeof (list.packet), end, (MIDITimeStamp) m.position, 1, &word);
                if (end == nullptr)
                {
                    send();
                    end = MIDIEventListInit (&list, kMIDIProtocol_1_0);
                    end = MIDIEventListAdd (&list, sizeof (list.packet), end, (MIDITimeStamp) m.position, 1, &word);
                }
            }
            send();
            return;
        }
        if (midiCallback.midiOutputCallback == nullptr) return;
        auto* packets = reinterpret_cast<MIDIPacketList*> (packetList.data());
        MIDIPacket* end = MIDIPacketListInit (packets);
        auto send = [&] { midiCallback.midiOutputCallback (midiCallback.userData, &lastTimeStamp, 0, packets); };
        for (auto& m : midiEvents)
        {
            end = MIDIPacketListAdd (packets, packetListBytes, end, (MIDITimeStamp) m.position, (ByteCount) lengthOf (m), m.bytes);
            if (end == nullptr)
            {
                send();
                end = MIDIPacketListInit (packets);
                end = MIDIPacketListAdd (packets, packetListBytes, end, (MIDITimeStamp) m.position, (ByteCount) lengthOf (m), m.bytes);
                if (end == nullptr) end = MIDIPacketListInit (packets);
            }
        }
        send();
    }
};
} // namespace
} // namespace kaltest

// ---- its window, made for a host that asks (Apple's AUCocoaUIBase) ----

@implementation KT_AU_FACTORY_CLASS
- (unsigned) interfaceVersion { return 0; }
- (NSString*) description { return @"Kalibre Test Plugin"; }
- (NSView*) uiViewForAudioUnit: (AudioUnit) unit withSize: (NSSize) size
{
    (void) size;
    kaltest::Unit* me = nullptr;
    UInt32 bytes = sizeof (me);
    if (AudioUnitGetProperty (unit, kaltest::wrapperPropertyID, kAudioUnitScope_Global, 0, &me, &bytes) != noErr || me == nullptr) return nil;
    NSView* view = kaltest::makeTestPluginView (400, 300, me->plugin);
    me->views.push_back (view);
    return view;
}
@end

extern "C" __attribute__ ((visibility ("default"))) void* Kalibre_Test_PluginAUFactory (const AudioComponentDescription* desc)
{
    return ausdk::AUMusicDeviceFactory<kaltest::Unit>::Factory (desc);
}
