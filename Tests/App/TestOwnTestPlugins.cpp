// The test plug-ins on the formats' own interfaces (stage 6, 0199 layer 7,
// piece 4; docs/framework/test-plugins.md). Kalibre Test Plugin was made by
// JUCE's plug-in maker; Kalibre's own copy is written straight on VST3's,
// Apple's and LV2's interfaces (Tests/Plugin/Own), so JUCE's download can go.
// Both are built while JUCE is here, and these tests hold the copy to JUCE's
// as a host sees it: everything the VST3 interfaces tell a host, listed line
// by line (the factory, buses, every parameter and its words, units,
// programs, the window's size, the state) and the sound and MIDI it makes,
// sample for sample. The hosting tests then use the copy.
#include "Check.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)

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
#include <pluginterfaces/vst/ivstprocesscontext.h>
#include <pluginterfaces/vst/ivstunits.h>
#include <pluginterfaces/gui/iplugview.h>
#if defined (KALIBRE_JUCE_MADE_ARA_TEST_VST3)
 #include <ARA_API/ARAVST3.h>
#endif

#if KF_MAC
 #include <CoreFoundation/CoreFoundation.h>
#elif KF_WINDOWS
 #include <windows.h>
#else
 #include <sys/utsname.h>
#endif
#if KF_LINUX
 #include <poll.h>
#endif
#if ! KF_WINDOWS
 #include <dlfcn.h>
#endif

#include <juce_events/juce_events.h>

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstddef>
#include <cstring>
#include <functional>
#include <map>
#include <string>
#include <thread>
#include <vector>

#if defined (KALIBRE_JUCE_MADE_TEST_VST3) && defined (KALIBRE_TEST_VST3)
using namespace Steinberg;

