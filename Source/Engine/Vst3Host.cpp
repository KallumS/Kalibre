#include "System.h"
#include "MidiMessage.h"
#include "MidiPerNote.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "Maths.h"
#include "Locks.h"
#include "Vst3Host.h"
#include "ChannelSet.h"
#include "Base64.h"
#include "XmlElement.h"
#include "Messages.h"
#include "Apart.h"
#include "Uikf.h"      // the right-click menu a plug-in asks for, shown as Kalibre's
#include "DevicePanel.h"
#include "PluginViewEditor.h"
#include "Plugin.h"

#include <pluginterfaces/base/funknown.h>
#include <pluginterfaces/base/ibstream.h>
#include <pluginterfaces/base/ipluginbase.h>
#include <pluginterfaces/vst/ivstaudioprocessor.h>
#include <pluginterfaces/vst/ivstcomponent.h>
#include <pluginterfaces/vst/ivstcontextmenu.h>
#include <pluginterfaces/vst/ivsteditcontroller.h>
#include <pluginterfaces/vst/ivstevents.h>
#include <pluginterfaces/vst/ivsthostapplication.h>
#include <pluginterfaces/vst/ivstmessage.h>
#include <pluginterfaces/vst/ivstmidicontrollers.h>
#include <pluginterfaces/vst/ivstparameterchanges.h>
#include <pluginterfaces/vst/ivstnoteexpression.h>
#include <pluginterfaces/vst/ivstphysicalui.h>
#include <pluginterfaces/vst/ivstprocesscontext.h>
#include <pluginterfaces/vst/ivstunits.h>
#include <pluginterfaces/vst/vstspeaker.h>
#include <pluginterfaces/gui/iplugview.h>
#include <pluginterfaces/gui/iplugviewcontentscalesupport.h>
// The VST3 SDK's own reader of a plug-in's moduleinfo.json (ThirdParty's SDK).
#include <public.sdk/source/vst/moduleinfo/moduleinfoparser.h>
#include <public.sdk/source/vst/utility/uid.h>
#if KALIBRE_HOSTS_ARA
 #include <ARA_API/ARAVST3.h>
#endif

#if KF_MAC
 #include <CoreFoundation/CoreFoundation.h>
#elif KF_WINDOWS
 #include <windows.h>
#else
 #include <dlfcn.h>
 #include <sys/utsname.h>
#endif

#include <algorithm>
#include <array>
#include <chrono>
#include <atomic>
#include <list>
#include <unordered_map>
#include <functional>
#include <optional>
#include <cstring>
#include <map>
#include <mutex>
#include <variant>
#include <vector>

using namespace Steinberg;

namespace kal::vst3
{
namespace
{
// The standard's own sized types.
using Steinberg::int8;
using Steinberg::uint8;
using Steinberg::int16;
using Steinberg::uint16;
using Steinberg::int32;
using Steinberg::uint32;
using Steinberg::int64;
using Steinberg::uint64;

//==============================================================================
// Interfaces by their ids (the SDK's own TUIDs, compared as bytes).
bool same (const TUID a, const TUID b) { return std::memcmp (a, b, sizeof (TUID)) == 0; }

template <class T>
IPtr<T> query (FUnknown* from, const TUID iid)
{
    void* p = nullptr;
    if (from != nullptr && from->queryInterface (iid, &p) == kResultOk && p != nullptr) return owned (static_cast<T*> (p));
    return {};
}

kf::String text (const Vst::TChar* s) { return kf::String::fromUTF16 (reinterpret_cast<const char16_t*> (s)); }

// Character by character: each one's low 16 bits, at most 127 of them, up to the first 0.
void toTChars (const kf::String& s, Vst::String128 out)
{
    size_t i = 0;
    for (auto c : s.characters())
    {
        if (c == 0 || i >= 127) break;
        out[i++] = (Vst::TChar) c;
    }
    out[i] = 0;
}

// A host object: counted, deleted at the last release.
template <class... Interfaces>
struct Counted : public Interfaces...
{
    std::atomic<uint32> refs { 1 };
    virtual ~Counted() = default;
    uint32 PLUGIN_API addRef() override { return ++refs; }
    uint32 PLUGIN_API release() override
    {
        const auto r = --refs;
        if (r == 0) delete this;
        return r;
    }
};

#define KALIBRE_VST3_QUERY(...) \
    tresult PLUGIN_API queryInterface (const TUID iid, void** obj) override \
    { \
        for (auto& [id, p] : std::initializer_list<std::pair<const int8*, void*>> { __VA_ARGS__ }) \
            if (same (iid, id)) { *obj = p; addRef(); return kResultOk; } \
        *obj = nullptr; \
        return kNoInterface; \
    }

//==============================================================================
// What a host hands to the plug-in to fill or read.
struct Stream final : public Counted<IBStream>
{
    std::vector<char> bytes;
    int64 pos = 0;
    KALIBRE_VST3_QUERY ({ FUnknown_iid, static_cast<IBStream*> (this) }, { IBStream_iid, static_cast<IBStream*> (this) })

    tresult PLUGIN_API read (void* buffer, int32 n, int32* done) override
    {
        const auto count = (int32) kf::limit<int64> (0, (int64) bytes.size() - pos, (int64) n);
        if (count > 0) std::memcpy (buffer, bytes.data() + pos, (size_t) count);
        pos += count;
        if (done != nullptr) *done = count;
        return kResultOk;
    }
    tresult PLUGIN_API write (void* buffer, int32 n, int32* done) override
    {
        if (n < 0) return kInvalidArgument;
        if ((size_t) (pos + n) > bytes.size()) bytes.resize ((size_t) (pos + n));
        std::memcpy (bytes.data() + pos, buffer, (size_t) n);
        pos += n;
        if (done != nullptr) *done = n;
        return kResultOk;
    }
    tresult PLUGIN_API seek (int64 to, int32 mode, int64* result) override
    {
        const int64 base = mode == kIBSeekSet ? 0 : mode == kIBSeekCur ? pos : (int64) bytes.size();
        pos = kf::largest<int64> (0, base + to);
        if (result != nullptr) *result = pos;
        return kResultOk;
    }
    tresult PLUGIN_API tell (int64* result) override { if (result != nullptr) *result = pos; return kResultOk; }
};

struct Attributes final : public Counted<Vst::IAttributeList>
{
    std::map<std::string, std::variant<int64, double, std::u16string, std::vector<char>>> values;
    KALIBRE_VST3_QUERY ({ FUnknown_iid, static_cast<Vst::IAttributeList*> (this) }, { Vst::IAttributeList_iid, static_cast<Vst::IAttributeList*> (this) })

    tresult PLUGIN_API setInt (AttrID id, int64 v) override { values[id] = v; return kResultOk; }
    tresult PLUGIN_API getInt (AttrID id, int64& v) override
    {
        auto it = values.find (id);
        if (it == values.end() || ! std::holds_alternative<int64> (it->second)) return kResultFalse;
        v = std::get<int64> (it->second);
        return kResultOk;
    }
    tresult PLUGIN_API setFloat (AttrID id, double v) override { values[id] = v; return kResultOk; }
    tresult PLUGIN_API getFloat (AttrID id, double& v) override
    {
        auto it = values.find (id);
        if (it == values.end() || ! std::holds_alternative<double> (it->second)) return kResultFalse;
        v = std::get<double> (it->second);
        return kResultOk;
    }
    tresult PLUGIN_API setString (AttrID id, const Vst::TChar* s) override
    {
        values[id] = std::u16string (reinterpret_cast<const char16_t*> (s));
        return kResultOk;
    }
    tresult PLUGIN_API getString (AttrID id, Vst::TChar* s, uint32 bytes) override
    {
        auto it = values.find (id);
        if (it == values.end() || ! std::holds_alternative<std::u16string> (it->second) || bytes < sizeof (Vst::TChar)) return kResultFalse;
        const auto& v = std::get<std::u16string> (it->second);
        const size_t n = kf::smallest (v.size(), (size_t) bytes / sizeof (Vst::TChar) - 1);
        std::memcpy (s, v.data(), n * sizeof (Vst::TChar));
        s[n] = 0;
        return kResultOk;
    }
    tresult PLUGIN_API setBinary (AttrID id, const void* d, uint32 n) override
    {
        values[id] = std::vector<char> (static_cast<const char*> (d), static_cast<const char*> (d) + n);
        return kResultOk;
    }
    tresult PLUGIN_API getBinary (AttrID id, const void*& d, uint32& n) override
    {
        auto it = values.find (id);
        if (it == values.end() || ! std::holds_alternative<std::vector<char>> (it->second)) return kResultFalse;
        const auto& v = std::get<std::vector<char>> (it->second);
        d = v.data();
        n = (uint32) v.size();
        return kResultOk;
    }
};

struct Message final : public Counted<Vst::IMessage>
{
    std::string id;
    IPtr<Attributes> attributes = owned (new Attributes());
    KALIBRE_VST3_QUERY ({ FUnknown_iid, static_cast<Vst::IMessage*> (this) }, { Vst::IMessage_iid, static_cast<Vst::IMessage*> (this) })
    FIDString PLUGIN_API getMessageID() override { return id.c_str(); }
    void PLUGIN_API setMessageID (FIDString s) override { id = s != nullptr ? s : ""; }
    Vst::IAttributeList* PLUGIN_API getAttributes() override { return attributes.get(); }
};

struct HostApplication final : public Counted<Vst::IHostApplication>
{
    KALIBRE_VST3_QUERY ({ FUnknown_iid, static_cast<Vst::IHostApplication*> (this) }, { Vst::IHostApplication_iid, static_cast<Vst::IHostApplication*> (this) })
    // The program's own name ("Kalibre").
    tresult PLUGIN_API getName (Vst::String128 name) override
    {
        toTChars (kf::File (kf::String (kf::apart::thisProgram())).getFileNameWithoutExtension(), name);
        return kResultOk;
    }
    tresult PLUGIN_API createInstance (TUID cid, TUID iid, void** obj) override
    {
        *obj = nullptr;
        if (same (cid, Vst::IMessage_iid) && same (iid, Vst::IMessage_iid)) { *obj = static_cast<Vst::IMessage*> (new Message()); return kResultOk; }
        if (same (cid, Vst::IAttributeList_iid) && same (iid, Vst::IAttributeList_iid)) { *obj = static_cast<Vst::IAttributeList*> (new Attributes()); return kResultOk; }
        return kNotImplemented;
    }
};

//==============================================================================
// Parameter changes and events for one block: made room for once, never allocated while playing.
struct Queue final : public Counted<Vst::IParamValueQueue>
{
    Vst::ParamID id = 0;
    std::vector<std::pair<int32, Vst::ParamValue>> points;
    Queue() { points.reserve (64); }
    KALIBRE_VST3_QUERY ({ FUnknown_iid, static_cast<Vst::IParamValueQueue*> (this) }, { Vst::IParamValueQueue_iid, static_cast<Vst::IParamValueQueue*> (this) })
    Vst::ParamID PLUGIN_API getParameterId() override { return id; }
    int32 PLUGIN_API getPointCount() override { return (int32) points.size(); }
    tresult PLUGIN_API getPoint (int32 i, int32& offset, Vst::ParamValue& v) override
    {
        if (i < 0 || i >= (int32) points.size()) return kResultFalse;
        offset = points[(size_t) i].first;
        v = points[(size_t) i].second;
        return kResultOk;
    }
    tresult PLUGIN_API addPoint (int32 offset, Vst::ParamValue v, int32& index) override
    {
        if (points.size() == points.capacity()) return kResultFalse;
        index = (int32) points.size();
        points.emplace_back (offset, v);
        return kResultOk;
    }
};

struct Changes final : public Counted<Vst::IParameterChanges>
{
    std::vector<IPtr<Queue>> queues;
    int32 used = 0;
    void makeRoom (int n) { while ((int) queues.size() < n) queues.push_back (owned (new Queue())); }
    void clear() { for (int32 i = 0; i < used; ++i) queues[(size_t) i]->points.clear(); used = 0; }
    KALIBRE_VST3_QUERY ({ FUnknown_iid, static_cast<Vst::IParameterChanges*> (this) }, { Vst::IParameterChanges_iid, static_cast<Vst::IParameterChanges*> (this) })
    int32 PLUGIN_API getParameterCount() override { return used; }
    Vst::IParamValueQueue* PLUGIN_API getParameterData (int32 i) override { return i >= 0 && i < used ? queues[(size_t) i].get() : nullptr; }
    Vst::IParamValueQueue* PLUGIN_API addParameterData (const Vst::ParamID& id, int32& index) override
    {
        for (int32 i = 0; i < used; ++i)
            if (queues[(size_t) i]->id == id) { index = i; return queues[(size_t) i].get(); }
        if (used >= (int32) queues.size()) return nullptr;
        index = used;
        auto& q = queues[(size_t) used++];
        q->id = id;
        q->points.clear();
        return q.get();
    }
};

struct Events final : public Counted<Vst::IEventList>
{
    std::vector<Vst::Event> events;
    Events() { events.reserve (8192); }   // room for a block of notes each moving by itself (0208)
    KALIBRE_VST3_QUERY ({ FUnknown_iid, static_cast<Vst::IEventList*> (this) }, { Vst::IEventList_iid, static_cast<Vst::IEventList*> (this) })
    int32 PLUGIN_API getEventCount() override { return (int32) events.size(); }
    tresult PLUGIN_API getEvent (int32 i, Vst::Event& e) override
    {
        if (i < 0 || i >= (int32) events.size()) return kResultFalse;
        e = events[(size_t) i];
        return kResultOk;
    }
    tresult PLUGIN_API addEvent (Vst::Event& e) override
    {
        if (events.size() == events.capacity()) return kResultFalse;
        events.push_back (e);
        return kResultOk;
    }
};

//==============================================================================
// The plug-in's file, loaded once a process and kept (a module unloaded while
// anything of it lives crashes).
using GetFactory = IPluginFactory* (PLUGIN_API*)();

struct Module
{
    IPtr<IPluginFactory> factory;
    kf::String error;
    std::function<void()> end;   // its exit, once it's been started (endFiles)
};

// Kept to the program's end, never destroyed by it: what's told then is endFiles' to say.
struct Modules
{
    std::mutex lock;
    std::map<kf::String, Module> loaded;
    std::atomic<int> open { 0 };   // plug-ins made from them, still there
};
Modules& modules() { static auto& m = *new Modules(); return m; }

// The file the system loads for a VST3's path: a bundle's own one inside it, but on the Mac,
// which loads the bundle.
kf::File loadedFile (const kf::String& named)
{
    kf::File f (named);
   #if KF_WINDOWS
    if (f.isDirectory())
    {
       #if defined (_M_ARM64) || defined (__aarch64__)
        const char* arch = "arm64-win";
       #else
        const char* arch = "x86_64-win";
       #endif
        f = f.getChildFile ("Contents").getChildFile (arch).getChildFile (f.getFileName());
    }
   #elif ! KF_MAC
    if (f.isDirectory())
    {
        utsname u {};
        uname (&u);
        f = f.getChildFile ("Contents").getChildFile (kf::String (u.machine) + "-linux").getChildFile (f.getFileNameWithoutExtension() + ".so");
    }
   #endif
    return f;
}

// The file at `named`, loaded and started once however its path is written, and whether it's
// the bundle's or its file's inside (Windows lists both ways; Build 937 started one twice).
Module& moduleFor (const kf::String& named)
{
    const auto path = loadedFile (named).getFullPathName();
    auto& loaded = modules().loaded;
    std::lock_guard<std::mutex> l (modules().lock);
    auto [it, fresh] = loaded.try_emplace (path);
    auto& m = it->second;
    if (! fresh) return m;
    GetFactory get = nullptr;
   #if KF_MAC
    auto url = CFURLCreateFromFileSystemRepresentation (nullptr, (const UInt8*) path.toRawUTF8(), (CFIndex) path.getNumBytesAsUTF8(), true);
    CFBundleRef bundle = url != nullptr ? CFBundleCreate (nullptr, url) : nullptr;
    if (url != nullptr) CFRelease (url);
    if (bundle == nullptr || ! CFBundleLoadExecutable (bundle)) { m.error = "its file couldn't be loaded"; return m; }
    using Entry = bool (*) (CFBundleRef);
    auto entry = (Entry) CFBundleGetFunctionPointerForName (bundle, CFSTR ("bundleEntry"));
    if (entry == nullptr) entry = (Entry) CFBundleGetFunctionPointerForName (bundle, CFSTR ("BundleEntry"));
    if (entry != nullptr && ! entry (bundle)) { m.error = "it wouldn't start (bundleEntry)"; return m; }
    using Exit = bool (*)();
    auto exit = (Exit) CFBundleGetFunctionPointerForName (bundle, CFSTR ("bundleExit"));
    if (exit == nullptr) exit = (Exit) CFBundleGetFunctionPointerForName (bundle, CFSTR ("BundleExit"));
    if (exit != nullptr) m.end = [exit] { exit(); };
    get = (GetFactory) CFBundleGetFunctionPointerForName (bundle, CFSTR ("GetPluginFactory"));
   #elif KF_WINDOWS
    std::vector<char16_t> wide (path.copyToUTF16 (nullptr, 0) / 2 + 1, 0);
    path.copyToUTF16 (wide.data(), wide.size() * sizeof (char16_t));
    HMODULE dll = LoadLibraryW (reinterpret_cast<const wchar_t*> (wide.data()));
    if (dll == nullptr) { m.error = "its file couldn't be loaded"; return m; }
    using Entry = bool (PLUGIN_API*)();
    if (auto entry = (Entry) GetProcAddress (dll, "InitDll"); entry != nullptr && ! entry()) { m.error = "it wouldn't start (InitDll)"; return m; }
    if (auto exit = (Entry) GetProcAddress (dll, "ExitDll"); exit != nullptr) m.end = [exit] { exit(); };
    get = (GetFactory) GetProcAddress (dll, "GetPluginFactory");
   #else
    void* so = dlopen (path.toRawUTF8(), RTLD_LAZY | RTLD_LOCAL);
    if (so == nullptr) { m.error = kf::String ("its file couldn't be loaded: ") + dlerror(); return m; }
    using Entry = bool (*) (void*);
    if (auto entry = (Entry) dlsym (so, "ModuleEntry"); entry != nullptr && ! entry (so)) { m.error = "it wouldn't start (ModuleEntry)"; return m; }
    using Exit = bool (*)();
    if (auto exit = (Exit) dlsym (so, "ModuleExit"); exit != nullptr) m.end = [exit] { exit(); };
    get = (GetFactory) dlsym (so, "GetPluginFactory");
   #endif
    if (get == nullptr) { m.error = "it isn't a VST3 (no GetPluginFactory)"; return m; }
    m.factory = owned (get());
    if (m.factory == nullptr) m.error = "it gave no factory";
    return m;
}

//==============================================================================
using kf::audio::ChannelSet;

std::optional<ChannelSet> channelSetOf (Vst::SpeakerArrangement a)
{
    if (a == Vst::SpeakerArr::kMono) return ChannelSet::mono();
    if (a == Vst::SpeakerArr::kStereo) return ChannelSet::stereo();
    if (a == 0) return ChannelSet::disabled();
    return ChannelSet::discreteChannels (Vst::SpeakerArr::getChannelCount (a));
}

std::optional<Vst::SpeakerArrangement> arrangementOf (const ChannelSet& s)
{
    if (s.isDisabled()) return Vst::SpeakerArrangement (0);
    if (s == ChannelSet::mono()) return Vst::SpeakerArr::kMono;
    if (s == ChannelSet::stereo()) return Vst::SpeakerArr::kStereo;
    return {};   // surround layouts: not yet
}

// Whether it marks no output as on by default: its main in and out are on all the same, as it
// would be heard by no one (IHNY-2, which crashed when handed no channels, UAT 22 December).
bool noOutputOn (Vst::IComponent& c)
{
    for (int32 i = c.getBusCount (Vst::kAudio, Vst::kOutput); --i >= 0;)
    {
        Vst::BusInfo info {};
        if (c.getBusInfo (Vst::kAudio, Vst::kOutput, i, info) == kResultOk && (info.flags & Vst::BusInfo::kDefaultActive) != 0) return false;
    }
    return true;
}

class Instance;

//==============================================================================
// The plug-in's knob or button turned in its own window: told to Kalibre.
// What a plug-in tells its host: its state changed (the song to save), group edits and
// other windows not offered, its program list changed.
struct Handler final : public Counted<Vst::IComponentHandler, Vst::IComponentHandler2, Vst::IComponentHandler3, Vst::IUnitHandler>
{
    Instance& owner;
    explicit Handler (Instance& o) : owner (o) {}
    KALIBRE_VST3_QUERY ({ FUnknown_iid, static_cast<Vst::IComponentHandler*> (this) }, { Vst::IComponentHandler_iid, static_cast<Vst::IComponentHandler*> (this) },
                        { Vst::IComponentHandler2_iid, static_cast<Vst::IComponentHandler2*> (this) }, { Vst::IComponentHandler3_iid, static_cast<Vst::IComponentHandler3*> (this) },
                        { Vst::IUnitHandler_iid, static_cast<Vst::IUnitHandler*> (this) })
    // The right-click menu a plug-in asks for (0199 layer 4).
    Vst::IContextMenu* PLUGIN_API createContextMenu (IPlugView*, const Vst::ParamID*) override;
    tresult PLUGIN_API beginEdit (Vst::ParamID) override;
    tresult PLUGIN_API performEdit (Vst::ParamID, Vst::ParamValue) override;
    tresult PLUGIN_API endEdit (Vst::ParamID) override;
    tresult PLUGIN_API restartComponent (int32 flags) override;
    tresult PLUGIN_API setDirty (TBool) override;
    tresult PLUGIN_API requestOpenEditor (FIDString) override { return kResultFalse; }
    tresult PLUGIN_API startGroupEdit() override { return kResultFalse; }
    tresult PLUGIN_API finishGroupEdit() override { return kResultFalse; }
    tresult PLUGIN_API notifyUnitSelection (Vst::UnitID) override { return kResultFalse; }
    tresult PLUGIN_API notifyProgramListChange (Vst::ProgramListID, int32) override;
};

//==============================================================================
// A VST3 as Kalibre's own plug-in (0199 layer 4): held by its DeviceInstance.
class Instance final : public kf::plugins::Plugin, private kf::AsyncUpdater
{
public:
    struct Parameter final : public kf::plugins::PluginParameter
    {
        Instance& owner;
        const int index;   // in the controller (Kalibre's list is in its groups' order)
        Vst::ParameterInfo info {};
        Parameter (Instance& o, int i, const Vst::ParameterInfo& p)
            : PluginParameter (kf::String (p.id), 0, text (p.title), attributesOf (p)), owner (o), index (i), info (p) {}
        static kf::audio::ParameterAttributes attributesOf (const Vst::ParameterInfo& p)
        {
            kf::audio::ParameterAttributes a;
            a.label = text (p.units);
            a.automatable = (p.flags & Vst::ParameterInfo::kCanAutomate) != 0;
            return a;
        }
        // Its title and units read again (the plug-in said they changed).
        void retitle() { setNameAndLabel (text (info.title), text (info.units)); }

        float getValue() const override { return owner.values[(size_t) index].load (std::memory_order_relaxed); }
        void setValue (float v) override
        {
            owner.values[(size_t) index].store (v, std::memory_order_relaxed);
            owner.toProcessor[(size_t) index].store (true, std::memory_order_release);
            owner.forProcessor();
            // The controller told at once on the message thread, else soon after there.
            if (kf::messages::isThisTheMessageThread())
                owner.controller->setParamNormalized (info.id, v);
            else
            {
                owner.toController[(size_t) index].store (true, std::memory_order_release);
                owner.triggerAsyncUpdate();
            }
        }
        // From the plug-in itself (its window, or its processor): Kalibre's listeners told.
        void fromPlugin (float v, bool toProcessor)
        {
            const float was = owner.values[(size_t) index].exchange (v, std::memory_order_relaxed);
            if (toProcessor) { owner.toProcessor[(size_t) index].store (true, std::memory_order_release); owner.forProcessor(); }
            if (was != v || toProcessor) sendValueChangedMessageToListeners (v);
        }
        kf::String getText (float v, int most) const override
        {
            Vst::String128 s {};
            if (owner.controller != nullptr && owner.controller->getParamStringByValue (info.id, v, s) == kResultOk)
                return text (s).substring (0, most);
            return PluginParameter::getText (v, most);
        }
        float getValueForText (const kf::String& t) const override
        {
            Vst::String128 s {};
            toTChars (t, s);
            Vst::ParamValue v = 0;
            if (owner.controller != nullptr && owner.controller->getParamValueByString (info.id, s, v) == kResultOk) return (float) v;
            return PluginParameter::getValueForText (t);
        }
        float getDefaultValue() const override { return (float) info.defaultNormalizedValue; }
        // The whole title, whatever length is asked for.
        kf::String getName (int) const override { return text (info.title); }
        int getNumSteps() const override { return info.stepCount == 0 ? defaultNumSteps() : info.stepCount + 1; }
        bool isDiscrete() const override { return getNumSteps() != defaultNumSteps(); }
        std::vector<kf::String> getAllValueStrings() const override { return {}; }
    };