namespace
{
// ---- a small host, on the interfaces alone ----

template <typename... Is>
struct Com : Is...
{
    std::atomic<uint32> refs { 1 };
    virtual ~Com() = default;
    uint32 PLUGIN_API addRef() override { return ++refs; }
    uint32 PLUGIN_API release() override { const auto r = --refs; if (r == 0) delete this; return r; }
};

#define TP_QUERY(...) \
    tresult PLUGIN_API queryInterface (const TUID iid, void** obj) override \
    { \
        for (auto [id, p] : std::initializer_list<std::pair<const TUID&, FUnknown*>> { __VA_ARGS__ }) \
            if (std::memcmp (iid, id, sizeof (TUID)) == 0) { *obj = p; p->addRef(); return kResultOk; } \
        *obj = nullptr; \
        return kNoInterface; \
    }

std::string utf8 (const Vst::TChar* s)
{
    std::string out;
    for (int i = 0; s[i] != 0 && i < 128; ++i)
    {
        const auto c = (char32_t) s[i];
        if (c < 0x80) out += (char) c;
        else if (c < 0x800) { out += (char) (0xc0 | (c >> 6)); out += (char) (0x80 | (c & 0x3f)); }
        else { out += (char) (0xe0 | (c >> 12)); out += (char) (0x80 | ((c >> 6) & 0x3f)); out += (char) (0x80 | (c & 0x3f)); }
    }
    return out;
}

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

struct Stream final : Com<IBStream>
{
    std::vector<char> bytes;
    int64 at = 0;
    TP_QUERY ({ FUnknown::iid, static_cast<IBStream*> (this) }, { IBStream::iid, static_cast<IBStream*> (this) })
    tresult PLUGIN_API read (void* buffer, int32 n, int32* got) override
    {
        const auto k = (int32) std::max<int64> (0, std::min<int64> (n, (int64) bytes.size() - at));
        if (k > 0) std::memcpy (buffer, bytes.data() + at, (size_t) k);
        at += k;
        if (got != nullptr) *got = k;
        return kResultOk;
    }
    tresult PLUGIN_API write (void* buffer, int32 n, int32* wrote) override
    {
        if ((int64) bytes.size() < at + n) bytes.resize ((size_t) (at + n));
        std::memcpy (bytes.data() + at, buffer, (size_t) n);
        at += n;
        if (wrote != nullptr) *wrote = n;
        return kResultOk;
    }
    tresult PLUGIN_API seek (int64 pos, int32 mode, int64* result) override
    {
        at = mode == kIBSeekSet ? pos : mode == kIBSeekCur ? at + pos : (int64) bytes.size() + pos;
        if (result != nullptr) *result = at;
        return kResultOk;
    }
    tresult PLUGIN_API tell (int64* pos) override { if (pos != nullptr) *pos = at; return kResultOk; }
};

struct Attributes final : Com<Vst::IAttributeList>
{
    std::map<std::string, int64> ints;
    std::map<std::string, double> floats;
    std::map<std::string, std::vector<char>> binaries;
    TP_QUERY ({ FUnknown::iid, static_cast<Vst::IAttributeList*> (this) }, { Vst::IAttributeList::iid, static_cast<Vst::IAttributeList*> (this) })
    tresult PLUGIN_API setInt (AttrID id, int64 v) override { ints[id] = v; return kResultOk; }
    tresult PLUGIN_API getInt (AttrID id, int64& v) override { auto i = ints.find (id); if (i == ints.end()) return kResultFalse; v = i->second; return kResultOk; }
    tresult PLUGIN_API setFloat (AttrID id, double v) override { floats[id] = v; return kResultOk; }
    tresult PLUGIN_API getFloat (AttrID id, double& v) override { auto i = floats.find (id); if (i == floats.end()) return kResultFalse; v = i->second; return kResultOk; }
    tresult PLUGIN_API setString (AttrID, const Vst::TChar*) override { return kResultOk; }
    tresult PLUGIN_API getString (AttrID, Vst::TChar*, uint32) override { return kResultFalse; }
    tresult PLUGIN_API setBinary (AttrID id, const void* d, uint32 n) override { binaries[id].assign ((const char*) d, (const char*) d + n); return kResultOk; }
    tresult PLUGIN_API getBinary (AttrID id, const void*& d, uint32& n) override
    {
        auto i = binaries.find (id);
        if (i == binaries.end()) return kResultFalse;
        d = i->second.data(); n = (uint32) i->second.size();
        return kResultOk;
    }
};

struct Message final : Com<Vst::IMessage>
{
    std::string id;
    Attributes* attributes = new Attributes();
    ~Message() override { attributes->release(); }
    TP_QUERY ({ FUnknown::iid, static_cast<Vst::IMessage*> (this) }, { Vst::IMessage::iid, static_cast<Vst::IMessage*> (this) })
    FIDString PLUGIN_API getMessageID() override { return id.c_str(); }
    void PLUGIN_API setMessageID (FIDString s) override { id = s != nullptr ? s : ""; }
    Vst::IAttributeList* PLUGIN_API getAttributes() override { return attributes; }
};

#if KF_LINUX
// The host's run loop on Linux, given through its context as JUCE's hosting gives it
// (VST3HostContext's Linux::IRunLoop): what the plug-ins ask it to watch, run by settle()
// on the host's thread. Build 894 (0199 layer 7, piece 4): the own test VST3 took none and
// called the host from a thread of its own.
std::vector<std::pair<Linux::IEventHandler*, Linux::FileDescriptor>> watched;

struct HostLoop : Linux::IRunLoop
{
    tresult PLUGIN_API registerEventHandler (Linux::IEventHandler* h, Linux::FileDescriptor fd) override
    {
        if (h == nullptr) return kInvalidArgument;
        watched.push_back ({ h, fd });
        return kResultTrue;
    }
    tresult PLUGIN_API unregisterEventHandler (Linux::IEventHandler* h) override
    {
        if (h == nullptr) return kInvalidArgument;
        std::erase_if (watched, [h] (auto& w) { return w.first == h; });
        return kResultTrue;
    }
    tresult PLUGIN_API registerTimer (Linux::ITimerHandler*, Linux::TimerInterval) override { return kNotImplemented; }
    tresult PLUGIN_API unregisterTimer (Linux::ITimerHandler*) override { return kNotImplemented; }
};
#endif

struct Host final : Com<Vst::IHostApplication
                      #if KF_LINUX
                       , HostLoop
                      #endif
                       >
{
   #if KF_LINUX
    TP_QUERY ({ FUnknown::iid, static_cast<Vst::IHostApplication*> (this) }, { Vst::IHostApplication::iid, static_cast<Vst::IHostApplication*> (this) },
              { Linux::IRunLoop::iid, static_cast<Linux::IRunLoop*> (this) })
   #else
    TP_QUERY ({ FUnknown::iid, static_cast<Vst::IHostApplication*> (this) }, { Vst::IHostApplication::iid, static_cast<Vst::IHostApplication*> (this) })
   #endif
    tresult PLUGIN_API getName (Vst::String128 name) override
    {
        const char* n = "Kalibre's tests";
        for (int i = 0; i < 128; ++i) { name[i] = (Vst::TChar) n[i]; if (n[i] == 0) break; }
        return kResultOk;
    }
    tresult PLUGIN_API createInstance (TUID cid, TUID iid, void** obj) override
    {
        if (std::memcmp (cid, Vst::IMessage::iid, sizeof (TUID)) == 0 && std::memcmp (iid, Vst::IMessage::iid, sizeof (TUID)) == 0)
        { *obj = static_cast<Vst::IMessage*> (new Message()); return kResultOk; }
        if (std::memcmp (cid, Vst::IAttributeList::iid, sizeof (TUID)) == 0 && std::memcmp (iid, Vst::IAttributeList::iid, sizeof (TUID)) == 0)
        { *obj = static_cast<Vst::IAttributeList*> (new Attributes()); return kResultOk; }
        *obj = nullptr;
        return kResultFalse;
    }
};

// What the plug-in tells the host from its controller, in order.
// A call from a thread other than the host's (the one that made it) says so.
struct Handler final : Com<Vst::IComponentHandler, Vst::IComponentHandler2, Vst::IComponentHandler3>
{
    struct Said
    {
        std::vector<std::string>& to;
        std::thread::id hosts = std::this_thread::get_id();
        void push_back (std::string s) { to.push_back (std::this_thread::get_id() == hosts ? s : s + " (not on the host's thread)"); }
    } said;
    explicit Handler (std::vector<std::string>& s) : said { s } {}
    TP_QUERY ({ FUnknown::iid, static_cast<Vst::IComponentHandler*> (this) }, { Vst::IComponentHandler::iid, static_cast<Vst::IComponentHandler*> (this) },
              { Vst::IComponentHandler2::iid, static_cast<Vst::IComponentHandler2*> (this) }, { Vst::IComponentHandler3::iid, static_cast<Vst::IComponentHandler3*> (this) })
    tresult PLUGIN_API beginEdit (Vst::ParamID id) override { said.push_back ("beginEdit " + std::to_string (id)); return kResultOk; }
    tresult PLUGIN_API performEdit (Vst::ParamID id, Vst::ParamValue v) override { said.push_back ("performEdit " + std::to_string (id) + " " + num (v)); return kResultOk; }
    tresult PLUGIN_API endEdit (Vst::ParamID id) override { said.push_back ("endEdit " + std::to_string (id)); return kResultOk; }
    tresult PLUGIN_API restartComponent (int32 flags) override { said.push_back ("restartComponent " + std::to_string (flags)); return kResultOk; }
    tresult PLUGIN_API setDirty (TBool d) override { said.push_back ("setDirty " + std::to_string ((int) d)); return kResultOk; }
    tresult PLUGIN_API requestOpenEditor (FIDString) override { return kResultFalse; }
    tresult PLUGIN_API startGroupEdit() override { return kNotImplemented; }
    tresult PLUGIN_API finishGroupEdit() override { return kNotImplemented; }
    Vst::IContextMenu* PLUGIN_API createContextMenu (IPlugView*, const Vst::ParamID*) override { said.push_back ("createContextMenu"); return nullptr; }
};

struct Events final : Com<Vst::IEventList>
{
    std::vector<Vst::Event> list;
    TP_QUERY ({ FUnknown::iid, static_cast<Vst::IEventList*> (this) }, { Vst::IEventList::iid, static_cast<Vst::IEventList*> (this) })
    int32 PLUGIN_API getEventCount() override { return (int32) list.size(); }
    tresult PLUGIN_API getEvent (int32 i, Vst::Event& e) override { if (i < 0 || i >= (int32) list.size()) return kResultFalse; e = list[(size_t) i]; return kResultOk; }
    tresult PLUGIN_API addEvent (Vst::Event& e) override { list.push_back (e); return kResultOk; }
};

struct Queue final : Com<Vst::IParamValueQueue>
{
    Vst::ParamID id;
    std::vector<std::pair<int32, Vst::ParamValue>> points;
    explicit Queue (Vst::ParamID i) : id (i) {}
    TP_QUERY ({ FUnknown::iid, static_cast<Vst::IParamValueQueue*> (this) }, { Vst::IParamValueQueue::iid, static_cast<Vst::IParamValueQueue*> (this) })
    Vst::ParamID PLUGIN_API getParameterId() override { return id; }
    int32 PLUGIN_API getPointCount() override { return (int32) points.size(); }
    tresult PLUGIN_API getPoint (int32 i, int32& at, Vst::ParamValue& v) override
    {
        if (i < 0 || i >= (int32) points.size()) return kResultFalse;
        at = points[(size_t) i].first; v = points[(size_t) i].second;
        return kResultOk;
    }
    tresult PLUGIN_API addPoint (int32 at, Vst::ParamValue v, int32& index) override { points.push_back ({ at, v }); index = (int32) points.size() - 1; return kResultOk; }
};

struct Changes final : Com<Vst::IParameterChanges>
{
    std::vector<Queue*> queues;
    ~Changes() override { for (auto* q : queues) q->release(); }
    TP_QUERY ({ FUnknown::iid, static_cast<Vst::IParameterChanges*> (this) }, { Vst::IParameterChanges::iid, static_cast<Vst::IParameterChanges*> (this) })
    int32 PLUGIN_API getParameterCount() override { return (int32) queues.size(); }
    Vst::IParamValueQueue* PLUGIN_API getParameterData (int32 i) override { return i >= 0 && i < (int32) queues.size() ? queues[(size_t) i] : nullptr; }
    Vst::IParamValueQueue* PLUGIN_API addParameterData (const Vst::ParamID& id, int32& index) override
    {
        for (size_t i = 0; i < queues.size(); ++i) if (queues[i]->id == id) { index = (int32) i; return queues[i]; }
        queues.push_back (new Queue (id));
        index = (int32) queues.size() - 1;
        return queues.back();
    }
    void clear() { for (auto* q : queues) q->release(); queues.clear(); }
};

// ---- loading a .vst3, kept for the process (as Kalibre's hosting keeps them) ----

IPluginFactory* factoryOf (const std::string& path)
{
    static std::map<std::string, IPluginFactory*> loaded;
    if (auto i = loaded.find (path); i != loaded.end()) return i->second;
    using GetFactory = IPluginFactory* (PLUGIN_API*)();
    GetFactory get = nullptr;
   #if KF_MAC
    auto url = CFURLCreateFromFileSystemRepresentation (nullptr, (const UInt8*) path.c_str(), (CFIndex) path.size(), true);
    CFBundleRef bundle = CFBundleCreate (nullptr, url);
    CFRelease (url);
    if (bundle != nullptr && CFBundleLoadExecutable (bundle))
    {
        if (auto entry = (bool (*) (CFBundleRef)) CFBundleGetFunctionPointerForName (bundle, CFSTR ("bundleEntry"))) entry (bundle);
        get = (GetFactory) CFBundleGetFunctionPointerForName (bundle, CFSTR ("GetPluginFactory"));
    }
   #elif KF_WINDOWS
    auto name = path.substr (path.find_last_of ("/\\") + 1);
    auto file = path + "\\Contents\\x86_64-win\\" + name;
    if (HMODULE dll = LoadLibraryA (file.c_str()))
    {
        if (auto entry = (bool (PLUGIN_API*)()) GetProcAddress (dll, "InitDll")) entry();
        get = (GetFactory) GetProcAddress (dll, "GetPluginFactory");
    }
   #else
    utsname u {};
    uname (&u);
    auto name = path.substr (path.find_last_of ('/') + 1);
    name = name.substr (0, name.size() - 5);
    auto file = path + "/Contents/" + u.machine + "-linux/" + name + ".so";
    if (void* so = dlopen (file.c_str(), RTLD_LAZY | RTLD_LOCAL))
    {
        if (auto entry = (bool (*) (void*)) dlsym (so, "ModuleEntry")) entry (so);
        get = (GetFactory) dlsym (so, "GetPluginFactory");
    }
   #endif
    auto* made = get != nullptr ? get() : nullptr;
   #if ! KF_WINDOWS
    // Which file it came from: two of the same name must be two (a bundle known by its name is loaded once).
    Dl_info where {};
    if (made != nullptr && dladdr (*(void**) made, &where) != 0) std::printf ("    %s: from %s\n", path.c_str(), where.dli_fname);
   #endif
    return loaded[path] = made;
}

template <typename T>
T* ask (FUnknown* from)
{
    void* p = nullptr;
    if (from == nullptr || from->queryInterface (T::iid, &p) != kResultOk) return nullptr;
    return static_cast<T*> (p);
}

void settle (int ms)
{
   #if KF_LINUX
    // The host's run loop: what the plug-ins asked it to watch, run here, on the host's thread.
    const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds (ms);
    do
    {
        std::vector<pollfd> fds;
        for (auto& w : watched) fds.push_back ({ w.second, POLLIN, 0 });
        if (! fds.empty() && poll (fds.data(), (nfds_t) fds.size(), 1) > 0)
            for (size_t i = 0; i < fds.size(); ++i)
                if ((fds[i].revents & POLLIN) != 0)
                    for (auto& w : std::vector (watched))
                        if (w.second == fds[i].fd) { w.first->onFDIsSet (w.second); break; }
        juce::MessageManager::getInstance()->runDispatchLoopUntil (1);
    }
    while (std::chrono::steady_clock::now() < until);
   #else
    juce::MessageManager::getInstance()->runDispatchLoopUntil (ms);
   #endif
}

// One plug-in, opened as a host opens it: its component and controller made, started and joined.
struct Opened
{
    IPluginFactory* factory = nullptr;
    Host* host = new Host();
    Vst::IComponent* component = nullptr;
    Vst::IAudioProcessor* processor = nullptr;
    Vst::IEditController* controller = nullptr;
    std::vector<std::string> said;
    Handler* handler = new Handler (said);
    bool joined = false;