    static std::unique_ptr<Instance> make (const kf::plugins::Description& d, kf::String& error)
    {
        auto& module = moduleFor (d.fileOrIdentifier);
        if (module.factory == nullptr) { error = d.name + ": " + module.error; return nullptr; }
        auto host = owned (new HostApplication());
        if (auto f3 = query<IPluginFactory3> (module.factory.get(), IPluginFactory3_iid)) f3->setHostContext (static_cast<FUnknown*> (host.get()));
        // The class: by its name, as the plug-in list describes it; else the first audio class.
        PClassInfo chosen {};
        bool found = false;
        for (int32 i = 0, n = module.factory->countClasses(); i < n; ++i)
        {
            PClassInfo info {};
            if (module.factory->getClassInfo (i, &info) != kResultOk || std::strcmp (info.category, kVstAudioEffectClass) != 0) continue;
            if (! found || kf::String::fromUTF8 (info.name) == d.name) { chosen = info; found = true; }
            if (kf::String::fromUTF8 (info.name) == d.name) break;
        }
        if (! found) { error = d.name + ": it has no audio class"; return nullptr; }
        IPtr<Vst::IComponent> component;
        {
            void* p = nullptr;
            if (module.factory->createInstance (chosen.cid, Vst::IComponent_iid, &p) != kResultOk || p == nullptr) { error = d.name + ": it couldn't be made"; return nullptr; }
            component = owned (static_cast<Vst::IComponent*> (p));
        }
        if (component->initialize (static_cast<FUnknown*> (host.get())) != kResultOk) { error = d.name + ": it wouldn't start (initialize)"; return nullptr; }
        // Its controller: the component itself, or a class of its own.
        auto controller = query<Vst::IEditController> (component.get(), Vst::IEditController_iid);
        const bool single = controller != nullptr;
        if (controller == nullptr)
        {
            TUID cid {};
            if (component->getControllerClassId (cid) == kResultTrue)
            {
                void* p = nullptr;
                if (module.factory->createInstance (cid, Vst::IEditController_iid, &p) == kResultOk && p != nullptr)
                    controller = owned (static_cast<Vst::IEditController*> (p));
            }
        }
        if (controller == nullptr) { component->terminate(); error = d.name + ": it has no controller"; return nullptr; }
        if (! single && controller->initialize (static_cast<FUnknown*> (host.get())) != kResultOk)
        {
            component->terminate();
            error = d.name + ": its controller wouldn't start";
            return nullptr;
        }
        auto processor = query<Vst::IAudioProcessor> (component.get(), Vst::IAudioProcessor_iid);
        if (processor == nullptr) { error = d.name + ": it doesn't process sound"; return nullptr; }
        auto made = std::unique_ptr<Instance> (new Instance (d, std::move (host), std::move (component), std::move (controller), std::move (processor), single));
        made->className = kf::String (chosen.name).trim();
        return made;
    }

    ~Instance() override
    {
        cancelPendingUpdate();
        const kf::messages::MessageThreadLock lock;
        deactivate();
        if (componentPoint != nullptr && controllerPoint != nullptr)
        {
            componentPoint->disconnect (controllerPoint.get());
            controllerPoint->disconnect (componentPoint.get());
        }
        controller->setComponentHandler (nullptr);
        if (! single) controller->terminate();
        component->terminate();
        --modules().open;   // its last parts let go as this ends, on this thread
       #if KALIBRE_HOSTS_ARA
        if (araMain != nullptr) araMain->release();
       #endif
    }

    //==========================================================================
    // ARA (0199, layer 4): the factory from the ARA class
    // of the same name as the audio class chosen, the binding from the component.
    const void* araFactory() override
    {
       #if KALIBRE_HOSTS_ARA
        if (araMain == nullptr)
        {
            auto& module = moduleFor (description.fileOrIdentifier);
            if (module.factory == nullptr) return nullptr;
            static const TUID mainFactory = INLINE_UID (0xDB2A1669, 0xFAFD42A5, 0xA82F864F, 0x7B6872EA);   // ARA::IMainFactory
            for (int32 i = 0, n = module.factory->countClasses(); i < n; ++i)
            {
                PClassInfo info {};
                if (module.factory->getClassInfo (i, &info) != kResultOk || std::strcmp (info.category, kARAMainFactoryClass) != 0) continue;
                if (kf::String (info.name).trim() != className) continue;
                void* p = nullptr;
                if (module.factory->createInstance (info.cid, mainFactory, &p) == kResultOk && p != nullptr) araMain = static_cast<ARA::IMainFactory*> (p);
                break;
            }
        }
        return araMain != nullptr ? araMain->getFactory() : nullptr;
       #else
        return nullptr;
       #endif
    }
    const void* joinAraDocument (const void* documentController, std::uint32_t knownRoles, std::uint32_t assignedRoles) override
    {
       #if KALIBRE_HOSTS_ARA
        static const TUID entryPoint2 = INLINE_UID (0xCD9A5913, 0xC9EB46D7, 0x96CA53AD, 0xD1DB89F5);   // ARA::IPlugInEntryPoint2
        void* p = nullptr;
        if (component->queryInterface (entryPoint2, &p) != kResultOk || p == nullptr) return nullptr;
        auto* entry = static_cast<ARA::IPlugInEntryPoint2*> (p);
        const auto* bound = entry->bindToDocumentControllerWithRoles ((ARA::ARADocumentControllerRef) documentController,
                                                                      (ARA::ARAPlugInInstanceRoleFlags) knownRoles, (ARA::ARAPlugInInstanceRoleFlags) assignedRoles);
        entry->release();
        return bound;
       #else
        (void) documentController; (void) knownRoles; (void) assignedRoles;
        return nullptr;
       #endif
    }

    //==========================================================================
    kf::String getName() const override { return description.name; }
    kf::plugins::Description describePlugin() const override { return description; }
    Layout layout() const override { return busLayout; }
    bool acceptsMidi() const override { return component->getBusCount (Vst::kEvent, Vst::kInput) > 0; }
    bool producesMidi() const override { return component->getBusCount (Vst::kEvent, Vst::kOutput) > 0; }
    double getTailLengthSeconds() const override
    {
        const auto rate = getSampleRate();
        const auto tail = processor->getTailSamples();
        return rate > 0 && tail != Vst::kInfiniteTail ? (double) tail / rate : 0.0;
    }
    bool tailNeverEnds() const override { return processor->getTailSamples() == Vst::kInfiniteTail; }
    bool mayRest() const override { return true; }
    // Its window, if it has one (asked by making a view and letting it go).
    bool hasWindow() const override
    {
        if (windowSeen || (holder != nullptr && holder->getActiveEditor() != nullptr)) return true;
        windowSeen = makeView() != nullptr;
        return windowSeen;
    }
    mutable bool windowSeen = false;   // it's made one before: not asked again, making one is slow
    // The device holding it (its window is that one's panel), set by create.
    DeviceInstance* holder = nullptr;
    std::unique_ptr<kf::plugins::PluginView> openView() override;
    IPtr<IPlugView> makeView() const
    {
        const kf::messages::MessageThreadLock lock;
        IPlugView* v = controller->createView (Vst::ViewType::kEditor);
        if (v == nullptr) v = controller->createView (nullptr);
        if (v == nullptr) controller->queryInterface (IPlugView_iid, (void**) &v);
        return v != nullptr ? owned (v) : IPtr<IPlugView>();
    }

    //==========================================================================
    // Set up, the buses arranged and
    // turned on as Kalibre has them, then active and processing.
    void prepareToPlay (double rate, int block) override
    {
        const kf::messages::MessageThreadLock lock;
        if (active && rate == getSampleRate() && block == getBlockSize()) return;
        deactivate();
        Vst::ProcessSetup setup { isNonRealtime() ? Vst::kOffline : Vst::kRealtime, Vst::kSample32, block, rate };
        processor->setupProcessing (setup);
        rememberOn();
        arrange (inputBuses(), outputBuses());
        setRateAndBlockSize (rate, block);
        for (const bool in : { true, false })
            for (int i = 0; i < busCount (in); ++i)
                component->activateBus (Vst::kAudio, in ? Vst::kInput : Vst::kOutput, i, busChannels (in, i) > 0 ? 1 : 0);
        setLatencySamples (kf::largest (0, (int) processor->getLatencySamples()));
        mapBuses();
        eventBuses (true);
        component->setActive (true);
        processor->setProcessing (true);
        active = true;
        perNote.clear();
    }
    void releaseResources() override { const kf::messages::MessageThreadLock lock; deactivate(); }
    void reset() override
    {
        if (! active) return;
        processor->setProcessing (false);
        component->setActive (false);
        component->setActive (true);
        processor->setProcessing (true);
    }

    bool supportsBuses (const std::vector<int>& in, const std::vector<int>& out) const override
    {
        if (active) return true;
        const auto beforeIn = inputBuses(), beforeOut = outputBuses();
        const bool ok = tryLayout (in, out);
        tryLayout (beforeIn, beforeOut);
        return ok;
    }

    //==========================================================================
    void processBlock (kf::audio::Buffer<float>& buffer, kf::midi::Buffer& midi) override { if (active) process (buffer, midi, false); }
    // Bypassed: by its own bypass parameter if it has one, else as any processor (by its holder).
    bool processBlockBypassed (kf::audio::Buffer<float>& buffer, kf::midi::Buffer& midi) override
    {
        if (bypass == nullptr) return false;
        if (active) process (buffer, midi, true);
        return true;
    }
    kf::audio::Parameter* getBypassParameter() const override { return bypass; }

    void process (kf::audio::Buffer<float>& buffer, kf::midi::Buffer& midi, bool bypassed)
    {
        // Its bypass turned on for a bypassed block, and off only after one.
        if (bypassed)
        {
            if (bypass != nullptr && (bypass->getValue() == 0.0f || ! lastWasBypassed)) bypass->setValue (1.0f);
        }
        else if (lastWasBypassed && bypass != nullptr) bypass->setValue (0.0f);
        lastWasBypassed = bypassed;
        const int n = buffer.getNumSamples();
        for (int i = channelsIn(); i < buffer.getNumChannels(); ++i) buffer.clear (i, 0, n);
        inChanges->clear();
        outChanges->clear();

        Vst::ProcessData data {};
        data.processMode = isNonRealtime() ? Vst::kOffline : Vst::kRealtime;
        data.symbolicSampleSize = Vst::kSample32;
        data.numSamples = n;
        data.numInputs = busCount (true);
        data.numOutputs = busCount (false);
        data.inputs = buses (true, buffer);
        data.outputs = buses (false, buffer);
        data.inputParameterChanges = inChanges.get();
        data.outputParameterChanges = outChanges.get();
        context (getSampleRate());
        data.processContext = &timing;

        // MIDI as the plug-in's events: a controller it maps to a parameter goes as
        // that parameter's change, at its sample.
        inEvents->events.clear();
        outEvents->events.clear();
        int count = 0;
        // On an MPE track, each note with a number of its own and what's said of it alone (0208).
        const bool expressive = takesTuning.load (std::memory_order_relaxed) && isPerNote();
        if (std::exchange (wasExpressive, expressive) != expressive) perNote.clear();
        if (acceptsMidi())
            for (const auto m : midi)
            {
                if (++count > 2048) break;
                const kf::midi::Message msg (m.data, m.numBytes, m.samplePosition);
                if (expressive && ! (slideType.load (std::memory_order_relaxed) == Vst::kInvalidTypeID && msg.isControllerOfType (74))
                    && perNote.take (m.data, m.numBytes, [this, at = m.samplePosition] (const kf::midi::PerNote::Event& e) { express (e, at); })) continue;
                if (mapped (msg, m.samplePosition)) continue;
                if (auto e = eventOf (msg, m.data)) { e->busIndex = 0; e->sampleOffset = m.samplePosition; inEvents->addEvent (*e); }
            }
        data.inputEvents = inEvents.get();
        data.outputEvents = outEvents.get();

        // Kalibre's parameter sets since the last block, at its start.
        if (anyForProcessor.exchange (false, std::memory_order_acq_rel))   // thousands of them, in some: looked through only when one was set
            for (size_t i = 0; i < parameters.size(); ++i)
                if (toProcessor[i].exchange (false, std::memory_order_acq_rel))
                {
                    int32 q = 0;
                    if (auto* queue = inChanges->addParameterData (parameters[i]->info.id, q))
                    {
                        int32 at = 0;
                        queue->addPoint (0, values[i].load (std::memory_order_relaxed), at);
                    }
                }

        processor->process (data);

        // The plug-in's own changes back to Kalibre (and, later, to its window).
        for (int32 i = 0; i < outChanges->getParameterCount(); ++i)
            if (auto* queue = outChanges->getParameterData (i))
            {
                const int32 points = queue->getPointCount();
                int32 offset = 0;
                Vst::ParamValue v = 0;
                if (points > 0 && queue->getPoint (points - 1, offset, v) == kResultOk)
                    if (auto* p = byId (queue->getParameterId()))
                    {
                        p->fromPlugin ((float) v, false);
                        toController[(size_t) p->index].store (true, std::memory_order_release);
                        heard = true;
                    }
            }
        if (heard.exchange (false)) triggerAsyncUpdate();

        midi.clear();
        for (const auto& e : outEvents->events)
            if (auto msg = midiOf (e)) midi.addEvent (msg->getRawData(), msg->getRawDataSize(), e.sampleOffset);
    }

    //==========================================================================
    // Programs: the plug-in's list for its program change parameter.
    int getNumPrograms() const override { return (int) programNames.size(); }
    kf::String getProgramName (int i) const override { return i >= 0 && i < (int) programNames.size() ? programNames[(size_t) i] : kf::String(); }
    int getCurrentProgram() const override
    {
        if (programNames.size() > 0)
            if (auto* p = byId (programParameter)) return kf::largest (0, kf::roundToInt (p->getValue() * (float) ((int) programNames.size() - 1)));
        return 0;
    }
    void setCurrentProgram (int i) override
    {
        if (programNames.empty()) return;
        const auto v = (Vst::ParamValue) i / (Vst::ParamValue) kf::largest (1, (int) programNames.size() - 1);
        if (auto* p = byId (programParameter)) p->setValueNotifyingHost ((float) v);
    }

    //==========================================================================
    // The state as songs have always kept it: XML, "VST3PluginState", the component's and the controller's in base 64.
    std::vector<std::uint8_t> getState() const override
    {
        const kf::messages::MessageThreadLock lock;
        auto* self = const_cast<Instance*> (this);
        self->flushToController();
        kf::XmlElement state ("VST3PluginState");
        auto keep = [&] (auto& object, const char* name)
        {
            auto s = owned (new Stream());
            if (object->getState (s.get()) == kResultTrue)
                state.createNewChildElement (name)->addTextElement (kf::base64::blockToText (s->bytes.data(), s->bytes.size()));
        };
        keep (self->component, "IComponent");
        keep (self->controller, "IEditController");
        const auto bytes = kf::xml::toBinary (state);
        return { bytes.begin(), bytes.end() };
    }
    void setState (const std::uint8_t* data, std::size_t size) override
    {
        const kf::messages::MessageThreadLock lock;
        flushToController();
        auto head = kf::xml::fromBinary (data, size);
        if (head == nullptr) return;
        auto streamOf = [&] (const char* name) -> IPtr<Stream>
        {
            auto* e = head->getChildByName (name);
            std::string m;
            if (e == nullptr || ! kf::base64::blockFromText (e->getAllSubText(), m)) return {};
            auto s = owned (new Stream());
            s->bytes.assign (m.begin(), m.end());
            return s;
        };
        auto componentState = streamOf ("IComponent");
        if (componentState != nullptr)
        {
            component->setState (componentState.get());
            componentState->pos = 0;
            controller->setComponentState (componentState.get());
            resetParameters();
        }
        if (auto controllerState = streamOf ("IEditController")) controller->setState (controllerState.get());
    }

    //==========================================================================
    // From its controller (Handler), on whichever thread the plug-in calls.
    tresult beginGesture (Vst::ParamID id) { if (auto* p = byId (id)) { p->beginChangeGesture(); return kResultTrue; } return kResultFalse; }
    tresult endGesture (Vst::ParamID id) { if (auto* p = byId (id)) { p->endChangeGesture(); return kResultTrue; } return kResultFalse; }
    // Turned in its own window: to the processor, Kalibre told, and the controller
    // set if it hasn't set itself.
    tresult edited (Vst::ParamID id, Vst::ParamValue v)
    {
        auto* p = byId (id);
        if (p == nullptr) return kResultFalse;
        p->fromPlugin ((float) v, true);
        if (controller->getParamNormalized (id) != v) return controller->setParamNormalized (id, v);
        return kResultTrue;
    }
    // Asked for on any thread; done on the message thread.
    void restart (int32 flags)
    {
        if (flags == 0) return;
        restarts.fetch_or (flags);
        if (kf::messages::isThisTheMessageThread()) restartNow();
        else triggerAsyncUpdate();
    }
    void restartNow()
    {
        const auto flags = restarts.exchange (0);
        if (flags == 0) return;
        if ((flags & Vst::kReloadComponent) != 0) reset();
        if ((flags & Vst::kIoChanged) != 0)
        {
            const auto rate = getSampleRate();
            const auto block = getBlockSize();
            releaseResources();
            prepareToPlay (rate >= 8000 ? rate : 44100.0, block > 0 ? block : 1024);
        }
        if ((flags & Vst::kLatencyChanged) != 0) setLatencySamples (kf::largest (0, (int) processor->getLatencySamples()));
        if ((flags & Vst::kMidiCCAssignmentChanged) != 0) mapMidi();
        if ((flags & Vst::kNoteExpressionChanged) != 0) mapExpression();
        if ((flags & Vst::kParamValuesChanged) != 0) resetParameters();
        if ((flags & Vst::kParamTitlesChanged) != 0)
            for (auto* p : parameters) { controller->getParameterInfo (p->index, p->info); p->retitle(); }
        tellStateChanged (Changed::parameterInfo);
    }
    void dirty() { tellStateChanged (Changed::settings); }
    void programsChanged() { namePrograms(); }

    Parameter* byId (Vst::ParamID id) const
    {
        auto it = idToIndex.find (id);
        return it != idToIndex.end() ? parameters[(size_t) it->second] : nullptr;
    }

private:
    friend struct Handler;
    kf::plugins::Description description;
    IPtr<HostApplication> host;
    IPtr<Vst::IComponent> component;
    kf::String className;   // the audio class chosen, by its name (its ARA factory is found by it)
   #if KALIBRE_HOSTS_ARA
    ARA::IMainFactory* araMain = nullptr;
   #endif
    IPtr<Vst::IEditController> controller;
    IPtr<Vst::IAudioProcessor> processor;
    IPtr<Vst::IConnectionPoint> componentPoint, controllerPoint;
    IPtr<Vst::IUnitInfo> unitInfo;
    IPtr<Vst::IMidiMapping> midiMapping;
    IPtr<Handler> handler;
    const bool single;
    bool active = false, lastWasBypassed = false;
    Parameter* bypass = nullptr;

    std::vector<Parameter*> parameters;
    std::map<Vst::ParamID, int> idToIndex;
    std::unique_ptr<std::atomic<float>[]> values;
    std::atomic<bool> anyForProcessor { true };   // one of toProcessor is set
    void forProcessor() noexcept { anyForProcessor.store (true, std::memory_order_release); wake(); }
    std::unique_ptr<std::atomic<bool>[]> toProcessor, toController;
    std::atomic<bool> heard { false };
    std::vector<kf::String> programNames;
    Layout busLayout;                           // its buses as it gives them (names, channels, on at first)
    std::array<std::vector<int>, 2> lastOn;     // each bus's channels when last on
    Vst::ParamID programParameter = Vst::kNoParamId;
    // Controller numbers the plug-in maps to parameters, by channel (0..15) and number (0..129).
    std::array<std::array<Vst::ParamID, Vst::kCountCtrlNumber>, 16> midiMap {};
    std::atomic<bool> takesTuning { false };   // a note's own (0208): told as VST3's note expression
    std::atomic<Vst::NoteExpressionTypeID> pressureType { Vst::kInvalidTypeID }, slideType { Vst::kInvalidTypeID };
    bool wasExpressive = false;
    kf::midi::PerNote perNote;   // the audio thread's

    IPtr<Changes> inChanges = owned (new Changes()), outChanges = owned (new Changes());
    IPtr<Events> inEvents = owned (new Events()), outEvents = owned (new Events());
    Vst::ProcessContext timing {};
    std::array<std::vector<float*>, 2> pointers;
    std::array<std::vector<Vst::AudioBusBuffers>, 2> busBuffers;

    Instance (const kf::plugins::Description& d, IPtr<HostApplication> h, IPtr<Vst::IComponent> c, IPtr<Vst::IEditController> e,
              IPtr<Vst::IAudioProcessor> p, bool isSingle)
        : description (d), host (std::move (h)), component (std::move (c)),
          controller (std::move (e)), processor (std::move (p)), single (isSingle)
    {
        ++modules().open;
        busLayout = layoutOf (component, processor);
        for (const bool in : { true, false })
        {
            auto& last = lastOn[in ? 0 : 1];
            last.push_back (in ? busLayout.inputs : busLayout.outputs);
            for (auto& b : in ? busLayout.moreInputs : busLayout.moreOutputs) last.push_back (b.channels);
            if ((in ? busLayout.inputs : busLayout.outputs) == 0 && (in ? busLayout.moreInputs : busLayout.moreOutputs).empty()) last.clear();
        }
        // Its buses as they are at first, until its holder says (each on at first, or not).
        {
            std::vector<int> in, out;
            for (const bool isIn : { true, false })
            {
                auto& to = isIn ? in : out;
                const auto main = isIn ? busLayout.inputs : busLayout.outputs;
                if (main > 0) to.push_back ((isIn ? busLayout.inputOnAtFirst : busLayout.outputOnAtFirst) ? main : 0);
                for (auto& b : isIn ? busLayout.moreInputs : busLayout.moreOutputs) to.push_back (b.onAtFirst ? b.channels : 0);
            }
            setBuses (std::move (in), std::move (out));
        }
        handler = owned (new Handler (*this));
        controller->setComponentHandler (handler.get());
        unitInfo = query<Vst::IUnitInfo> (component.get(), Vst::IUnitInfo_iid);
        if (unitInfo == nullptr) unitInfo = query<Vst::IUnitInfo> (controller.get(), Vst::IUnitInfo_iid);
        midiMapping = query<Vst::IMidiMapping> (component.get(), Vst::IMidiMapping_iid);
        if (midiMapping == nullptr) midiMapping = query<Vst::IMidiMapping> (controller.get(), Vst::IMidiMapping_iid);
        // Joined (each told of the other).
        componentPoint = query<Vst::IConnectionPoint> (component.get(), Vst::IConnectionPoint_iid);
        controllerPoint = query<Vst::IConnectionPoint> (controller.get(), Vst::IConnectionPoint_iid);
        if (componentPoint != nullptr && controllerPoint != nullptr)
        {
            componentPoint->connect (controllerPoint.get());
            controllerPoint->connect (componentPoint.get());
        }
        makeParameters();
        // The controller told the component's state.
        {
            auto s = owned (new Stream());
            if (component->getState (s.get()) == kResultTrue)
            {
                s->pos = 0;
                controller->setComponentState (s.get());
                resetParameters();
            }
        }
        namePrograms();
        // Set up once, before it's prepared.
        eventBuses (true);
        Vst::ProcessSetup setup { Vst::kRealtime, Vst::kSample32, 1024, 44100.0 };
        processor->setupProcessing (setup);
        mapBuses();
        setRateAndBlockSize (44100.0, 1024);
        mapMidi();
        mapExpression();
        setLatencySamples (kf::largest (0, (int) processor->getLatencySamples()));
    }

    // Its buses: the first each way its main one.
    static Layout layoutOf (IPtr<Vst::IComponent>& c, IPtr<Vst::IAudioProcessor>& p)
    {
        Layout l;
        l.inputs = l.outputs = 0;
        const bool noneOn = noOutputOn (*c);
        for (const bool in : { true, false })
        {
            const auto dir = in ? Vst::kInput : Vst::kOutput;
            bool first = true;
            for (int32 i = 0, n = c->getBusCount (Vst::kAudio, dir); i < n; ++i)
            {
                Vst::BusInfo info {};
                if (c->getBusInfo (Vst::kAudio, dir, i, info) != kResultOk) continue;
                int channels = info.channelCount;
                Vst::SpeakerArrangement a = 0;
                if (p != nullptr && p->getBusArrangement (dir, i, a) == kResultOk)
                    if (auto set = channelSetOf (a)) channels = set->size();
                const auto name = text (info.name);
                const bool on = (info.flags & Vst::BusInfo::kDefaultActive) != 0 || (i == 0 && noneOn);
                if (first)
                {
                    (in ? l.inputs : l.outputs) = channels;
                    (in ? l.inputName : l.outputName) = name;
                    (in ? l.inputOnAtFirst : l.outputOnAtFirst) = on;
                    first = false;
                }
                else (in ? l.moreInputs : l.moreOutputs).push_back ({ name, channels, on });
            }
        }
        return l;
    }

    int busCount (bool in) const noexcept { return (int) lastOn[in ? 0 : 1].size(); }
    int channelsIn() const noexcept { int n = 0; for (auto c : inputBuses()) n += c; return n; }
    // Each bus's channels while on, kept for when it's off.
    void rememberOn()
    {
        for (const bool in : { true, false })
        {
            const auto& now = in ? inputBuses() : outputBuses();
            auto& last = lastOn[in ? 0 : 1];
            for (size_t i = 0; i < now.size() && i < last.size(); ++i)
                if (now[i] > 0) last[i] = now[i];
        }
    }
    static ChannelSet setOfCount (int n)
    {
        return n == 0 ? ChannelSet::disabled() : n == 1 ? ChannelSet::mono() : n == 2 ? ChannelSet::stereo() : ChannelSet::discreteChannels (n);
    }