    explicit Opened (const std::string& path)
    {
        factory = factoryOf (path);
        if (factory == nullptr) return;
        // The host's context given to the factory, as JUCE's hosting gives it (and with it, on Linux, its run loop).
        if (auto* f3 = ask<IPluginFactory3> (factory)) { f3->setHostContext (static_cast<Vst::IHostApplication*> (host)); f3->release(); }
        for (int32 i = 0; i < factory->countClasses(); ++i)
        {
            PClassInfo c {};
            factory->getClassInfo (i, &c);
            if (std::strcmp (c.category, kVstAudioEffectClass) == 0)
            {
                void* p = nullptr;
                if (factory->createInstance (c.cid, Vst::IComponent::iid, &p) == kResultOk) component = static_cast<Vst::IComponent*> (p);
                break;
            }
        }
        if (component == nullptr) return;
        component->initialize (static_cast<Vst::IHostApplication*> (host));
        processor = ask<Vst::IAudioProcessor> (component);
        TUID cid {};
        if (component->getControllerClassId (cid) == kResultOk)
        {
            void* p = nullptr;
            if (factory->createInstance (cid, Vst::IEditController::iid, &p) == kResultOk) controller = static_cast<Vst::IEditController*> (p);
        }
        if (controller == nullptr) controller = ask<Vst::IEditController> (component);
        else controller->initialize (static_cast<Vst::IHostApplication*> (host));
        if (controller == nullptr) return;
        controller->setComponentHandler (handler);
        auto* a = ask<Vst::IConnectionPoint> (component);
        auto* b = ask<Vst::IConnectionPoint> (controller);
        if (a != nullptr && b != nullptr && (void*) a != (void*) b) { a->connect (b); b->connect (a); joined = true; }
        if (a != nullptr) a->release();
        if (b != nullptr) b->release();
        Stream s;
        if (component->getState (&s) == kResultOk) { s.seek (0, IBStream::kIBSeekSet, nullptr); controller->setComponentState (&s); }
    }