    void makeParameters()
    {
        const int n = kf::largest (0, (int) controller->getParameterCount());
        values.reset (new std::atomic<float>[(size_t) n]);
        toProcessor.reset (new std::atomic<bool>[(size_t) n]);
        toController.reset (new std::atomic<bool>[(size_t) n]);
        // In the plug-in's own groups (its units), each group placed where its first
        // parameter is: the order Kalibre sees them in.
        kf::plugins::ParameterGroup tree;
        std::map<Vst::UnitID, Vst::UnitInfo> units;
        std::map<Vst::UnitID, kf::plugins::ParameterGroup*> groups { { Vst::kRootUnitId, &tree } };
        if (unitInfo != nullptr)
            for (int32 i = 1, count = unitInfo->getUnitCount(); i < count; ++i)
            {
                Vst::UnitInfo u {};
                unitInfo->getUnitInfo (i, u);
                units[u.id] = u;
            }
        std::function<kf::plugins::ParameterGroup* (Vst::UnitID)> groupFor = [&] (Vst::UnitID id) -> kf::plugins::ParameterGroup*
        {
            if (auto g = groups.find (id); g != groups.end()) return g->second;
            auto u = units.find (id);
            if (u == units.end()) return groups[Vst::kRootUnitId];
            auto* group = &groupFor (u->second.parentUnitId)->addGroup (kf::String (u->first), text (u->second.name), {});
            groups[u->first] = group;
            return group;
        };
        for (int i = 0; i < n; ++i)
        {
            Vst::ParameterInfo info {};
            controller->getParameterInfo (i, info);
            values[(size_t) i] = (float) controller->getParamNormalized (info.id);
            toProcessor[(size_t) i] = false;
            toController[(size_t) i] = false;
            auto* p = new Parameter (*this, i, info);
            parameters.push_back (p);
            idToIndex[info.id] = i;
            if ((info.flags & Vst::ParameterInfo::kIsProgramChange) != 0) programParameter = info.id;
            if ((info.flags & Vst::ParameterInfo::kIsBypass) != 0) bypass = p;
            groupFor (info.unitId)->add (std::unique_ptr<kf::audio::Parameter> (p));
        }
        setParameterTree (std::move (tree));
        inChanges->makeRoom (n + 16);
        outChanges->makeRoom (n + 16);
    }

    void resetParameters()
    {
        for (auto* p : parameters) p->fromPlugin ((float) controller->getParamNormalized (p->info.id), false);
    }

    void namePrograms()
    {
        programNames.clear();
        if (unitInfo == nullptr || programParameter == Vst::kNoParamId) return;
        auto* p = byId (programParameter);
        Vst::ProgramListID list = Vst::kNoProgramListId;
        for (int32 i = 0, n = unitInfo->getUnitCount(); i < n; ++i)
        {
            Vst::UnitInfo u {};
            if (unitInfo->getUnitInfo (i, u) == kResultOk && u.id == p->info.unitId) { list = u.programListId; break; }
        }
        for (int32 i = 0, n = unitInfo->getProgramListCount(); i < n; ++i)
        {
            Vst::ProgramListInfo info {};
            if (unitInfo->getProgramListInfo (i, info) != kResultOk || (list != Vst::kNoProgramListId && info.id != list)) continue;
            for (int32 k = 0; k < info.programCount; ++k)
            {
                Vst::String128 name {};
                unitInfo->getProgramName (info.id, k, name);
                programNames.push_back (text (name));
            }
            break;
        }
    }

    void mapMidi()
    {
        for (auto& channel : midiMap) channel.fill (Vst::kNoParamId);
        if (midiMapping == nullptr) return;
        for (int16 ch = 0; ch < 16; ++ch)
            for (Vst::CtrlNumber c = 0; c < Vst::kCountCtrlNumber; ++c)
            {
                Vst::ParamID id = Vst::kNoParamId;
                if (midiMapping->getMidiControllerAssignment (0, ch, c, id) == kResultTrue) midiMap[(size_t) ch][(size_t) c] = id;
            }
    }

    // What of a note's own it takes (0208): its tuning, without which it's given MPE as it is; and
    // which of its kinds pressing a key and sliding along it are, as it says itself, or by VST3's own.
    void mapExpression()
    {
        bool tuning = false, brightness = false;
        Vst::NoteExpressionTypeID pressure = Vst::kInvalidTypeID, slide = Vst::kInvalidTypeID;
        const auto kinds = query<Vst::INoteExpressionController> (controller.get(), Vst::INoteExpressionController_iid);
        const auto ways = query<Vst::INoteExpressionPhysicalUIMapping> (controller.get(), Vst::INoteExpressionPhysicalUIMapping_iid);
        // Asked of a note's own channel; some answer only for the first.
        for (const int16 channel : { (int16) 1, (int16) 0 })
        {
            const int32 count = kinds != nullptr ? kinds->getNoteExpressionCount (0, channel) : 0;
            if (count <= 0) continue;
            for (int32 i = 0; i < count; ++i)
            {
                Vst::NoteExpressionTypeInfo info {};
                if (kinds->getNoteExpressionInfo (0, channel, i, info) != kResultOk) continue;
                tuning = tuning || info.typeId == Vst::kTuningTypeID;
                brightness = brightness || info.typeId == Vst::kBrightnessTypeID;
            }
            Vst::PhysicalUIMap map[] { { Vst::kPUIYMovement, Vst::kInvalidTypeID }, { Vst::kPUIPressure, Vst::kInvalidTypeID } };
            Vst::PhysicalUIMapList list { 2, map };
            if (ways != nullptr && ways->getPhysicalUIMapping (0, channel, list) == kResultTrue)
            {
                slide = map[0].noteExpressionTypeID;
                pressure = map[1].noteExpressionTypeID;
            }
            break;
        }
        if (slide == Vst::kInvalidTypeID && brightness) slide = Vst::kBrightnessTypeID;
        pressureType.store (pressure, std::memory_order_relaxed);
        slideType.store (slide, std::memory_order_relaxed);
        takesTuning.store (tuning, std::memory_order_relaxed);
    }

    // A note, or a move of one note, as VST3's own event.
    void express (const kf::midi::PerNote::Event& e, int sample)
    {
        using What = kf::midi::PerNote::What;
        Vst::Event out {};
        out.sampleOffset = sample;
        const auto move = [&out, &e] (Vst::NoteExpressionTypeID type, double value)
        {
            out.type = Vst::Event::kNoteExpressionValueEvent;
            out.noteExpressionValue.typeId = type;
            out.noteExpressionValue.noteId = e.note;
            out.noteExpressionValue.value = kf::limit (0.0, 1.0, value);
        };
        switch (e.what)
        {
            case What::noteOn:
                out.type = Vst::Event::kNoteOnEvent;
                out.noteOn.channel = (int16) e.channel;
                out.noteOn.pitch = (int16) e.key;
                out.noteOn.velocity = (float) e.value;
                out.noteOn.noteId = e.note;
                break;
            case What::noteOff:
                out.type = Vst::Event::kNoteOffEvent;
                out.noteOff.channel = (int16) e.channel;
                out.noteOff.pitch = (int16) e.key;
                out.noteOff.velocity = (float) e.value;
                out.noteOff.noteId = e.note;
                break;
            case What::bend: move (Vst::kTuningTypeID, 0.5 + e.value / 240.0); break;   // ten octaves each way
            case What::slide: move (slideType.load (std::memory_order_relaxed), e.value); break;
            case What::pressure:
                if (const auto type = pressureType.load (std::memory_order_relaxed); type != Vst::kInvalidTypeID) { move (type, e.value); break; }
                out.type = Vst::Event::kPolyPressureEvent;   // no kind of its own for it: the key's pressure
                out.polyPressure.channel = (int16) e.channel;
                out.polyPressure.pitch = (int16) e.key;
                out.polyPressure.pressure = (float) e.value;
                out.polyPressure.noteId = e.note;
                break;
        }
        inEvents->addEvent (out);
    }

    void eventBuses (bool on)
    {
        for (const auto dir : { Vst::kInput, Vst::kOutput })
            for (int32 i = 0, n = component->getBusCount (Vst::kEvent, dir); i < n; ++i)
                component->activateBus (Vst::kEvent, dir, i, on ? 1 : 0);
    }

    void deactivate()
    {
        if (! active) return;
        active = false;
        processor->setProcessing (false);
        component->setActive (false);
        eventBuses (false);
    }

    // The arrangements: a bus turned off keeps its last layout.
    bool arrange (const std::vector<int>& in, const std::vector<int>& out) const
    {
        std::array<std::vector<Vst::SpeakerArrangement>, 2> arr;
        for (const bool isIn : { true, false })
        {
            const auto& wanted = isIn ? in : out;
            for (int i = 0; i < busCount (isIn); ++i)
            {
                int n = i < (int) wanted.size() ? wanted[(size_t) i] : 0;
                if (n == 0) n = lastOn[isIn ? 0 : 1][(size_t) i];
                auto a = arrangementOf (setOfCount (n));
                if (! a) return false;
                arr[isIn ? 0 : 1].push_back (*a);
            }
        }
        Vst::SpeakerArrangement none = 0;
        return processor->setBusArrangements (arr[0].empty() ? &none : arr[0].data(), (int32) arr[0].size(),
                                              arr[1].empty() ? &none : arr[1].data(), (int32) arr[1].size()) == kResultTrue;
    }

    bool tryLayout (const std::vector<int>& in, const std::vector<int>& out) const
    {
        for (const bool isIn : { true, false })
        {
            const auto& wanted = isIn ? in : out;
            for (int i = 0; i < busCount (isIn); ++i)
            {
                const bool on = i < (int) wanted.size() && wanted[(size_t) i] > 0;
                if (component->activateBus (Vst::kAudio, isIn ? Vst::kInput : Vst::kOutput, i, on ? 1 : 0) != kResultOk) return false;
            }
        }
        return arrange (in, out);
    }

    // Room for each bus's channel pointers, made off the audio thread.
    void mapBuses()
    {
        for (const bool in : { true, false })
        {
            auto& p = pointers[in ? 0 : 1];
            auto& b = busBuffers[in ? 0 : 1];
            int total = 0;
            for (auto n : lastOn[in ? 0 : 1]) total += n;
            p.assign ((size_t) kf::largest (1, total), nullptr);
            b.assign ((size_t) busCount (in), Vst::AudioBusBuffers {});
        }
    }

    // Each bus's channels in Kalibre's buffer, in place: an
    // enabled bus's channels follow the one before's; one turned off is its last
    // layout's count of null channels, marked silent.
    Vst::AudioBusBuffers* buses (bool in, kf::audio::Buffer<float>& buffer)
    {
        auto& p = pointers[in ? 0 : 1];
        auto& b = busBuffers[in ? 0 : 1];
        int channel = 0;
        size_t at = 0;
        for (int i = 0; i < busCount (in) && i < (int) b.size(); ++i)
        {
            const int now = busChannels (in, i);
            const bool on = now > 0;
            const int count = on ? now : lastOn[in ? 0 : 1][(size_t) i];
            auto& vb = b[(size_t) i];
            vb.numChannels = count;
            vb.silenceFlags = on ? 0 : std::numeric_limits<uint64>::max();
            vb.channelBuffers32 = p.data() + at;
            for (int c = 0; c < count && at < p.size(); ++c)
                p[at++] = on && channel + c < buffer.getNumChannels() ? buffer.getWritePointer (channel + c) : nullptr;
            if (on) channel += count;
        }
        return b.empty() ? nullptr : b.data();
    }

    // Where the song is, each part only when Kalibre's play head knows it.
    // (Kalibre's transport gives no frame rate or edit origin, so no SMPTE time, as before.)
    void context (double rate)
    {
        timing = {};
        timing.sampleRate = rate;
        auto* head = getPlayHead();
        const auto pos = head != nullptr ? head->getPosition() : std::optional<kf::audio::Position>();
        if (! pos) return;
        using C = Vst::ProcessContext;
        if (pos->samples) timing.projectTimeSamples = *pos->samples;
        if (pos->bpm) { timing.state |= C::kTempoValid; timing.tempo = *pos->bpm; }
        if (pos->loop) { timing.state |= C::kCycleValid; timing.cycleStartMusic = pos->loop->ppqStart; timing.cycleEndMusic = pos->loop->ppqEnd; }
        if (pos->metre) { timing.state |= C::kTimeSigValid; timing.timeSigNumerator = pos->metre->numerator; timing.timeSigDenominator = pos->metre->denominator; }
        if (pos->ppq) { timing.state |= C::kProjectTimeMusicValid; timing.projectTimeMusic = *pos->ppq; }
        if (pos->barStartPpq) { timing.state |= C::kBarPositionValid; timing.barPositionMusic = *pos->barStartPpq; }
        if (pos->hostTimeNs) { timing.state |= C::kSystemTimeValid; timing.systemTime = (int64) *pos->hostTimeNs; }
        if (pos->playing) timing.state |= C::kPlaying;
        if (pos->recording) timing.state |= C::kRecording;
        if (pos->looping) timing.state |= C::kCycleActive;
    }

    //==========================================================================
    // MIDI to and from the plug-in's events. Kalibre's channels are 1 to 16, VST3's 0 to
    // 15; notes and values are kept to 0 to 127; a velocity or pressure is 0 to 1 in VST3,
    // and back in MIDI the nearest of 0 to 127.
    static int16 vstChannel (int channel) { return (int16) kf::limit (0, 15, channel - 1); }
    static int midiChannel (int vst) { return kf::limit (1, 16, vst + 1); }
    static int16 sevenBits (int v) { return (int16) kf::limit (0, 127, v); }
    static float toUnit (int v) { return kf::limit (0.0f, 1.0f, (float) v / 127.0f); }
    static uint8 fromUnit (float u) { return (uint8) kf::roundToInt (kf::limit (0.0f, 127.0f, u * 127.0f)); }

    // A controller, pitch bend or channel pressure never goes as an event: as a
    // parameter's change if the plug-in maps it to one, else not at all.
    bool mapped (const kf::midi::Message& msg, int sample)
    {
        Vst::CtrlNumber number = 0;
        double value = 0;
        if (msg.isController()) { number = (Vst::CtrlNumber) msg.getControllerNumber(); value = msg.getControllerValue() / 127.0; }
        else if (msg.isPitchWheel()) { number = Vst::kPitchBend; value = msg.getPitchWheelValue() / 16383.0; }
        else if (msg.isChannelPressure()) { number = Vst::kAfterTouch; value = msg.getChannelPressureValue() / 127.0; }
        else return false;
        const auto id = midiMap[(size_t) vstChannel (msg.getChannel())][(size_t) number];
        if (id != Vst::kNoParamId)
        {
            int32 q = 0, at = 0;
            if (auto* queue = inChanges->addParameterData (id, q)) queue->addPoint (sample, (float) value, at);
            if (auto* p = byId (id)) p->fromPlugin ((float) value, false);
        }
        return true;
    }

    // A message as the event the plug-in is given, by its status byte; none for what VST3
    // has no event for (clock, song position and the like).
    static std::optional<Vst::Event> eventOf (const kf::midi::Message& msg, const uint8* raw)
    {
        const auto* d = msg.getRawData();
        const int status = d[0];
        Vst::Event e {};
        const auto legacy = [&e, &msg] (int number, int value, int value2)
        {
            // The old way to send what VST3 has no event of its own for: as a "CC out".
            e.type = Vst::Event::kLegacyMIDICCOutEvent;
            e.midiCCOut.controlNumber = (uint8) number;
            e.midiCCOut.channel = (int8) vstChannel (msg.getChannel());
            e.midiCCOut.value = (int8) value;
            e.midiCCOut.value2 = (int8) value2;
            return std::optional<Vst::Event> (e);
        };
        if (status == 0xf0)   // system exclusive: the whole message, F0 to F7
        {
            e.type = Vst::Event::kDataEvent;
            e.data.type = Vst::DataEvent::kMidiSysEx;
            e.data.bytes = raw;
            e.data.size = (uint32) msg.getRawDataSize();
            return e;
        }
        if (status == 0xf1) return legacy (Vst::kCtrlQuarterFrame, d[1] & 0x0f, 0);   // the value, not its piece's number
        if (status >= 0xf0) return {};
        const int16 channel = vstChannel ((status & 0x0f) + 1);
        switch (status & 0xf0)
        {
            case 0x90:
                if (d[2] != 0)
                {
                    e.type = Vst::Event::kNoteOnEvent;
                    e.noteOn.channel = channel;
                    e.noteOn.pitch = sevenBits (d[1]);
                    e.noteOn.velocity = toUnit (d[2]);
                    e.noteOn.noteId = -1;
                    return e;
                }
                [[fallthrough]];   // a note-on at velocity 0 is a note-off
            case 0x80:
                e.type = Vst::Event::kNoteOffEvent;
                e.noteOff.channel = channel;
                e.noteOff.pitch = sevenBits (d[1]);
                e.noteOff.velocity = toUnit (d[2]);
                e.noteOff.noteId = -1;
                return e;
            case 0xa0:
                e.type = Vst::Event::kPolyPressureEvent;
                e.polyPressure.channel = channel;
                e.polyPressure.pitch = sevenBits (d[1]);
                e.polyPressure.pressure = toUnit (d[2]);
                e.polyPressure.noteId = -1;
                return e;
            case 0xb0: return legacy (d[1], d[2], 0);
            case 0xc0: return legacy (Vst::kCtrlProgramChange, d[1], 0);
            case 0xd0: return legacy (Vst::kAfterTouch, d[1], 0);
            case 0xe0:
            {
                const int bend = d[1] | (d[2] << 7);   // its low seven bits, then its high
                return legacy (Vst::kPitchBend, bend & 0x7f, (bend >> 7) & 0x7f);
            }
            default: return {};
        }
    }

    // An event the plug-in sent, as a message; none for one MIDI can't carry.
    static std::optional<kf::midi::Message> midiOf (const Vst::Event& e)
    {
        using M = kf::midi::Message;
        if (e.type == Vst::Event::kNoteOnEvent)
            return M::noteOn (midiChannel (e.noteOn.channel), sevenBits (e.noteOn.pitch), fromUnit (e.noteOn.velocity));
        if (e.type == Vst::Event::kNoteOffEvent)
            return M::noteOff (midiChannel (e.noteOff.channel), sevenBits (e.noteOff.pitch), fromUnit (e.noteOff.velocity));
        if (e.type == Vst::Event::kPolyPressureEvent)
            return M::aftertouchChange (midiChannel (e.polyPressure.channel), sevenBits (e.polyPressure.pitch), fromUnit (e.polyPressure.pressure));
        if (e.type == Vst::Event::kDataEvent)
        {
            // A whole system exclusive message (F0 ... F7), whatever kind of data it says it is.
            const auto* b = e.data.bytes;
            const auto n = e.data.size;
            if (b == nullptr || n < 2 || b[0] != 0xf0 || b[n - 1] != 0xf7) return {};
            return M::createSysExMessage (b + 1, (int) n - 2);
        }
        if (e.type != Vst::Event::kLegacyMIDICCOutEvent) return {};
        const auto& cc = e.midiCCOut;
        const int channel = midiChannel (cc.channel);
        const int value = sevenBits (cc.value), value2 = sevenBits (cc.value2);
        if (cc.controlNumber < 128) return M::controllerEvent (channel, cc.controlNumber, value);
        if (cc.controlNumber == Vst::kAfterTouch) return M::channelPressureChange (channel, value);
        if (cc.controlNumber == Vst::kPitchBend) return M::pitchWheel (channel, (cc.value & 0x7f) | ((cc.value2 & 0x7f) << 7));
        if (cc.controlNumber == Vst::kCtrlProgramChange) return M::programChange (channel, value);
        if (cc.controlNumber == Vst::kCtrlQuarterFrame) return M::quarterFrame (value >> 4, cc.value & 0x0f);
        if (cc.controlNumber == Vst::kCtrlPolyPressure) return M::aftertouchChange (channel, value, value2);
        return {};
    }

    //==========================================================================
    // Kalibre's sets told to the controller, and the plug-in's own told to Kalibre, on the message thread.
    void flushToController()
    {
        for (size_t i = 0; i < parameters.size(); ++i)
            if (toController[i].exchange (false, std::memory_order_acq_rel))
                controller->setParamNormalized (parameters[i]->info.id, values[i].load (std::memory_order_relaxed));
    }
    void handleAsyncUpdate() override
    {
        flushToController();
        restartNow();
    }
    std::atomic<int32> restarts { 0 };
};

//==============================================================================
#if KF_LINUX || KF_BSD
// What a plug-in's window on Linux asks of the host: its files watched and its
// timers run on Kalibre's message thread.
class RunLoop : public Linux::IRunLoop
{
public:
    tresult PLUGIN_API registerEventHandler (Linux::IEventHandler* handler, Linux::FileDescriptor fd) override
    {
        if (handler == nullptr) return kInvalidArgument;
        auto& handlers = (*map)[fd];
        if (handlers.empty())
            kf::messages::watchFile (fd, [weak = std::weak_ptr<Map> (map)] (int descriptor)
            {
                if (auto strong = weak.lock())
                    if (auto it = strong->find (descriptor); it != strong->end())
                        for (auto* h : std::vector<Linux::IEventHandler*> (it->second)) h->onFDIsSet (descriptor);
                return true;
            });
        handlers.push_back (handler);
        return kResultTrue;
    }
    tresult PLUGIN_API unregisterEventHandler (Linux::IEventHandler* handler) override
    {
        if (handler == nullptr) return kInvalidArgument;
        for (auto it = map->begin(); it != map->end();)
        {
            auto& handlers = it->second;
            handlers.erase (std::remove (handlers.begin(), handlers.end(), handler), handlers.end());
            if (handlers.empty()) { kf::messages::unwatchFile (it->first); it = map->erase (it); }
            else ++it;
        }
        return kResultTrue;
    }
    tresult PLUGIN_API registerTimer (Linux::ITimerHandler* handler, Linux::TimerInterval ms) override
    {
        if (handler == nullptr || ms <= 0) return kInvalidArgument;
        timers.emplace_back (handler, (int) ms);
        return kResultTrue;
    }
    tresult PLUGIN_API unregisterTimer (Linux::ITimerHandler* handler) override
    {
        for (auto it = timers.begin(); it != timers.end(); ++it)
            if (it->handler == handler) { timers.erase (it); return kResultTrue; }
        return kInvalidArgument;
    }
    ~RunLoop()
    {
        for (auto& [fd, handlers] : *map) kf::messages::unwatchFile (fd);
    }

private:
    struct Every final : private kf::Timer
    {
        Linux::ITimerHandler* handler;
        Every (Linux::ITimerHandler* h, int ms) : handler (h) { startTimer (ms); }
        ~Every() override { stopTimer(); }
        void timerCallback() override { handler->onTimer(); }
    };
    using Map = std::unordered_map<Linux::FileDescriptor, std::vector<Linux::IEventHandler*>>;
    std::shared_ptr<Map> map = std::make_shared<Map>();
    std::list<Every> timers;
};
#else
class RunLoop {};
#endif

//==============================================================================
// The plug-in's own window (0199 layer 4): its view given the view Kalibre made
// for it (kf::ui::NativeChild: an NSView, an HWND, an X11 window), which
// Kalibre's window puts where it shows it; sized in the plug-in's own pixels.
class OwnView final : public kf::plugins::PluginView, public IPlugFrame, public RunLoop
{
public:
    explicit OwnView (IPtr<IPlugView> v) : view (std::move (v))
    {
        view->setFrame (this);
        scale = query<IPlugViewContentScaleSupport> (view.get(), IPlugViewContentScaleSupport_iid);
        canResize = view->canResize() == kResultTrue;
        fitToPlugin (false);
        area().onFirstPlaced = [this] { attach(); };   // attached once it's in a window, drawn at its scale from the first
    }
    ~OwnView() override
    {
        area().onFirstPlaced = nullptr;
        if (attached) view->removed();   // while its view is still where it was (0186)
        view->setFrame (nullptr);
        scale = nullptr;
        view = nullptr;
    }

    // Kalibre owns it; the plug-in only borrows it.
    uint32 PLUGIN_API addRef() override { return ++refs; }
    uint32 PLUGIN_API release() override { return --refs; }
    tresult PLUGIN_API queryInterface (const TUID iid, void** obj) override
    {
        if (same (iid, FUnknown_iid) || same (iid, IPlugFrame_iid)) { *obj = static_cast<IPlugFrame*> (this); addRef(); return kResultOk; }
       #if KF_LINUX || KF_BSD
        if (same (iid, Linux::IRunLoop_iid)) { *obj = static_cast<Linux::IRunLoop*> (this); addRef(); return kResultOk; }
       #endif
        *obj = nullptr;
        return kNoInterface;
    }

    int width() const override { return w; }
    int height() const override { return h; }
    bool resizable() const override { return canResize; }
    void allowed (int& width, int& height) override
    {
        const auto wanted = toPlugin (width, height);
        auto ok = wanted;
        if (canResize) view->checkSizeConstraint (&ok);
        else view->getSize (&ok);
        if (ok.getWidth() != wanted.getWidth() || ok.getHeight() != wanted.getHeight()) toPoints (ok, width, height);
    }
    // Made this size by Kalibre: within what it allows, told it.
    void resize (int width, int height) override
    {
        if (inResize) return;
        if (! canResize)   // it keeps its own: whoever asked for another is told
        {
            fitToPlugin (false);
            if (w != width || h != height) tell();
            return;
        }
        w = width;
        h = height;
        const auto wanted = toPlugin (w, h);
        auto ok = wanted;
        view->checkSizeConstraint (&ok);
        if (ok.getWidth() != wanted.getWidth() || ok.getHeight() != wanted.getHeight())
        {
            const kf::ScopedValueSetter<bool> resizing (inResize, true);
            toPoints (ok, w, h);
            tell();
        }
        view->onSize (&ok);
    }
    bool setScale (float s) override
    {
        userScale = s;
        contentScale();
        fitToPlugin (true);
        return true;
    }
    void wheel (float dy) override { view->onWheel (dy); }
    void focus (bool on) override { view->onFocus (on); }

    // The plug-in asking for another size.
    tresult PLUGIN_API resizeView (IPlugView* from, ViewRect* size) override
    {
        if (from == nullptr || size == nullptr || from != view.get()) return kInvalidArgument;
        int askedW = 0, askedH = 0;
        toPoints (*size, askedW, askedH);
        // Asked again from inside its last ask, as its view was made that size: Melodya, its view
        // stretched with its holder, asked for more each time, until macOS stopped Kalibre.
        if (telling) return kResultFalse;
        if (onlyForBeingShrunk (askedW, askedH)) return kResultFalse;
        const kf::ScopedValueSetter<bool> resizing (inResize, true);
        const auto before = toPlugin (w, h);
        toPoints (*size, w, h);
        tell();
        // Answered with the size it has now, as the standard's workflow asks.
        auto now = toPlugin (w, h);
        if (now.getWidth() != before.getWidth() || now.getHeight() != before.getHeight() || ! inOnSize)
        {
            const kf::ScopedValueSetter<bool> answering (inOnSize, true);
            view->onSize (&now);
        }
        return kResultTrue;
    }

private:
    IPtr<IPlugView> view;
    IPtr<IPlugViewContentScaleSupport> scale;
    std::atomic<uint32> refs { 1 };
    bool attached = false, inResize = false, inOnSize = false, telling = false, canResize = false;
    int w = 10, h = 10;
    float nativeScale = 1.0f, userScale = 1.0f;