    ~Opened()
    {
        if (joined)
        {
            auto* a = ask<Vst::IConnectionPoint> (component);
            auto* b = ask<Vst::IConnectionPoint> (controller);
            if (a != nullptr && b != nullptr) { a->disconnect (b); b->disconnect (a); }
            if (a != nullptr) a->release();
            if (b != nullptr) b->release();
        }
        if (controller != nullptr) { controller->setComponentHandler (nullptr); controller->terminate(); controller->release(); }
        if (processor != nullptr) processor->release();
        if (component != nullptr) { component->terminate(); component->release(); }
        handler->release();
        host->release();
    }
};

// ---- what a host sees, line by line ----

std::vector<std::string> surface (const std::string& path)
{
    std::vector<std::string> out;
    auto add = [&] (const std::string& s) { out.push_back (s); };
    Opened p (path);
    if (p.factory == nullptr) { add ("no factory"); return out; }

    PFactoryInfo fi {};
    p.factory->getFactoryInfo (&fi);
    add (std::string ("factory ") + fi.vendor + " | " + fi.url + " | " + fi.email + " | flags " + std::to_string (fi.flags));
    auto* f2 = ask<IPluginFactory2> (p.factory);
    for (int32 i = 0; i < p.factory->countClasses(); ++i)
    {
        PClassInfo c {};
        p.factory->getClassInfo (i, &c);
        add ("class " + hex (c.cid, 16) + " " + c.category + " | " + c.name + " | cardinality " + std::to_string (c.cardinality));
        PClassInfo2 c2 {};
        if (f2 != nullptr && f2->getClassInfo2 (i, &c2) == kResultOk)
            add (std::string ("  ") + c2.subCategories + " | " + c2.vendor + " | " + c2.version + " | " + c2.sdkVersion + " | flags " + std::to_string (c2.classFlags));
    }
    if (f2 != nullptr) f2->release();
    if (p.component == nullptr || p.controller == nullptr) { add ("not opened"); return out; }

    TUID cid {};
    p.component->getControllerClassId (cid);
    add ("controller " + hex (cid, 16));
    for (auto type : { Vst::kAudio, Vst::kEvent })
        for (auto dir : { Vst::kInput, Vst::kOutput })
        {
            const auto n = p.component->getBusCount (type, dir);
            add ("buses " + std::to_string (type) + " " + std::to_string (dir) + ": " + std::to_string (n));
            for (int32 i = 0; i < n; ++i)
            {
                Vst::BusInfo b {};
                p.component->getBusInfo (type, dir, i, b);
                add ("  " + utf8 (b.name) + " channels " + std::to_string (b.channelCount) + " type " + std::to_string (b.busType) + " flags " + std::to_string (b.flags));
            }
        }
    if (p.processor != nullptr)
    {
        add ("32-bit " + std::to_string (p.processor->canProcessSampleSize (Vst::kSample32)) + ", 64-bit " + std::to_string (p.processor->canProcessSampleSize (Vst::kSample64)));
        add ("latency " + std::to_string (p.processor->getLatencySamples()) + ", tail " + std::to_string (p.processor->getTailSamples()));
        for (auto dir : { Vst::kInput, Vst::kOutput })
            for (int32 i = 0; i < p.component->getBusCount (Vst::kAudio, dir); ++i)
            {
                Vst::SpeakerArrangement a = 0;
                const auto r = p.processor->getBusArrangement (dir, i, a);
                add ("arrangement " + std::to_string (dir) + " " + std::to_string (i) + ": " + std::to_string (r) + " " + std::to_string (a));
            }
    }

    const auto params = p.controller->getParameterCount();
    add ("parameters " + std::to_string (params));
    for (int32 i = 0; i < params; ++i)
    {
        Vst::ParameterInfo pi {};
        p.controller->getParameterInfo (i, pi);
        add ("param " + std::to_string (pi.id) + " " + utf8 (pi.title) + " | " + utf8 (pi.shortTitle) + " | " + utf8 (pi.units) + " | steps " + std::to_string (pi.stepCount)
             + " | default " + num (pi.defaultNormalizedValue) + " | unit " + std::to_string (pi.unitId) + " | flags " + std::to_string (pi.flags)
             + " | now " + num (p.controller->getParamNormalized (pi.id)));
        for (double v : { 0.0, 0.13, 0.5, 0.501, 0.87, 1.0 })
        {
            Vst::String128 s {};
            p.controller->getParamStringByValue (pi.id, v, s);
            Vst::ParamValue back = -1;
            const auto r = p.controller->getParamValueByString (pi.id, s, back);
            add ("  " + num (v) + " \"" + utf8 (s) + "\" plain " + num (p.controller->normalizedParamToPlain (pi.id, v)) + " to " + num (p.controller->plainParamToNormalized (pi.id, v))
                 + " back " + std::to_string (r) + " " + num (back));
        }
    }
    if (auto* units = ask<Vst::IUnitInfo> (p.controller))
    {
        add ("units " + std::to_string (units->getUnitCount()) + ", selected " + std::to_string (units->getSelectedUnit()));
        for (int32 i = 0; i < units->getUnitCount(); ++i)
        {
            Vst::UnitInfo u {};
            units->getUnitInfo (i, u);
            add ("  unit " + std::to_string (u.id) + " in " + std::to_string (u.parentUnitId) + " " + utf8 (u.name) + " list " + std::to_string (u.programListId));
        }
        add ("program lists " + std::to_string (units->getProgramListCount()));
        for (int32 i = 0; i < units->getProgramListCount(); ++i)
        {
            Vst::ProgramListInfo l {};
            units->getProgramListInfo (i, l);
            add ("  list " + std::to_string (l.id) + " " + utf8 (l.name) + " " + std::to_string (l.programCount));
            for (int32 k = 0; k < l.programCount; ++k)
            {
                Vst::String128 s {};
                units->getProgramName (l.id, k, s);
                add ("    " + utf8 (s));
            }
            add ("  pitch names " + std::to_string (units->hasProgramPitchNames (l.id, 0)));
        }
        Vst::UnitID u = -5;
        add ("unit by bus " + std::to_string (units->getUnitByBus (Vst::kAudio, Vst::kInput, 0, 0, u)) + " " + std::to_string (u));
        units->release();
    }
    else add ("no units");
    if (auto* midi = ask<Vst::IMidiMapping> (p.controller))
    {
        std::string m = "midi mapping:";
        for (int16 cc : { 0, 1, 7, 64, 120, 127, 128, 129, 130 })
        {
            Vst::ParamID id = 0;
            const auto r = midi->getMidiControllerAssignment (0, 0, cc, id);
            m += " " + std::to_string (cc) + "=" + (r == kResultOk ? std::to_string (id) : std::string ("-"));
        }
        add (m);
        midi->release();
    }
    else add ("no midi mapping");

    if (auto* view = p.controller->createView (Vst::ViewType::kEditor))
    {
        ViewRect r {};
        view->getSize (&r);
        add ("view " + std::to_string (r.getWidth()) + " x " + std::to_string (r.getHeight()) + " at " + std::to_string (r.left) + "," + std::to_string (r.top)
             + " resizes " + std::to_string (view->canResize())
             + " NSView " + std::to_string (view->isPlatformTypeSupported (kPlatformTypeNSView))
             + " HWND " + std::to_string (view->isPlatformTypeSupported (kPlatformTypeHWND))
             + " X11 " + std::to_string (view->isPlatformTypeSupported (kPlatformTypeX11EmbedWindowID)));
        view->release();
    }
    else add ("no view");

    Stream cs, es;
    add ("component state " + std::to_string (p.component->getState (&cs)) + " " + hex (cs.bytes.data(), cs.bytes.size()));
    add ("controller state " + std::to_string (p.controller->getState (&es)) + " " + hex (es.bytes.data(), es.bytes.size()));
    settle (50);
    for (auto& s : p.said) add ("said " + s);
    return out;
}

// ---- its sound, MIDI and what it says while playing ----

std::vector<std::string> played (const std::string& path, bool everyBus)
{
    std::vector<std::string> out;
    Opened p (path);
    if (p.processor == nullptr) { out.push_back ("not opened"); return out; }
    constexpr int block = 256, rate = 48000;
    Vst::ProcessSetup setup { Vst::kRealtime, Vst::kSample32, block, (Vst::SampleRate) rate };
    out.push_back ("setup " + std::to_string (p.processor->setupProcessing (setup)));
    // The main buses and MIDI turned on, as hosts do; the second ones when asked.
    p.component->activateBus (Vst::kAudio, Vst::kInput, 0, true);
    p.component->activateBus (Vst::kAudio, Vst::kOutput, 0, true);
    p.component->activateBus (Vst::kEvent, Vst::kInput, 0, true);
    p.component->activateBus (Vst::kEvent, Vst::kOutput, 0, true);
    if (everyBus)
    {
        p.component->activateBus (Vst::kAudio, Vst::kInput, 1, true);
        p.component->activateBus (Vst::kAudio, Vst::kOutput, 1, true);
    }
    // Which parameter is which, by name.
    std::map<std::string, Vst::ParamID> id;
    for (int32 i = 0; i < p.controller->getParameterCount(); ++i)
    {
        Vst::ParameterInfo pi {};
        p.controller->getParameterInfo (i, pi);
        id[utf8 (pi.title)] = pi.id;
    }
    out.push_back ("active " + std::to_string (p.component->setActive (true)) + ", processing " + std::to_string (p.processor->setProcessing (true)));

    // Every bus given, as hosts give them: one that's off has its channels empty, marked silent.
    const int ins = everyBus ? 2 : 1, outs = everyBus ? 2 : 1;
    std::vector<std::vector<float>> inData ((size_t) ins * 2, std::vector<float> (block)), outData ((size_t) outs * 2, std::vector<float> (block));
    std::vector<float*> inPtr (4, nullptr), outPtr (4, nullptr);
    for (size_t c = 0; c < inData.size(); ++c) inPtr[c] = inData[c].data();
    for (size_t c = 0; c < outData.size(); ++c) outPtr[c] = outData[c].data();
    std::vector<Vst::AudioBusBuffers> inBuses (2), outBuses (2);
    for (int b = 0; b < 2; ++b)
    {
        inBuses[(size_t) b].numChannels = 2; inBuses[(size_t) b].channelBuffers32 = inPtr.data() + b * 2;
        outBuses[(size_t) b].numChannels = 2; outBuses[(size_t) b].channelBuffers32 = outPtr.data() + b * 2;
        if (b >= ins) inBuses[(size_t) b].silenceFlags = ~uint64 (0);
        if (b >= outs) outBuses[(size_t) b].silenceFlags = ~uint64 (0);
    }

    int64 sample = 0;
    for (int k = 0; k < 8; ++k)
    {
        for (int c = 0; c < ins * 2; ++c)
            for (int i = 0; i < block; ++i)
                inData[(size_t) c][(size_t) i] = 0.3f * (float) std::sin (0.01 * (double) (sample + i) * (1 + c)) * (c >= 2 ? 0.5f : 1.0f);
        Events in, outEvents;
        Changes changes, outChanges;
        auto note = [&] (bool on, int pitch, float velocity, int at)
        {
            Vst::Event e {};
            e.sampleOffset = at;
            e.type = on ? Vst::Event::kNoteOnEvent : Vst::Event::kNoteOffEvent;
            if (on) { e.noteOn.channel = 0; e.noteOn.pitch = (int16) pitch; e.noteOn.velocity = velocity; e.noteOn.noteId = -1; }
            else { e.noteOff.channel = 0; e.noteOff.pitch = (int16) pitch; e.noteOff.velocity = velocity; e.noteOff.noteId = -1; }
            in.list.push_back (e);
        };
        auto set = [&] (const std::string& name, int at, double v)
        {
            int32 qi = 0, pi = 0;
            if (auto i = id.find (name); i != id.end()) changes.addParameterData (i->second, qi)->addPoint (at, v, pi);
        };
        if (k == 0) { note (true, 60, 0.8f, 5); note (true, 67, 0.5f, 100); }
        if (k == 1) { set ("Gain", 0, 0.3); note (true, 127, 0.5f, 10); }
        if (k == 2) { set ("Mode", 40, 0.5); note (false, 60, 0.0f, 30); }
        if (k == 3) { set ("Invert", 0, 1.0); set ("Mode", 0, 1.0); }
        if (k == 4) { set ("Latency", 0, 0.5); set ("Invert", 0, 0.0); set ("Mode", 0, 0.0); }
        if (k == 5) { set ("Edit", 0, 0.8); }   // the ARA test plug-in's one knob
        if (k == 6) { set ("Bypass", 0, 1.0); }
        if (k == 7) { set ("Bypass", 0, 0.0); set ("Program", 0, 1.0); }
        Vst::ProcessContext context {};
        context.state = Vst::ProcessContext::kPlaying | Vst::ProcessContext::kProjectTimeMusicValid | Vst::ProcessContext::kTempoValid;
        context.sampleRate = rate;
        context.projectTimeSamples = sample;
        context.tempo = 120;
        context.projectTimeMusic = (double) sample / rate * 2.0;
        Vst::ProcessData d;
        d.processMode = Vst::kRealtime;
        d.symbolicSampleSize = Vst::kSample32;
        d.numSamples = block;
        // The plug-in's own buses (the last block, one too many for one with fewer: refused).
        d.numInputs = k == 7 ? 2 : std::min<int32> (2, p.component->getBusCount (Vst::kAudio, Vst::kInput));
        d.numOutputs = k == 7 ? 2 : std::min<int32> (2, p.component->getBusCount (Vst::kAudio, Vst::kOutput));
        d.inputs = inBuses.data();
        d.outputs = outBuses.data();
        d.inputEvents = &in;
        d.outputEvents = &outEvents;
        d.inputParameterChanges = &changes;
        d.outputParameterChanges = &outChanges;
        d.processContext = &context;
        // On a thread of its own, as a host's audio thread: not the message thread.
        tresult r = kResultFalse;
        std::thread audio ([&] { r = p.processor->process (d); });
        audio.join();
        std::string line = "block " + std::to_string (k) + ": " + std::to_string (r);
        for (int c = 0; c < outs * 2; ++c)
        {
            uint64_t h = 1469598103934665603ull;
            for (float v : outData[(size_t) c]) { uint32_t bits; std::memcpy (&bits, &v, 4); h = (h ^ bits) * 1099511628211ull; }
            line += " " + num (outData[(size_t) c][0]) + "/" + num (outData[(size_t) c][block - 1]) + "#" + std::to_string (h % 1000000);
        }
        out.push_back (line);
        for (auto& e : outEvents.list)
            out.push_back ("  event " + std::to_string (e.type) + " at " + std::to_string (e.sampleOffset)
                           + (e.type == Vst::Event::kNoteOnEvent ? " on " + std::to_string (e.noteOn.pitch) + " " + num (e.noteOn.velocity) + " ch " + std::to_string (e.noteOn.channel)
                              : e.type == Vst::Event::kNoteOffEvent ? " off " + std::to_string (e.noteOff.pitch) + " " + num (e.noteOff.velocity) + " ch " + std::to_string (e.noteOff.channel)
                              : std::string()));
        for (auto* q : outChanges.queues)
            for (auto& [at, v] : q->points) out.push_back ("  out change " + std::to_string (q->id) + " at " + std::to_string (at) + " " + num (v));
        out.push_back ("  latency " + std::to_string (p.processor->getLatencySamples()));
        settle (30);
        for (auto& s : p.said) out.push_back ("  said " + s);
        p.said.clear();
        sample += block;
    }
    p.processor->setProcessing (false);
    p.component->setActive (false);
    // Its state after it all, and that state given back to a fresh one.
    Stream s;
    p.component->getState (&s);
    out.push_back ("state " + hex (s.bytes.data(), s.bytes.size()));
    {
        Opened q (path);
        s.seek (0, IBStream::kIBSeekSet, nullptr);
        out.push_back ("set state " + std::to_string (q.component->setState (&s)));
        s.seek (0, IBStream::kIBSeekSet, nullptr);
        out.push_back ("controller set " + std::to_string (q.controller->setComponentState (&s)));
        Stream again;
        q.component->getState (&again);
        out.push_back ("state again " + hex (again.bytes.data(), again.bytes.size()));
        for (int32 i = 0; i < q.controller->getParameterCount(); ++i)
        {
            Vst::ParameterInfo pi {};
            q.controller->getParameterInfo (i, pi);
            out.push_back ("  " + utf8 (pi.title) + " " + num (q.controller->getParamNormalized (pi.id)));
        }
        settle (30);
        for (auto& x : q.said) out.push_back ("  said " + x);
    }
    return out;
}

#if defined (KALIBRE_JUCE_MADE_ARA_TEST_VST3) && defined (KALIBRE_ARA_TEST_VST3)
// ---- the ARA test plug-in: what its VST3 shows a host, then its ARA side ----

std::string araFactoryLines (const ARA::ARAFactory* f)
{
    if (f == nullptr) return "no ARA factory";
    std::string s = "ARA factory size " + std::to_string (f->structSize) + " api " + std::to_string (f->lowestSupportedApiGeneration)
                  + ".." + std::to_string (f->highestSupportedApiGeneration) + " | " + f->factoryID + " | " + f->plugInName + " | " + f->manufacturerName
                  + " | " + f->informationURL + " | " + f->version + " | " + f->documentArchiveID + " | compatible";
    for (ARA::ARASize i = 0; i < f->compatibleDocumentArchiveIDsCount; ++i) s += std::string (" ") + f->compatibleDocumentArchiveIDs[i];
    s += " | content";
    for (ARA::ARASize i = 0; i < f->analyzeableContentTypesCount; ++i) s += " " + std::to_string (f->analyzeableContentTypes[i]);
    s += " | transformations " + std::to_string (f->supportedPlaybackTransformationFlags);
    if (f->structSize > offsetof (ARA::ARAFactory, supportsStoringAudioFileChunks)) s += " | chunks " + std::to_string (f->supportsStoringAudioFileChunks);
    s += std::string (" | calls ") + (f->initializeARAWithConfiguration != nullptr ? "i" : "-") + (f->uninitializeARA != nullptr ? "u" : "-")
       + (f->createDocumentControllerWithDocument != nullptr ? "c" : "-");
    return s;
}

std::vector<std::string> araSurface (const std::string& path)
{
    auto out = surface (path);
    auto add = [&] (const std::string& s) { out.push_back (s); };
    static const TUID mainFactoryIid = INLINE_UID (0xDB2A1669, 0xFAFD42A5, 0xA82F864F, 0x7B6872EA);
    static const TUID entryIid = INLINE_UID (0x12814E54, 0xA1CE4076, 0x82B96813, 0x16950BD6);
    static const TUID entry2Iid = INLINE_UID (0xCD9A5913, 0xC9EB46D7, 0x96CA53AD, 0xD1DB89F5);
    static const TUID embeddingIid = INLINE_UID (0xda57e6d1, 0x1f3242d1, 0xad9c1a82, 0xfdb95695);   // PreSonus's IPlugInViewEmbedding
    Opened p (path);
    if (p.factory == nullptr || p.component == nullptr || p.controller == nullptr) { add ("not opened"); return out; }
    const ARA::ARAFactory* fromMain = nullptr;
    for (int32 i = 0; i < p.factory->countClasses(); ++i)
    {
        PClassInfo c {};
        p.factory->getClassInfo (i, &c);
        if (std::strcmp (c.category, kARAMainFactoryClass) != 0) continue;
        void* m = nullptr;
        const auto r = p.factory->createInstance (c.cid, mainFactoryIid, &m);
        add ("main factory made " + std::to_string (r));
        if (r == kResultOk && m != nullptr)
        {
            auto* main = static_cast<ARA::IMainFactory*> (m);
            fromMain = main->getFactory();
            add ("  " + araFactoryLines (fromMain));
            auto askFor = [&] (const char* what, const TUID iid)
            {
                void* again = nullptr;
                add (std::string ("  asked for ") + what + ": " + std::to_string (main->queryInterface (iid, &again)));
                if (again != nullptr) static_cast<FUnknown*> (again)->release();
            };
            askFor ("itself", mainFactoryIid);
            askFor ("FUnknown", FUnknown::iid);
            askFor ("entry point", entryIid);
            main->release();
        }
    }
    void* e1 = nullptr;
    void* e2 = nullptr;
    const auto r1 = p.component->queryInterface (entryIid, &e1), r2 = p.component->queryInterface (entry2Iid, &e2);
    add ("entry point " + std::to_string (r1) + ", entry point 2 " + std::to_string (r2));
    if (e1 != nullptr)
    {
        auto* entry = static_cast<ARA::IPlugInEntryPoint*> (e1);
        const auto* f = entry->getFactory();
        add ("  " + araFactoryLines (f) + (f == fromMain ? " (the main factory's)" : " (not the main factory's)"));
        entry->release();
    }
    if (e2 != nullptr) static_cast<ARA::IPlugInEntryPoint2*> (e2)->release();
    void* v = nullptr;
    const auto rv = p.controller->queryInterface (embeddingIid, &v);
    add ("view embedding " + std::to_string (rv));
    if (v != nullptr)
    {
        struct Embedding : FUnknown
        {
            virtual TBool PLUGIN_API isViewEmbeddingSupported() = 0;
            virtual tresult PLUGIN_API setViewIsEmbedded (IPlugView*, TBool) = 0;
        };
        auto* embedding = static_cast<Embedding*> (v);
        add ("  supported " + std::to_string (embedding->isViewEmbeddingSupported()) + ", embedded " + std::to_string (embedding->setViewIsEmbedded (nullptr, true)));
        embedding->release();
    }
    return out;
}
#endif

// The lists side by side: every line that differs, and how many.
int compare (const char* what, const std::vector<std::string>& juce, const std::vector<std::string>& own)
{
    int differ = 0;
    if (std::getenv ("KALIBRE_SHOW_SURFACE") != nullptr)   // the whole of JUCE's, to read
        for (auto& line : juce) std::printf ("    | %s\n", line.c_str());
    for (size_t i = 0; i < std::max (juce.size(), own.size()); ++i)
    {
        const auto a = i < juce.size() ? juce[i] : std::string ("(nothing)");
        const auto b = i < own.size() ? own[i] : std::string ("(nothing)");
        if (a != b)
        {
            if (++differ <= 40) std::printf ("    %s line %d\n      JUCE's: %s\n      own:    %s\n", what, (int) i + 1, a.c_str(), b.c_str());
        }
    }
    std::printf ("    %s: %d lines, %d differ\n", what, (int) juce.size(), differ);
    return differ;
}
} // namespace