    void tell()
    {
        const kf::ScopedValueSetter<bool> now (telling, true);
        if (onResized) onResized (w, h);
    }

    ViewRect toPlugin (int width, int height) const
    {
        const auto s = nativeScale;   // the screen's own scale only
        return { 0, 0, kf::roundToInt ((float) width * s), kf::roundToInt ((float) height * s) };
    }
    void toPoints (const ViewRect& v, int& width, int& height) const
    {
        const auto s = nativeScale;   // the screen's own scale only
        width = kf::largest (10, kf::roundToInt ((float) v.right / s));
        height = kf::largest (10, kf::roundToInt ((float) v.bottom / s));
    }
    void fitToPlugin (bool tellIt)
    {
        ViewRect v {};
        if (view->getSize (&v) != kResultOk || v.right <= v.left || v.bottom <= v.top) return;   // not known yet (Kontakt 8, till it's attached): the size it had
        const int was = w, wasH = h;
        toPoints (v, w, h);
        if (tellIt && (w != was || h != wasH)) tell();
    }

    void attach()
    {
        if (attached || view == nullptr || ! area().inWindow()) return;
        void* parent = area().handle();
        if (parent == nullptr) return;
       #if KF_MAC
        const auto type = kPlatformTypeNSView;
       #elif KF_WINDOWS
        const auto type = kPlatformTypeHWND;
       #else
        const auto type = kPlatformTypeX11EmbedWindowID;
       #endif
        attached = view->attached (parent, type) == kResultOk;
        nativeScale = area().pixelsPerPoint();
        if (scale != nullptr) contentScale();
        else fitToPlugin (true);
    }

    void contentScale()
    {
        if (scale != nullptr) scale->setContentScaleFactor ((IPlugViewContentScaleSupport::ScaleFactor) (nativeScale * userScale));
    }
};

std::unique_ptr<kf::plugins::PluginView> Instance::openView()
{
    auto v = makeView();
    if (v == nullptr) return nullptr;
    windowSeen = true;
    return std::make_unique<OwnView> (std::move (v));
}

tresult PLUGIN_API Handler::beginEdit (Vst::ParamID id) { return owner.beginGesture (id); }
tresult PLUGIN_API Handler::performEdit (Vst::ParamID id, Vst::ParamValue v) { return owner.edited (id, v); }
tresult PLUGIN_API Handler::setDirty (TBool needsSave) { if (needsSave) owner.dirty(); return kResultOk; }

// A plug-in's right-click menu, shown by Kalibre (Steinberg's IContextMenu): only the
// plug-in's own items, a group a submenu (greyed when its start is marked
// so, as the standard's group start always is), at the place in its view it names; the
// chosen one told to its target. An item is found by its tag, not by its place, and a
// tag of 0 is answered as one, as plug-ins have always been told.
struct ContextMenu final : public Counted<Vst::IContextMenu>
{
    Instance& owner;
    explicit ContextMenu (Instance& o) : owner (o) {}
    KALIBRE_VST3_QUERY ({ FUnknown_iid, static_cast<Vst::IContextMenu*> (this) }, { Vst::IContextMenu_iid, static_cast<Vst::IContextMenu*> (this) })

    struct Entry { Item item; IPtr<Vst::IContextMenuTarget> target; };
    std::vector<Entry> items;
    static constexpr int zeroTag = 0x7fffffff;
    static bool has (int32 flags, int32 flag) { return (flags & flag) == flag; }

    int32 PLUGIN_API getItemCount() override { return (int32) items.size(); }
    tresult PLUGIN_API addItem (const Item& item, Vst::IContextMenuTarget* target) override
    {
        items.push_back ({ item, IPtr<Vst::IContextMenuTarget> (target) });
        return kResultOk;
    }
    tresult PLUGIN_API removeItem (const Item& gone, Vst::IContextMenuTarget* target) override
    {
        items.erase (std::remove_if (items.begin(), items.end(), [&] (const Entry& e) { return e.item.tag == gone.tag && e.target.get() == target; }), items.end());
        return kResultOk;
    }
    tresult PLUGIN_API getItem (int32 tag, Item& result, Vst::IContextMenuTarget** target) override
    {
        for (auto& e : items)
            if (e.item.tag == tag)
            {
                result = e.item;
                if (target != nullptr) *target = e.target.get();
                return kResultTrue;
            }
        result = {};
        return kResultFalse;
    }
    // The items from `next` on put in `menu`, a group's in a submenu of its own, until the
    // end of the group it's in (true) or of the list (false). A group's end with none
    // open is passed over; a group never ended is left out, with all that comes after it.
    bool fill (kf::ui::Menu& menu, std::size_t& next, bool inGroup)
    {
        while (next < items.size())
        {
            const auto& item = items[next++].item;
            const bool enabled = ! has (item.flags, Item::kIsDisabled), ticked = has (item.flags, Item::kIsChecked);
            if ((item.flags & (Item::kIsGroupStart & ~Item::kIsDisabled)) != 0)   // its own bit, greyed or not
            {
                kf::ui::Menu group;
                if (! fill (group, next, true)) return false;
                menu.addSubMenu (text (item.name), std::move (group), enabled, ticked);
            }
            else if (has (item.flags, Item::kIsGroupEnd))
            {
                if (inGroup) return true;
            }
            else if (has (item.flags, Item::kIsSeparator)) menu.addSeparator();
            else menu.addItem (item.tag != 0 ? (int) item.tag : zeroTag, text (item.name), enabled, ticked);
        }
        return false;
    }

    tresult PLUGIN_API popup (UCoord x, UCoord y) override
    {
        kf::ui::Menu menu;
        std::size_t next = 0;
        fill (menu, next, false);
        // At its place in the plug-in's window; at the pointer when it has none open.
        IPtr<ContextMenu> self (this);
        auto chosen = [self] (int result)
        {
            if (result == 0) return;
            if (result == zeroTag) result = 0;
            for (auto& e : self->items)
                if ((int) e.item.tag == result)
                {
                    if (e.target != nullptr) e.target->executeMenuItem ((int32) result);
                    break;
                }
        };
        if (auto* editor = owner.holder != nullptr ? owner.holder->getActiveEditor() : nullptr)
        {
            auto* shown = dynamic_cast<PluginViewEditor*> (editor);
           #if KF_WINDOWS   // per-monitor DPI awareness, which Kalibre asks for (kf::ui::askForSharpScreens)
            if (const float s = shown != nullptr ? shown->pluginView().area().pixelsPerPoint() : editor->pixelScale(); s > 0)
            {
                x = kf::roundToInt (x / s);
                y = kf::roundToInt (y / s);
            }
           #endif
            // Where its view is on the screen, in whatever window it's in.
            const kf::ui::View& view = shown != nullptr ? (const kf::ui::View&) shown->pluginView().area() : (const kf::ui::View&) *editor;
            const auto at = uikf::screenArea (view).value_or (kf::draw::IntRect());
            uikf::showAt (menu, at.translated ((int) x, (int) y).withSize (1, 1), chosen);
        }
        else
            uikf::show (menu, chosen);
        return kResultOk;
    }
};

Vst::IContextMenu* PLUGIN_API Handler::createContextMenu (IPlugView*, const Vst::ParamID*)
{
    return new ContextMenu (owner);
}
tresult PLUGIN_API Handler::notifyProgramListChange (Vst::ProgramListID, int32) { owner.programsChanged(); return kResultTrue; }
tresult PLUGIN_API Handler::endEdit (Vst::ParamID id) { return owner.endGesture (id); }
tresult PLUGIN_API Handler::restartComponent (int32 flags) { owner.restart (flags); return kResultOk; }
} // namespace

std::unique_ptr<DeviceInstance> create (const kf::plugins::Description& d, double rate, int block, kf::String& error)
{
    auto p = Instance::make (d, error);
    if (p == nullptr) return nullptr;
    auto* instance = p.get();
    auto held = std::make_unique<DeviceInstance> (std::move (p));
    held->setRateAndBufferSizeDetails (rate, block);
    instance->holder = held.get();
    instance->setRateAndBlockSize (rate, block);
    return held;
}

bool isOwn (DeviceInstance& d) { return kfOf<Instance> (&d) != nullptr; }

namespace
{
// A choice a test made, or a helper was told: 1 Kalibre's own, 0 not; -1 none, the default.
std::atomic<int>& ownChosen()
{
    static std::atomic<int> c { -1 };
    return c;
}
} // namespace

bool chosen()
{
    // Kalibre's own, unless a test says otherwise.
    if (const auto c = ownChosen().load(); c >= 0) return c == 1;
    return true;
}
void choose (std::optional<bool> own) { ownChosen() = own.has_value() ? (*own ? 1 : 0) : -1; }

//==============================================================================
// Finding them (0199, layer 4): from a plug-in's moduleinfo.json when it has one (nothing
// loaded), else by loading it and asking its factory; the files in VST3_PATH and the usual
// folders.
namespace
{
constexpr const char* audioEffectClass = "Audio Module Class";      // kVstAudioEffectClass
constexpr const char* araFactoryClass = "ARA Main Factory Class";   // kARAMainFactoryClass

constexpr bool hostsAra =
   #if KALIBRE_HOSTS_ARA && (KF_MAC || KF_WINDOWS || KF_LINUX)
    true;
   #else
    false;
   #endif

// The number the list knows a plug-in by, from its id: 31 times the sum so far, plus each
// part (each byte, as a signed char as the standard's TUID is, or each of its four words),
// wrapping as unsigned.
template <typename Parts>
int idHash (const Parts& parts) noexcept
{
    std::uint32_t sum = 0;
    for (const auto& part : parts) sum = sum * 31 + (std::uint32_t) part;
    return (int) sum;
}

std::array<std::uint32_t, 4> fourWords (const TUID& tuid) noexcept
{
    const FUID id { tuid };
    return { { id.getLong1(), id.getLong2(), id.getLong3(), id.getLong4() } };
}

kf::String fromUtf8 (const char8* s) { return kf::String::fromUTF8 (s); }
kf::String fromUtf16 (const char16* s) { return kf::String::fromUTF16 (reinterpret_cast<const char16_t*> (s)); }

// What every description of the file says: its path and time, read now, and the format.
kf::plugins::Description aboutFile (const kf::File& file)
{
    kf::plugins::Description d;
    d.fileOrIdentifier = file.getFullPathName();
    d.lastFileModTime = file.getLastModificationTime();
    d.lastInfoUpdateTime = (std::int64_t) std::chrono::duration_cast<std::chrono::milliseconds> (std::chrono::system_clock::now().time_since_epoch()).count();
    d.pluginFormatName = "VST3";
    return d;
}

bool among (const std::vector<kf::String>& names, const kf::String& name)
{
    return std::find (names.begin(), names.end(), name) != names.end();
}

// Each audio effect class a moduleinfo.json lists (one with an id it can't read left
// out), ARA's when a class of ARA's factory has its name.
std::vector<kf::plugins::Description> fromModuleInfo (const kf::File& file, const kf::File& info)
{
    if (! info.existsAsFile()) return {};
    std::string bytes;
    if (! info.loadFileAsData (bytes)) return {};
    const auto module = ModuleInfoLib::parseJson (std::string_view (bytes), nullptr);
    if (! module) return {};
    std::vector<kf::String> araNames;
    if (hostsAra)
        for (auto& c : module->classes)
            if (c.category == araFactoryClass) araNames.push_back (kf::String::fromUTF8 (c.name.c_str()));
    std::vector<kf::plugins::Description> out;
    for (auto& c : module->classes)
    {
        if (c.category != audioEffectClass) continue;
        auto d = aboutFile (file);
        d.manufacturerName = kf::String::fromUTF8 (module->factoryInfo.vendor.c_str());
        d.name = d.descriptiveName = kf::String::fromUTF8 (c.name.c_str());
        d.hasARAExtension = among (araNames, d.name);
        d.version = kf::String::fromUTF8 (c.version.c_str());
        const auto id = VST3::UID::fromString (c.cid);
        if (! id) continue;
        d.deprecatedUid = idHash (id->data());
        d.uniqueId = idHash (fourWords (id->data()));
        std::vector<kf::String> kinds;
        bool instrument = false;
        for (auto& k : c.subCategories)
        {
            kinds.push_back (kf::String::fromUTF8 (k.c_str()));
            instrument = instrument || k == "Instrument";
        }
        d.category = kf::join (kinds, "|");
        d.isInstrument = instrument;
        out.push_back (d);
    }
    return out;
}

// The channels of the audio buses on at first, added up (from the last bus to the first).
int channelsAtFirst (Vst::IComponent& c, Vst::BusDirection direction)
{
    int n = 0;
    const bool noneOn = noOutputOn (c);
    for (int32 i = c.getBusCount (Vst::kAudio, direction); --i >= 0;)
    {
        Vst::BusInfo info {};
        c.getBusInfo (Vst::kAudio, direction, i, info);
        if ((info.flags & Vst::BusInfo::kDefaultActive) != 0 || (i == 0 && noneOn)) n += (int) info.channelCount;
    }
    return n;
}

// By loading it and asking its factory: each audio effect class once by its name (case
// aside), its newest class info read (Unicode, else the second kind), and a component made
// and started for its channels (one that won't start isn't listed).
std::vector<kf::plugins::Description> byAsking (const kf::File& file)
{
    std::vector<kf::plugins::Description> out;
    auto& module = moduleFor (file.getFullPathName());
    if (module.factory == nullptr) return out;
    auto& factory = *module.factory;
    PFactoryInfo factoryInfo {};
    factory.getFactoryInfo (&factoryInfo);
    const auto company = fromUtf8 (factoryInfo.vendor).trim();
    const auto classes = factory.countClasses();
    std::vector<kf::String> araNames, seen;
    if (hostsAra)
        for (int32 i = 0; i < classes; ++i)
        {
            PClassInfo info {};
            factory.getClassInfo (i, &info);
            if (std::strcmp (info.category, araFactoryClass) == 0) araNames.push_back (fromUtf8 (info.name));
        }
    const auto seenBefore = [&seen] (const kf::String& name)
    {
        return std::any_of (seen.begin(), seen.end(), [&name] (const kf::String& n) { return n.equalsIgnoreCase (name); });
    };
    IPtr<HostApplication> host = owned (new HostApplication());
    for (int32 i = 0; i < classes; ++i)
    {
        PClassInfo info {};
        factory.getClassInfo (i, &info);
        if (std::strcmp (info.category, audioEffectClass) != 0) continue;
        const auto name = fromUtf8 (info.name).trim();
        if (seenBefore (name)) continue;
        std::optional<PClassInfo2> second;
        std::optional<PClassInfoW> unicode;
        if (auto f2 = query<IPluginFactory2> (&factory, IPluginFactory2::iid)) { second.emplace(); f2->getClassInfo2 (i, &*second); }
        if (auto f3 = query<IPluginFactory3> (&factory, IPluginFactory3::iid)) { unicode.emplace(); f3->getClassInfoUnicode (i, &*unicode); }
        seen.push_back (name);

        kf::plugins::Description d;
        void* made = nullptr;
        if (factory.createInstance (info.cid, Vst::IComponent::iid, &made) == kResultOk && made != nullptr)
        {
            IPtr<Vst::IComponent> component = owned (static_cast<Vst::IComponent*> (made));
            if (component->initialize (static_cast<Vst::IHostApplication*> (host.get())) == kResultOk)
            {
                d = aboutFile (file);
                d.manufacturerName = company;
                d.name = d.descriptiveName = name;
                d.numInputChannels = channelsAtFirst (*component, Vst::kInput);
                d.numOutputChannels = channelsAtFirst (*component, Vst::kOutput);
                d.deprecatedUid = idHash (info.cid);
                d.uniqueId = idHash (fourWords (info.cid));
                // Its version and kinds, and its maker if the factory named none.
                const auto take = [&d] (const kf::String& version, const kf::String& kinds, const kf::String& vendor)
                {
                    d.version = version.trim();
                    d.category = kinds.trim();
                    if (d.manufacturerName.trim().isEmpty()) d.manufacturerName = vendor.trim();
                };
                if (unicode) take (fromUtf16 (unicode->version), fromUtf8 (unicode->subCategories), fromUtf16 (unicode->vendor));
                else if (second) take (fromUtf8 (second->version), fromUtf8 (second->subCategories), fromUtf8 (second->vendor));
                if (d.category.isEmpty()) d.category = fromUtf8 (info.category).trim();
                d.isInstrument = d.category.containsIgnoreCase ("Instrument");
                component->terminate();
            }
        }
        if (among (araNames, name)) d.hasARAExtension = true;
        if (d.uniqueId != 0) out.push_back (d);
    }
    return out;
}

// Every plug-in in a folder, all the way down (a plug-in's own folder not looked into).
void gather (std::vector<kf::String>& out, const kf::File& folder)
{
    for (auto& f : folder.findChildFiles (kf::File::findFilesAndDirectories, false))
    {
        if (mightBe (f.getFullPathName())) out.push_back (f.getFullPathName());
        else if (f.isDirectory()) gather (out, f);
    }
}

// A list's parts between its ';'s, as they are (the empty too).
std::vector<kf::String> partsOf (const kf::String& list)
{
    std::vector<kf::String> parts (1);
    for (auto c : list.characters())
    {
        if (c == ';') parts.emplace_back();
        else parts.back() += c;
    }
    return parts;
}

kf::File pathOf (kf::String path)
{
    path = path.trim();
    if (path.startsWith ("~"))
        path = kf::File::getSpecialLocation (kf::File::userHomeDirectory).getFullPathName() + path.substring (1);
    return kf::File (path);
}
} // namespace

bool mightBe (const kf::String& id)
{
    const auto f = kf::File::createFileWithoutCheckingPath (id);
    return f.hasFileExtension (".vst3") && f.exists();
}

std::vector<kf::plugins::Description> describe (const kf::String& file, bool readInfoFile)
{
    if (! mightBe (file)) return {};
    if (readInfoFile)
        if (auto fromInfo = describeFromInfoFile (file); ! fromInfo.empty()) return fromInfo;
   #if KF_WINDOWS
    // On Windows a bundle (a folder) is loaded by the .vst3 files inside it, each
    // described under its own path (its Contents\x86_64-win one; another system's won't
    // load and gives nothing).
    if (! kf::File (file).existsAsFile())
    {
        std::vector<kf::String> inside;
        gather (inside, kf::File (file));
        std::vector<kf::plugins::Description> all;
        for (auto& i : inside)
            for (auto& d : byAsking (kf::File (i))) all.push_back (d);
        return all;
    }
   #endif
    return byAsking (kf::File (file));
}

std::vector<kf::plugins::Description> describeFromInfoFile (const kf::String& file)
{
    if (! mightBe (file)) return {};
    const kf::File f (file);
    const auto contents = f.getChildFile ("Contents");
    // Its Resources folder's first, then Contents' own.
    if (auto found = fromModuleInfo (f, contents.getChildFile ("Resources").getChildFile ("moduleinfo.json")); ! found.empty()) return found;
    return fromModuleInfo (f, contents.getChildFile ("moduleinfo.json"));
}

bool needsRescanning (const kf::plugins::Description& d)
{
    return kf::File (d.fileOrIdentifier).getLastModificationTime() != d.lastFileModTime;
}

bool stillExists (const kf::plugins::Description& d) { return kf::File (d.fileOrIdentifier).exists(); }

int uidOf (const kf::String& text)
{
    if (text.length() != 32) return 0;
    const auto id = VST3::UID::fromString (text.toStdString());
    return id ? idHash (fourWords (id->data())) : 0;
}

kf::String classId (const kf::plugins::Description& d)
{
    if (! mightBe (d.fileOrIdentifier)) return {};
    // The one of its number, else the first of its name.
    kf::String named;
    const auto isIt = [&] (const VST3::UID& id, const kf::String& name)
    {
        const auto text = kf::String (id.toString());
        if (named.isEmpty() && name == d.name) named = text;
        return idHash (fourWords (id.data())) == d.uniqueId ? text : kf::String();
    };
    const auto contents = kf::File (d.fileOrIdentifier).getChildFile ("Contents");
    for (auto& info : { contents.getChildFile ("Resources").getChildFile ("moduleinfo.json"), contents.getChildFile ("moduleinfo.json") })
    {
        std::string bytes;
        if (! info.existsAsFile() || ! info.loadFileAsData (bytes)) continue;
        const auto module = ModuleInfoLib::parseJson (std::string_view (bytes), nullptr);
        if (! module) continue;
        for (auto& c : module->classes)
            if (c.category == audioEffectClass)
                if (const auto id = VST3::UID::fromString (c.cid))
                    if (const auto it = isIt (*id, fromUtf8 (c.name.c_str())); it.isNotEmpty()) return it;
    }
    if (named.isNotEmpty()) return named;
    auto& module = moduleFor (d.fileOrIdentifier);
    if (module.factory == nullptr) return {};
    for (int32 i = 0, n = module.factory->countClasses(); i < n; ++i)
    {
        PClassInfo info {};
        if (module.factory->getClassInfo (i, &info) != kResultOk || std::strcmp (info.category, audioEffectClass) != 0) continue;
        if (const auto it = isIt (VST3::UID (info.cid), fromUtf8 (info.name).trim()); it.isNotEmpty()) return it;
    }
    return named;
}

// "VST3", a version, the class id, where the list is; the parts; then the list: each part's
// name, place and size. Numbers little end first.
std::string presetFromState (const std::string& state, const kf::String& classId)
{
    const auto head = kf::xml::fromBinary (state.data(), state.size());
    if (head == nullptr || classId.length() != 32) return {};
    const auto number = [] (std::uint64_t v, int size) { std::string s; for (int i = 0; i < size; ++i) s += (char) (v >> (8 * i) & 255); return s; };
    std::string parts, list;
    int count = 0;
    for (const auto& [name, id] : { std::pair { "IComponent", "Comp" }, std::pair { "IEditController", "Cont" } })
    {
        std::string bytes;
        if (auto* e = head->getChildByName (name); e == nullptr || ! kf::base64::blockFromText (e->getAllSubText(), bytes)) continue;
        list += id + number (48 + parts.size(), 8) + number (bytes.size(), 8);
        parts += bytes;
        ++count;
    }
    if (count == 0) return {};
    return "VST3" + number (1, 4) + classId.toStdString() + number (48 + parts.size(), 8) + parts + "List" + number ((std::uint64_t) count, 4) + list;
}

std::string stateFromPreset (const std::string& preset)
{
    const auto size = (std::uint64_t) preset.size();
    if (size < 56 || preset.compare (0, 4, "VST3") != 0) return {};
    const auto number = [&preset] (std::uint64_t at, int bytes) { std::uint64_t v = 0; for (int i = bytes; --i >= 0;) v = v << 8 | (std::uint8_t) preset[(size_t) at + (size_t) i]; return v; };
    const auto list = number (40, 8);
    if (list > size - 8 || preset.compare ((size_t) list, 4, "List") != 0) return {};
    kf::XmlElement state ("VST3PluginState");
    const auto count = number (list + 4, 4);
    for (const auto& [name, id] : { std::pair { "IComponent", "Comp" }, std::pair { "IEditController", "Cont" } })
        for (std::uint64_t i = 0, at = list + 8; i < count && at + 20 <= size; ++i, at += 20)
        {
            const auto from = number (at + 4, 8), length = number (at + 12, 8);
            if (preset.compare ((size_t) at, 4, id) != 0 || from > size || length > size - from) continue;
            state.createNewChildElement (name)->addTextElement (kf::base64::blockToText (preset.data() + from, (size_t) length));
            break;
        }
    return state.getNumChildElements() > 0 ? kf::xml::toBinary (state) : std::string();
}

std::vector<kf::String> findFiles()
{
    // VST3_PATH first (split at each ':' or ';'), then each system's usual folders; each
    // folder once, by its full path.
    std::vector<kf::String> folders;
    const auto add = [&folders] (const kf::String& list)
    {
        for (auto& p : partsOf (list))
            if (p.trim().isNotEmpty())
                if (const auto full = pathOf (p).getFullPathName(); ! among (folders, full)) folders.push_back (full);
    };
    if (const char* env = std::getenv ("VST3_PATH")) add (kf::String (env).replace (":", ";"));
   #if KF_WINDOWS
    add (kf::File::getSpecialLocation (kf::File::windowsLocalAppData).getFullPathName() + "\\Programs\\Common\\VST3;"
         + kf::File::getSpecialLocation (kf::File::windowsProgramFilesCommon).getFullPathName() + "\\VST3");
   #elif KF_MAC
    add ("~/Library/Audio/Plug-Ins/VST3;/Library/Audio/Plug-Ins/VST3");
   #else
    // 64-bit Linux may keep them in lib64 instead.
    if (sizeof (void*) == 8 && (kf::File ("/usr/lib64/vst3").exists() || kf::File ("/usr/local/lib64/vst3").exists()))
        add ("~/.vst3/;/usr/local/lib64/vst3/;/usr/lib64/vst3/");
    else
        add ("~/.vst3/;/usr/local/lib/vst3/;/usr/lib/vst3/");
   #endif
    std::vector<kf::String> out;
    for (auto& folder : folders) gather (out, kf::File (folder));
    return out;
}

bool endFiles()
{
    auto& all = modules();
    if (all.open > 0) return false;
    std::map<kf::String, Module> ending;
    {
        std::lock_guard<std::mutex> l (all.lock);
        ending.swap (all.loaded);
    }
    for (auto& [path, m] : ending)
    {
        m.factory = nullptr;   // before its file's told, as the standard asks
        if (m.end) m.end();
    }
    return true;
}
} // namespace kal::vst3