TEST ("test plug-ins (0199, layer 7): Kalibre's own test VST3 shows a host everything as JUCE's made one does: its factory, buses, parameters and their words, units, programs, window and state")
{
    const auto juce = surface (KALIBRE_JUCE_MADE_TEST_VST3), own = surface (KALIBRE_TEST_VST3);
    CHECK (juce.size() > 20);
    CHECK_EQ (compare ("surface", juce, own), 0);
}

TEST ("test plug-ins (0199, layer 7): Kalibre's own test VST3 plays as JUCE's made one does, sample for sample: sound, notes out, parameters, latency, bypass, programs and state")
{
    for (bool every : { false, true })
    {
        const auto juce = played (KALIBRE_JUCE_MADE_TEST_VST3, every), own = played (KALIBRE_TEST_VST3, every);
        CHECK (juce.size() > 10);
        CHECK_EQ (compare (every ? "every bus" : "main bus", juce, own), 0);
    }
}
#if defined (KALIBRE_JUCE_MADE_ARA_TEST_VST3) && defined (KALIBRE_ARA_TEST_VST3)
TEST ("test plug-ins (0199, layer 7): Kalibre's own ARA test VST3 shows a host everything as JUCE's made one does: its factory, buses, parameters, state, ARA factory and entry points")
{
    const auto juce = araSurface (KALIBRE_JUCE_MADE_ARA_TEST_VST3), own = araSurface (KALIBRE_ARA_TEST_VST3);
    CHECK (juce.size() > 20);
    CHECK_EQ (compare ("ARA surface", juce, own), 0);
}

TEST ("test plug-ins (0199, layer 7): Kalibre's own ARA test VST3 plays as JUCE's made one does outside ARA, sample for sample: silence, bypass, its knob and state")
{
    const auto juce = played (KALIBRE_JUCE_MADE_ARA_TEST_VST3, false), own = played (KALIBRE_ARA_TEST_VST3, false);
    CHECK (juce.size() > 10);
    CHECK_EQ (compare ("ARA played", juce, own), 0);
}
#endif
#endif
