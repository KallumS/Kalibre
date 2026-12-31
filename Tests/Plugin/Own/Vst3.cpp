/*
    Kalibre Test Plugin as a VST3, on VST3's own interfaces (stage 6, 0199
    layer 7, piece 4; docs/framework/test-plugins.md), as a host has always
    seen it: its class IDs, buses, parameters (its six, then Bypass and
    Program, then 2,080 stand-ins for MIDI controllers), units, programs,
    state bytes and its calls back to the host at the same moments
    (Tests/App/TestOwnTestPlugins.cpp compares them with the kept answers,
    line by line).

    The component and controller share one plug-in (handed over when they're
    joined); a parameter changed on the audio thread goes back in the block's
    output changes, one changed on the message thread straight to the host
    (performEdit); a change the host made isn't echoed.
*/
#include "Core.h"
#include "RunLoopLinux.h"
#include "View.h"

#include <cmath>
#include <cstdlib>
#include <fstream>
#include <optional>

#include <pluginterfaces/base/funknown.h>
#include <pluginterfaces/base/ibstream.h>
#include <pluginterfaces/base/ipluginbase.h>
#include <pluginterfaces/base/ustring.h>
#include <pluginterfaces/gui/iplugview.h>
#include <pluginterfaces/gui/iplugviewcontentscalesupport.h>
#include <pluginterfaces/vst/ivstaudioprocessor.h>
#include <pluginterfaces/vst/ivstchannelcontextinfo.h>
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
#include <pluginterfaces/vst/ivstremapparamid.h>
#include <pluginterfaces/vst/vstspeaker.h>
#include <pluginterfaces/vst/vsttypes.h>

#include <map>
#include <mutex>

using namespace Steinberg;

// The window's interfaces' IDs (the SDK's vstinitiids.cpp has the rest).
namespace Steinberg
{
DEF_CLASS_IID (IPlugView)
DEF_CLASS_IID (IPlugViewContentScaleSupport)
#if ! defined (__APPLE__) && ! defined (_WIN32)
namespace Linux   // the host's run loop's (RunLoopLinux.h): without them the plug-in doesn't load (Build 895)
{
DEF_CLASS_IID (IEventHandler)
DEF_CLASS_IID (IRunLoop)
}
#endif
}

#if defined (__APPLE__) || defined (__linux__)
 #define KT_EXPORT extern "C" __attribute__ ((visibility ("default")))
#else
 #define KT_EXPORT extern "C" __declspec (dllexport)
#endif

namespace kaltest
{
namespace
{
// ---- its IDs, from its words, its maker's code and its own, in VST3's byte order on each system ----

void makeId (TUID out, uint32_t word0, uint32_t word1)
{
    const uint32_t maker = 'Klbr', code = 'KTst';
    auto byte = [] (uint32_t w, int i) { return (char) ((w >> (i * 8)) & 0xff); };
   #if defined (_WIN32)
    const int a[4] = { 0, 1, 2, 3 }, b[4] = { 2, 3, 0, 1 };
   #else
    const int a[4] = { 3, 2, 1, 0 }, b[4] = { 3, 2, 1, 0 };
   #endif
    for (int i = 0; i < 4; ++i)
    {
        out[i] = byte (word0, a[i]);
        out[4 + i] = byte (word1, b[i]);
        out[8 + i] = byte (maker, 3 - i);
        out[12 + i] = byte (code, 3 - i);
    }
}

struct Ids
{
    TUID component, controller, shared;
    Ids()
    {
        makeId (component, 0xABCDEF01, 0x9182FAEB);
        makeId (controller, 0xABCDEF01, 0x1234ABCD);
        makeId (shared, 0x0101ABAB, 0xABCDEF01);   // the shared plug-in's, for handing it over
    }
};
const Ids& ids() { static Ids i; return i; }

bool same (const TUID a, const TUID b) { return std::memcmp (a, b, sizeof (TUID)) == 0; }

void toString128 (Vst::String128 out, const std::string& s)
{
    // UTF-8 to UTF-16, cut to fit, ended by a 0.
    size_t o = 0;
    for (size_t i = 0; i < s.size() && o < 127;)
    {
        uint32_t c = (unsigned char) s[i];
        int extra = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : c >= 0xc0 ? 1 : 0;
        if (extra > 0) c &= (0x3f >> extra);
        ++i;
        for (int k = 0; k < extra && i < s.size(); ++k, ++i) c = (c << 6) | ((unsigned char) s[i] & 0x3f);
        out[o++] = (Vst::TChar) c;
    }
    out[o] = 0;
}

std::string fromString128 (const Vst::TChar* t)
{
    std::string s;
    for (int i = 0; t[i] != 0 && i < 128; ++i)
    {
        const uint32_t c = (uint16_t) t[i];
        if (c < 0x80) s += (char) c;
        else if (c < 0x800) { s += (char) (0xc0 | (c >> 6)); s += (char) (0x80 | (c & 0x3f)); }
        else { s += (char) (0xe0 | (c >> 12)); s += (char) (0x80 | ((c >> 6) & 0x3f)); s += (char) (0x80 | (c & 0x3f)); }
    }
    return s;
}

template <typename... Is>
struct Com : Is...
{
    std::atomic<uint32> refs { 1 };
    virtual ~Com() = default;
    uint32 PLUGIN_API addRef() override { return ++refs; }
    uint32 PLUGIN_API release() override { const auto r = --refs; if (r == 0) delete this; return r; }
};

template <typename T>
T* ask (FUnknown* from, const TUID iid)
{
    void* p = nullptr;
    if (from == nullptr || from->queryInterface (iid, &p) != kResultOk) return nullptr;
    return static_cast<T*> (p);
}

thread_local bool inParameterChangedCallback = false;
struct InCallback
{
    bool was = inParameterChangedCallback;
    InCallback() { inParameterChangedCallback = true; }
    ~InCallback() { inParameterChangedCallback = was; }
};

constexpr Vst::ParamID programParamId = 0x70727374;          // 'prst'
constexpr Vst::ParamID bypassParamId = 0x62797073;           // 'byps'
constexpr Vst::ParamID midiControllerOffset = 0x6d636d00;    // 'mdm\0'
constexpr int midiChannels = 16;

class Controller;

// ---- the plug-in shared by both halves, with Bypass and Program and each one's VST3 ID ----

struct Shared final : Com<FUnknown>
{
    TestPlugin plugin;
    std::unique_ptr<Param> bypass = boolParam ("byps", "Bypass", false);
    std::unique_ptr<Param> program = intParam ("juceProgramParameter", "Program", 0, 2, 0);
    std::vector<Param*> all;                        // the plug-in's, then Bypass, then Program
    std::vector<Vst::ParamID> idOf;
    std::vector<std::atomic<float>> cached;
    std::vector<std::atomic<bool>> cachedSet;
    std::atomic<Controller*> controller { nullptr };

    Shared() : cached (8), cachedSet (8)
    {
        for (auto& p : plugin.params) all.push_back (p.get());
        all.push_back (bypass.get());
        all.push_back (program.get());
        for (auto* p : all)
        {
            Vst::ParamID id = (Vst::ParamID) (hashCode (p->id) & 0x7fffffff);
            if (p == bypass.get()) id = bypassParamId;
            if (p == program.get()) id = programParamId;
            idOf.push_back (id);
        }
        for (size_t i = 0; i < all.size(); ++i)
        {
            cached[i] = 0;
            cachedSet[i] = false;
            all[i]->changed = [this, i] (Param&, float v) { told ((int) i, v); };
        }
    }

    tresult PLUGIN_API queryInterface (const TUID iid, void** obj) override
    {
        if (same (iid, ids().shared) || same (iid, FUnknown::iid)) { *obj = this; addRef(); return kResultOk; }
        *obj = nullptr;
        return kNoInterface;
    }

    Param* paramFor (Vst::ParamID id) const
    {
        for (size_t i = 0; i < idOf.size(); ++i) if (idOf[i] == id) return all[i];
        return nullptr;
    }
    int indexOf (Vst::ParamID id) const
    {
        for (size_t i = 0; i < idOf.size(); ++i) if (idOf[i] == id) return (int) i;
        return -1;
    }
    static Vst::UnitID unitOf (const Param& p) { return p.group == 1 ? (Vst::UnitID) (hashCode (TestPlugin::groupId) & 0x7fffffff) : Vst::kRootUnitId; }

    void told (int index, float v);   // a parameter changed itself (the controller hears it)

    // A change the host made, not told back to it.
    static void setFromHost (Param& p, float v)
    {
        if (approximatelyEqual (p.getValue(), v)) return;
        InCallback scope;
        p.setValueNotifyingHost (v);
    }
};

// ---- the controller ----

struct ParamInfo
{
    Vst::ParameterInfo info {};
    double normalized = 0;
    enum class Kind { plugin, program, midi } kind = Kind::plugin;
    Param* param = nullptr;
};

class View;

class Controller final : public Com<Vst::IEditController, Vst::IEditController2, Vst::IConnectionPoint, Vst::IMidiMapping,
                                    Vst::IUnitInfo, Vst::IRemapParamID, Vst::ChannelContext::IInfoListener,
                                    Vst::INoteExpressionController, Vst::INoteExpressionPhysicalUIMapping>
{
public:
    std::atomic<bool> playing { false };
    bool inSetState = false;

    explicit Controller (FUnknown* hostContext) : host (hostContext), hostLoop (hostContext) { if (host != nullptr) host->addRef(); rememberMessageThread(); }
    ~Controller() override
    {
        if (shared != nullptr) { shared->controller = nullptr; shared->release(); }
        if (handler != nullptr) handler->release();
        if (host != nullptr) host->release();
    }

    tresult PLUGIN_API queryInterface (const TUID iid, void** obj) override
    {
        auto give = [&] (FUnknown* p) { *obj = p; p->addRef(); return kResultOk; };
        if (same (iid, FUnknown::iid) || same (iid, IPluginBase::iid) || same (iid, Vst::IEditController::iid)) return give (static_cast<Vst::IEditController*> (this));
        if (same (iid, Vst::IEditController2::iid)) return give (static_cast<Vst::IEditController2*> (this));
        if (same (iid, Vst::IConnectionPoint::iid)) return give (static_cast<Vst::IConnectionPoint*> (this));
        if (same (iid, Vst::IMidiMapping::iid)) return give (static_cast<Vst::IMidiMapping*> (this));
        if (same (iid, Vst::IUnitInfo::iid)) return give (static_cast<Vst::IUnitInfo*> (this));
        if (same (iid, Vst::IRemapParamID::iid)) return give (static_cast<Vst::IRemapParamID*> (this));
        if (same (iid, Vst::INoteExpressionController::iid)) return give (static_cast<Vst::INoteExpressionController*> (this));
        if (same (iid, Vst::INoteExpressionPhysicalUIMapping::iid)) return give (static_cast<Vst::INoteExpressionPhysicalUIMapping*> (this));
        if (same (iid, Vst::ChannelContext::IInfoListener::iid)) return give (static_cast<Vst::ChannelContext::IInfoListener*> (this));
        if (same (iid, ids().shared) && shared != nullptr) return give (shared);
        *obj = nullptr;
        return kNoInterface;
    }

    // IPluginBase
    tresult PLUGIN_API initialize (FUnknown* context) override
    {
        if (context != nullptr && context != host) { if (host != nullptr) host->release(); host = context; host->addRef(); }
        return kResultTrue;
    }
    tresult PLUGIN_API terminate() override
    {
        if (shared != nullptr) shared->controller = nullptr;
        if (other != nullptr) { other->release(); other = nullptr; }
        return kResultOk;
    }

    // Joined: the component's plug-in taken, or the controller's own address sent for it.
    tresult PLUGIN_API connect (Vst::IConnectionPoint* to) override
    {
        if (to == nullptr || shared != nullptr) return kResultFalse;
        if (other == nullptr) { other = to; other->addRef(); }
        if (auto* s = ask<Shared> (to, ids().shared)) { install (s); s->release(); }
        else sendIntMessage ("KalibreTestController", (int64) (intptr_t) this);
        return kResultTrue;
    }
    tresult PLUGIN_API disconnect (Vst::IConnectionPoint* from) override
    {
        if (other != nullptr && from == other) { other->release(); other = nullptr; }
        return kResultTrue;
    }
    tresult PLUGIN_API notify (Vst::IMessage*) override { return kResultFalse; }

    void install (Shared* s)
    {
        shared = s;
        shared->addRef();
        shared->controller = this;
        auto& plugin = shared->plugin;
        lastLatency = plugin.reportedLatency();
        plugin.latencyChanged = [this] { processorChanged (false, true); };
        plugin.askForMenu = [this] { askForMenu(); };
        if (params.empty())
        {
            for (size_t i = 0; i < shared->all.size(); ++i)
            {
                auto* p = shared->all[i];
                if (p == shared->program.get()) continue;
                ParamInfo pi;
                pi.param = p;
                pi.info.id = shared->idOf[i];
                pi.info.unitId = Shared::unitOf (*p);
                toString128 (pi.info.title, p->getName (128));
                toString128 (pi.info.shortTitle, p->getName (8));
                toString128 (pi.info.units, "");
                pi.info.stepCount = p->isDiscrete() && 0 < p->getNumSteps() && p->getNumSteps() < 0x7fffffff ? p->getNumSteps() - 1 : 0;
                pi.info.defaultNormalizedValue = p->getDefaultValue();
                pi.info.flags = Vst::ParameterInfo::kCanAutomate;
                if (p == shared->bypass.get()) pi.info.flags |= Vst::ParameterInfo::kIsBypass;
                pi.normalized = pi.info.defaultNormalizedValue;
                params.push_back (pi);
            }
            ParamInfo prog;
            prog.kind = ParamInfo::Kind::program;
            prog.info.id = programParamId;
            toString128 (prog.info.title, "Program");
            toString128 (prog.info.shortTitle, "Program");
            toString128 (prog.info.units, "");
            prog.info.stepCount = plugin.getNumPrograms() - 1;
            prog.info.defaultNormalizedValue = (double) plugin.getCurrentProgram() / (double) prog.info.stepCount;
            prog.info.unitId = Vst::kRootUnitId;
            prog.info.flags = Vst::ParameterInfo::kIsProgramChange | Vst::ParameterInfo::kCanAutomate;
            prog.normalized = prog.info.defaultNormalizedValue;
            params.push_back (prog);
            for (int c = 0, p = 0; c < midiChannels; ++c)
                for (int k = 0; k < Vst::kCountCtrlNumber; ++k, ++p)
                {
                    ParamInfo m;
                    m.kind = ParamInfo::Kind::midi;
                    m.info.id = (Vst::ParamID) p + midiControllerOffset;
                    toString128 (m.info.title, "MIDI CC " + std::to_string (c) + "|" + std::to_string (k));
                    m.info.unitId = Vst::kRootUnitId;
                    params.push_back (m);
                }
        }
    }

    // ---- told by the plug-in ----

    void paramChanged (int index, Vst::ParamID id, double v)
    {
        if (inParameterChangedCallback || inSetState) return;
        if (onMessageThread())
        {
            setParamNormalized (id, v);
            performEdit (id, v);
        }
        else if (shared != nullptr && index >= 0)
        {
            shared->cached[(size_t) index] = (float) v;
            shared->cachedSet[(size_t) index] = true;
        }
    }

    // A latency change: the host told on the message thread.
    void processorChanged (bool, bool latency)
    {
        int32 flags = 0;
        if (latency && shared != nullptr && shared->plugin.reportedLatency() != lastLatency)
        {
            flags |= Vst::kLatencyChanged;
            lastLatency = shared->plugin.reportedLatency();
        }
        if (inSetupProcessing) flags &= Vst::kLatencyChanged;
        restart (flags);
    }
    std::atomic<bool> inSetupProcessing { false };

    void restart (int32 flags)
    {
        if (flags == 0) return;
        pendingFlags.fetch_or (flags);
        if (onMessageThread()) flushRestart();
        else
        {
            addRef();
            later ([this] { flushRestart(); release(); });
        }
    }
    void flushRestart()
    {
        const auto flags = pendingFlags.exchange (0);
        if (flags != 0 && handler != nullptr) handler->restartComponent (flags);
    }

    // Note 126: the host's menu asked for, filled with the plug-in's own items, shown; Brightness says whether there was one.
    void askForMenu();

    // ---- IEditController ----

    tresult PLUGIN_API setComponentState (IBStream*) override
    {
        if (shared != nullptr)
            for (size_t i = 0; i < shared->idOf.size(); ++i)
            {
                const auto id = shared->idOf[i];
                const double v = id == programParamId ? plainParamToNormalized (programParamId, shared->plugin.getCurrentProgram())
                                                      : (double) shared->all[i]->getValue();
                setParamNormalized (id, v);
            }
        if (handler != nullptr) handler->restartComponent (Vst::kParamValuesChanged);
        return kResultOk;
    }
    tresult PLUGIN_API setState (IBStream*) override { return kNotImplemented; }
    tresult PLUGIN_API getState (IBStream*) override { return kNotImplemented; }
    int32 PLUGIN_API getParameterCount() override { return (int32) params.size(); }
    tresult PLUGIN_API getParameterInfo (int32 index, Vst::ParameterInfo& info) override
    {
        if (index < 0 || index >= (int32) params.size()) return kResultFalse;
        info = params[(size_t) index].info;
        return kResultTrue;
    }
    tresult PLUGIN_API getParamStringByValue (Vst::ParamID id, Vst::ParamValue v, Vst::String128 out) override
    {
        auto* p = find (id);
        if (p == nullptr) return kResultFalse;
        switch (p->kind)
        {
            case ParamInfo::Kind::plugin: toString128 (out, p->param->getText ((float) v, 128)); break;
            case ParamInfo::Kind::program: toString128 (out, shared->plugin.getProgramName (roundToInt (v * p->info.stepCount))); break;
            case ParamInfo::Kind::midi:
            {
                // Steinberg's Parameter: four places.
                UString wrapper (out, str16BufferSize (Vst::String128));
                if (! wrapper.printFloat (v, 4)) out[0] = 0;
                break;
            }
        }
        return kResultTrue;
    }
    tresult PLUGIN_API getParamValueByString (Vst::ParamID id, Vst::TChar* text, Vst::ParamValue& out) override
    {
        auto* p = find (id);
        if (p == nullptr) return kResultFalse;
        switch (p->kind)
        {
            case ParamInfo::Kind::plugin: out = p->param->getValueForText (fromString128 (text)); return kResultTrue;
            case ParamInfo::Kind::program:
            {
                const auto s = fromString128 (text);
                for (int i = 0; i < shared->plugin.getNumPrograms(); ++i)
                    if (s == shared->plugin.getProgramName (i)) { out = (Vst::ParamValue) i / p->info.stepCount; return kResultTrue; }
                return kResultFalse;
            }
            case ParamInfo::Kind::midi:
            {
                UString wrapper (text, 128);
                return wrapper.scanFloat (out) ? kResultTrue : kResultFalse;
            }
        }
        return kResultFalse;
    }
    Vst::ParamValue PLUGIN_API normalizedParamToPlain (Vst::ParamID id, Vst::ParamValue v) override
    {
        auto* p = find (id);
        if (p != nullptr && p->kind == ParamInfo::Kind::program) return programFromNormalised (*p, v);
        return v;
    }
    Vst::ParamValue PLUGIN_API plainParamToNormalized (Vst::ParamID id, Vst::ParamValue v) override
    {
        auto* p = find (id);
        if (p != nullptr && p->kind == ParamInfo::Kind::program) return v / p->info.stepCount;
        return v;
    }
    Vst::ParamValue PLUGIN_API getParamNormalized (Vst::ParamID id) override
    {
        auto* p = find (id);
        return p != nullptr ? p->normalized : 0.0;
    }
    tresult PLUGIN_API setParamNormalized (Vst::ParamID id, Vst::ParamValue v) override
    {
        auto* p = find (id);
        if (p == nullptr) return kResultFalse;
        switch (p->kind)
        {
            case ParamInfo::Kind::plugin:
                // The processor's only while it isn't playing.
                v = std::max (0.0, std::min (1.0, v));
                if (! approximatelyEqual (v, p->normalized))
                {
                    p->normalized = v;
                    if (! playing) Shared::setFromHost (*p->param, (float) v);
                }
                break;
            case ParamInfo::Kind::program:
            {
                const auto program = programFromNormalised (*p, v);
                if (program != shared->plugin.getCurrentProgram()) shared->plugin.setCurrentProgram (program);
                p->normalized = v;
                break;
            }
            case ParamInfo::Kind::midi: p->normalized = v; break;
        }
        return kResultTrue;
    }
    tresult PLUGIN_API setComponentHandler (Vst::IComponentHandler* h) override
    {
        if (h == handler) return kResultTrue;
        if (handler != nullptr) handler->release();
        handler = h;
        if (handler != nullptr) handler->addRef();
        return kResultTrue;
    }
    IPlugView* PLUGIN_API createView (FIDString name) override;

    // IEditController2
    tresult PLUGIN_API setKnobMode (Vst::KnobMode) override { return kResultFalse; }
    tresult PLUGIN_API openHelp (TBool) override { return kResultFalse; }
    tresult PLUGIN_API openAboutBox (TBool) override { return kResultFalse; }

    // IMidiMapping: every controller on every channel, to the stand-ins (none checked).
    tresult PLUGIN_API getMidiControllerAssignment (int32, int16 channel, Vst::CtrlNumber cc, Vst::ParamID& id) override
    {
        id = midiControllerOffset + (Vst::ParamID) (channel * Vst::kCountCtrlNumber + cc);
        return kResultTrue;
    }
    bool midiControllerFor (Vst::ParamID id, int& channel, int& cc) const
    {
        const auto i = (int64) id - (int64) midiControllerOffset;
        if (i < 0 || i >= midiChannels * Vst::kCountCtrlNumber) return false;
        channel = std::max (1, std::min (16, (int) (i / Vst::kCountCtrlNumber) + 1));
        cc = (int) (i % Vst::kCountCtrlNumber);
        return true;
    }

    // Note expression (0208): a note's tuning and brightness, and a pressure of its own kind,
    // which it says is what pressing a key is.
    static constexpr Vst::NoteExpressionTypeID pressureType = Vst::kCustomStart + 7;
    int32 PLUGIN_API getNoteExpressionCount (int32 bus, int16) override { return bus == 0 ? 3 : 0; }
    tresult PLUGIN_API getNoteExpressionInfo (int32 bus, int16, int32 i, Vst::NoteExpressionTypeInfo& info) override
    {
        if (bus != 0 || i < 0 || i > 2) return kResultFalse;
        info = {};
        info.typeId = i == 0 ? (Vst::NoteExpressionTypeID) Vst::kTuningTypeID : i == 1 ? (Vst::NoteExpressionTypeID) Vst::kBrightnessTypeID : pressureType;
        info.unitId = -1;
        info.valueDesc = { i == 0 ? 0.5 : 0.0, 0.0, 1.0, 0 };
        return kResultOk;
    }
    tresult PLUGIN_API getNoteExpressionStringByValue (int32, int16, Vst::NoteExpressionTypeID, Vst::NoteExpressionValue, Vst::String128) override { return kResultFalse; }
    tresult PLUGIN_API getNoteExpressionValueByString (int32, int16, Vst::NoteExpressionTypeID, const Vst::TChar*, Vst::NoteExpressionValue&) override { return kResultFalse; }
    tresult PLUGIN_API getPhysicalUIMapping (int32 bus, int16, Vst::PhysicalUIMapList& list) override
    {
        if (bus != 0) return kResultFalse;
        for (uint32 i = 0; i < list.count; ++i)
        {
            const auto ui = list.map[i].physicalUITypeID;
            list.map[i].noteExpressionTypeID = ui == Vst::kPUIXMovement ? (Vst::NoteExpressionTypeID) Vst::kTuningTypeID
                                             : ui == Vst::kPUIYMovement ? (Vst::NoteExpressionTypeID) Vst::kBrightnessTypeID : pressureType;
        }
        return kResultTrue;
    }

    // IUnitInfo: the top unit (with the program list) and Tone.
    int32 PLUGIN_API getUnitCount() override { return 2; }
    tresult PLUGIN_API getUnitInfo (int32 index, Vst::UnitInfo& info) override
    {
        if (index == 0)
        {
            info.id = Vst::kRootUnitId;
            info.parentUnitId = Vst::kNoParentUnitId;
            info.programListId = (Vst::ProgramListID) programParamId;
            toString128 (info.name, "Root Unit");
            return kResultTrue;
        }
        if (index == 1)
        {
            info.id = (Vst::UnitID) (hashCode (TestPlugin::groupId) & 0x7fffffff);
            info.parentUnitId = Vst::kRootUnitId;
            info.programListId = Vst::kNoProgramListId;
            toString128 (info.name, TestPlugin::groupName);
            return kResultTrue;
        }
        return kResultFalse;
    }
    int32 PLUGIN_API getProgramListCount() override { return 1; }
    tresult PLUGIN_API getProgramListInfo (int32 index, Vst::ProgramListInfo& info) override
    {
        if (index != 0) { std::memset (&info, 0, sizeof info); return kResultFalse; }
        info.id = (Vst::ProgramListID) programParamId;
        info.programCount = 3;
        toString128 (info.name, "Factory Presets");
        return kResultTrue;
    }
    tresult PLUGIN_API getProgramName (Vst::ProgramListID list, int32 i, Vst::String128 name) override
    {
        if (list == (Vst::ProgramListID) programParamId && i >= 0 && i < 3) { toString128 (name, shared->plugin.getProgramName (i)); return kResultTrue; }
        toString128 (name, "");
        return kResultFalse;
    }
    tresult PLUGIN_API getProgramInfo (Vst::ProgramListID, int32, Vst::CString, Vst::String128) override { return kNotImplemented; }
    tresult PLUGIN_API hasProgramPitchNames (Vst::ProgramListID, int32) override { return kResultFalse; }
    tresult PLUGIN_API getProgramPitchName (Vst::ProgramListID, int32, int16, Vst::String128) override { return kResultFalse; }
    Vst::UnitID PLUGIN_API getSelectedUnit() override { return Vst::kRootUnitId; }
    tresult PLUGIN_API selectUnit (Vst::UnitID) override { return kNotImplemented; }
    tresult PLUGIN_API getUnitByBus (Vst::MediaType, Vst::BusDirection, int32, int32, Vst::UnitID& unit) override { unit = Vst::kRootUnitId; return kResultOk; }
    tresult PLUGIN_API setUnitProgramData (int32, int32, IBStream*) override { return kNotImplemented; }

    // IRemapParamID: no plug-in it replaces.
    tresult PLUGIN_API getCompatibleParamID (const TUID, Vst::ParamID, Vst::ParamID&) override { return kResultFalse; }

    // ChannelContext::IInfoListener: the track's name and colour (the test plug-in keeps neither).
    tresult PLUGIN_API setChannelContextInfos (Vst::IAttributeList*) override { return kResultOk; }

    Shared* shared = nullptr;
    Vst::IComponentHandler* handler = nullptr;
    View* view = nullptr;

private:
    FUnknown* host = nullptr;
    HostLoopUse hostLoop;   // the host's run loop on Linux (RunLoopLinux.h)
    Vst::IConnectionPoint* other = nullptr;
    std::vector<ParamInfo> params;
    std::atomic<int32> pendingFlags { 0 };
    int lastLatency = 0;

    ParamInfo* find (Vst::ParamID id)
    {
        if (id >= midiControllerOffset && id < midiControllerOffset + (Vst::ParamID) (midiChannels * Vst::kCountCtrlNumber))
        {
            const auto k = params.size() - (size_t) (midiChannels * Vst::kCountCtrlNumber) + (size_t) (id - midiControllerOffset);
            return k < params.size() ? &params[k] : nullptr;
        }
        for (auto& p : params) if (p.info.id == id) return &p;
        return nullptr;
    }
    static int32 programFromNormalised (const ParamInfo& p, double v) { return std::min (p.info.stepCount, (int32) (v * (p.info.stepCount + 1))); }

    tresult performEdit (Vst::ParamID id, double v) { return handler != nullptr ? handler->performEdit (id, v) : kResultFalse; }

    void sendIntMessage (const char* id, int64 value)
    {
        auto* app = ask<Vst::IHostApplication> (host, Vst::IHostApplication::iid);
        if (app == nullptr || other == nullptr) { if (app != nullptr) app->release(); return; }
        void* m = nullptr;
        TUID cid, iid;
        std::memcpy (cid, Vst::IMessage::iid, sizeof (TUID));
        std::memcpy (iid, Vst::IMessage::iid, sizeof (TUID));
        if (app->createInstance (cid, iid, &m) == kResultOk && m != nullptr)
        {
            auto* message = static_cast<Vst::IMessage*> (m);
            message->setMessageID (id);
            message->getAttributes()->setInt (id, value);
            other->notify (message);
            message->release();
        }
        app->release();
    }
};

void Shared::told (int index, float v)
{
    if (auto* c = controller.load()) c->paramChanged (index, idOf[(size_t) index], v);
}

// ---- its menu, asked of the host (Steinberg's way), as TestPlugin.cpp's VST3ClientExtensions does ----

struct MenuTarget final : Com<Vst::IContextMenuTarget>
{
    Shared* shared;
    explicit MenuTarget (Shared* s) : shared (s) { shared->addRef(); }
    ~MenuTarget() override { shared->release(); }
    tresult PLUGIN_API queryInterface (const TUID iid, void** obj) override
    {
        if (same (iid, Vst::IContextMenuTarget::iid) || same (iid, FUnknown::iid)) { *obj = this; addRef(); return kResultOk; }
        *obj = nullptr;
        return kNoInterface;
    }
    tresult PLUGIN_API executeMenuItem (int32 tag) override
    {
        shared->plugin.width->setValueNotifyingHost (tag == 7 ? 1.0f : tag == 0 ? 0.5f : 0.0f);
        return kResultOk;
    }
};

void Controller::askForMenu()
{
    if (shared == nullptr) return;
    auto& brightness = *shared->plugin.brightness;
    auto* h3 = ask<Vst::IComponentHandler3> (handler, Vst::IComponentHandler3::iid);
    if (h3 == nullptr) { brightness.setValueNotifyingHost (0.0f); return; }
    auto* menu = h3->createContextMenu (nullptr, nullptr);
    h3->release();
    brightness.setValueNotifyingHost (menu != nullptr ? 1.0f : 0.0f);
    if (menu == nullptr) return;
    auto* target = new MenuTarget (shared);
    auto add = [&] (const char16_t* name, int32 tag, int32 flags)
    {
        Vst::IContextMenuItem item {};
        for (int i = 0; name[i] != 0 && i < 127; ++i) item.name[i] = (Vst::TChar) name[i];
        item.tag = tag;
        item.flags = flags;
        menu->addItem (item, target);
    };
    using Item = Vst::IContextMenuItem;
    add (u"Width", 1, Item::kIsGroupStart & ~Item::kIsDisabled);
    add (u"Half Width", 0, 0);
    add (u"", 2, Item::kIsGroupEnd);
    add (u"", 3, Item::kIsSeparator);
    add (u"Full Width", 7, Item::kIsChecked);
    add (u"Unavailable", 8, Item::kIsDisabled);
    add (u"Taken Out", 9, 0);
    Item gone {};
    gone.tag = 9;
    menu->removeItem (gone, target);
    menu->popup (10, 20);
    target->release();
    menu->release();
}

// ---- its window: its size and rules here, drawn by each system (View*.mm/.cpp) ----

// For the tests (kalibreTest… below).
static int viewsMade = 0, viewsIn = 0;     // windows made, and those put in the host's now
static int closedOutside = 0;              // told they'd gone once they were in no window (0186)
static int jobsDone = 0, jobsTooLate = 0;  // jobs of its own queued: run, and run once its window had gone
static bool asksWhenStretched = false;     // its next window, stretched by the host's view, asks for more (Melodya)
static int asksDeep = 0, asksDeepest = 0;  // how many such asks are inside one another

// In a helper (0192) the tests can't read those: each thing is a line in the file they name instead.
static void tell (const std::string& what)
{
    if (const char* file = std::getenv ("KALIBRE_TEST_TELL"); file != nullptr && *file != 0) std::ofstream (file, std::ios::app) << what << "\n";
}
static void nowIn() { ++viewsIn; tell ("in"); }
static void nowOut() { --viewsIn; tell ("out"); }

class View final : public Com<IPlugView, IPlugViewContentScaleSupport>
{
public:
    explicit View (Controller& c) : controller (c), late (c.shared != nullptr && c.shared->plugin.sizeLate), wide (c.shared != nullptr && c.shared->plugin.staysWide) { controller.addRef(); controller.view = this; }
    ~View() override { if (native != nullptr) nowOut(); native.reset(); frameLoop.reset(); if (controller.view == this) controller.view = nullptr; controller.release(); }

    tresult PLUGIN_API queryInterface (const TUID iid, void** obj) override
    {
        if (same (iid, FUnknown::iid) || same (iid, IPlugView::iid)) { *obj = static_cast<IPlugView*> (this); addRef(); return kResultOk; }
        if (same (iid, IPlugViewContentScaleSupport::iid)) { *obj = static_cast<IPlugViewContentScaleSupport*> (this); addRef(); return kResultOk; }
        *obj = nullptr;
        return kNoInterface;
    }
    tresult PLUGIN_API isPlatformTypeSupported (FIDString type) override
    {
       #if defined (__APPLE__)
        return std::strcmp (type, kPlatformTypeNSView) == 0 ? kResultTrue : kResultFalse;
       #elif defined (_WIN32)
        return std::strcmp (type, kPlatformTypeHWND) == 0 ? kResultTrue : kResultFalse;
       #else
        return std::strcmp (type, kPlatformTypeX11EmbedWindowID) == 0 ? kResultTrue : kResultFalse;
       #endif
    }
    tresult PLUGIN_API attached (void* parent, FIDString type) override
    {
        if (parent == nullptr || isPlatformTypeSupported (type) != kResultTrue || controller.shared == nullptr) return kResultFalse;
        frameLoop.emplace (frame);   // the run loop from the frame
        native = makeNativeView (parent, width, height, controller.shared->plugin);
        if (native != nullptr) nowIn();
        if (native != nullptr && (asksWhenStretched || std::getenv ("KALIBRE_TEST_ASK_WHEN_STRETCHED") != nullptr))
            native->stretch ([this] (int w, int h)
            {
                if (frame == nullptr || inOnSize || asksDeep >= 20) return;   // stopped here: macOS stops the program
                asksDeepest = std::max (asksDeepest, ++asksDeep);
                tell ("asks " + std::to_string (asksDeep));
                ViewRect r (0, 0, w + 60, h + 40);
                frame->resizeView (this, &r);
                --asksDeep;
            });
        if (late && frame != nullptr)   // its size told while it's being attached, as Kontakt 8 does
        {
            known = true;
            ViewRect r (0, 0, width, height);
            frame->resizeView (this, &r);
        }
        return native != nullptr ? kResultTrue : kResultFalse;
    }
    tresult PLUGIN_API removed() override { if (native != nullptr) { nowOut(); if (! native->inWindow()) { ++closedOutside; tell ("outside"); } } native.reset(); frameLoop.reset(); return kResultTrue; }
    tresult PLUGIN_API onWheel (float) override { return kResultFalse; }
    tresult PLUGIN_API onKeyDown (char16, int16, int16) override { return kResultFalse; }
    tresult PLUGIN_API onKeyUp (char16, int16, int16) override { return kResultFalse; }
    tresult PLUGIN_API getSize (ViewRect* r) override
    {
        if (r == nullptr) return kInvalidArgument;
        if (late && ! known) return kResultFalse;   // nothing said of it, as Kontakt 8
        *r = ViewRect (0, 0, width, height);
        return kResultTrue;
    }
    tresult PLUGIN_API onSize (ViewRect* r) override
    {
        if (r == nullptr) return kInvalidArgument;
        width = std::max (1, r->getWidth());
        height = std::max (1, r->getHeight());
        inOnSize = true;
        if (native != nullptr) native->setSize (width, height);
        inOnSize = false;
        return kResultTrue;
    }
    tresult PLUGIN_API onFocus (TBool) override { return kResultTrue; }
    tresult PLUGIN_API setFrame (IPlugFrame* f) override { frame = f; return kResultTrue; }
    tresult PLUGIN_API canResize() override { return late ? kResultFalse : kResultTrue; }
    tresult PLUGIN_API checkSizeConstraint (ViewRect* r) override
    {
        if (r == nullptr) return kInvalidArgument;
        r->right = r->left + std::max (wide ? 390 : 1, r->getWidth());   // however short it is, as HALion 7
        r->bottom = r->top + std::max (1, r->getHeight());
        return kResultTrue;
    }
    tresult PLUGIN_API setContentScaleFactor (ScaleFactor) override
    {
       #if defined (__APPLE__)
        return kResultFalse;
       #else
        return kResultTrue;
       #endif
    }

private:
    Controller& controller;
    std::unique_ptr<NativeView> native;
    IPlugFrame* frame = nullptr;
    std::optional<HostLoopUse> frameLoop;
    int width = 400, height = 300;
    const bool late;       // note 125
    const bool wide;       // note 124
    bool known = false;    // late, and told
    bool inOnSize = false;
};

IPlugView* PLUGIN_API Controller::createView (FIDString name)
{
    if (shared == nullptr || name == nullptr || std::strcmp (name, Vst::ViewType::kEditor) != 0 || view != nullptr) return nullptr;
    ++viewsMade;
    tell ("made");
    return new View (*this);
}

// ---- the component ----

class Component final : public Com<Vst::IComponent, Vst::IAudioProcessor, Vst::IUnitInfo, Vst::IConnectionPoint, Vst::IProcessContextRequirements>
{
public:
    explicit Component (FUnknown* hostContext) : host (hostContext), hostLoop (hostContext) { if (host != nullptr) host->addRef(); rememberMessageThread(); }
    ~Component() override
    {
        if (shared != nullptr) shared->release();
        if (host != nullptr) host->release();
    }

    tresult PLUGIN_API queryInterface (const TUID iid, void** obj) override
    {
        auto give = [&] (FUnknown* p) { *obj = p; p->addRef(); return kResultOk; };
        if (same (iid, FUnknown::iid) || same (iid, IPluginBase::iid) || same (iid, Vst::IComponent::iid)) return give (static_cast<Vst::IComponent*> (this));
        if (same (iid, Vst::IAudioProcessor::iid)) return give (static_cast<Vst::IAudioProcessor*> (this));
        if (same (iid, Vst::IUnitInfo::iid)) return give (static_cast<Vst::IUnitInfo*> (this));
        if (same (iid, Vst::IConnectionPoint::iid)) return give (static_cast<Vst::IConnectionPoint*> (this));
        if (same (iid, Vst::IProcessContextRequirements::iid)) return give (static_cast<Vst::IProcessContextRequirements*> (this));
        if (same (iid, ids().shared)) return give (shared);
        *obj = nullptr;
        return kNoInterface;
    }

    // IPluginBase
    tresult PLUGIN_API initialize (FUnknown* context) override
    {
        if (context != nullptr && context != host) { if (host != nullptr) host->release(); host = context; host->addRef(); }
        return kResultTrue;
    }
    tresult PLUGIN_API terminate() override { return kResultTrue; }

    // IConnectionPoint
    // Joined: the controller takes this plug-in itself, by asking this for it (Controller::connect).
    tresult PLUGIN_API connect (Vst::IConnectionPoint*) override { return kResultTrue; }
    tresult PLUGIN_API disconnect (Vst::IConnectionPoint*) override
    {
        if (auto* c = controller()) c->playing = false;
        return kResultTrue;
    }
    tresult PLUGIN_API notify (Vst::IMessage* message) override
    {
        if (message != nullptr && controller() == nullptr)
        {
            int64 value = 0;
            if (message->getAttributes()->getInt ("KalibreTestController", value) == kResultTrue)
                if (auto* c = (Controller*) (intptr_t) value) c->install (shared);
        }
        return kResultTrue;
    }

    // IComponent
    tresult PLUGIN_API getControllerClassId (TUID cid) override { std::memcpy (cid, ids().controller, sizeof (TUID)); return kResultTrue; }
    tresult PLUGIN_API setIoMode (Vst::IoMode) override { return kNotImplemented; }
    int32 PLUGIN_API getBusCount (Vst::MediaType type, Vst::BusDirection) override { return type == Vst::kAudio ? 2 : (type == Vst::kEvent ? 1 : 0); }
    tresult PLUGIN_API getBusInfo (Vst::MediaType type, Vst::BusDirection dir, int32 index, Vst::BusInfo& info) override
    {
        if (type == Vst::kAudio)
        {
            if (index < 0 || index > 1) return kResultFalse;
            info.mediaType = Vst::kAudio;
            info.direction = dir;
            info.channelCount = 2;
            toString128 (info.name, index == 0 ? (dir == Vst::kInput ? "Input" : "Output") : (dir == Vst::kInput ? "Sidechain" : "Second"));
            info.busType = index == 0 ? Vst::kMain : Vst::kAux;
            // KALIBRE_TEST_NO_BUS_ON: none on by default, as IHNY-2 says of its own.
            info.flags = index == 0 && std::getenv ("KALIBRE_TEST_NO_BUS_ON") == nullptr ? Vst::BusInfo::kDefaultActive : 0;
            return kResultTrue;
        }
        if (type == Vst::kEvent && index == 0)
        {
            info.mediaType = Vst::kEvent;
            info.direction = dir;
            info.channelCount = 16;
            toString128 (info.name, dir == Vst::kInput ? "MIDI Input" : "MIDI Output");
            info.busType = Vst::kMain;
            info.flags = Vst::BusInfo::kDefaultActive;
            return kResultTrue;
        }
        return kResultFalse;
    }
    tresult PLUGIN_API getRoutingInfo (Vst::RoutingInfo&, Vst::RoutingInfo&) override { return kNotImplemented; }
    tresult PLUGIN_API activateBus (Vst::MediaType type, Vst::BusDirection dir, int32 index, TBool state) override
    {
        if (type == Vst::kEvent)
        {
            if (index != 0) return kResultFalse;
            (dir == Vst::kInput ? midiIn : midiOut) = state != 0;
            return kResultTrue;
        }
        if (type == Vst::kAudio)
        {
            if (index < 0 || index > 1) return kResultFalse;
            active[dir == Vst::kInput ? 0 : 1][index] = state != 0;
            return kResultTrue;
        }
        return kResultFalse;
    }
    tresult PLUGIN_API setActive (TBool state) override
    {
        if (state != 0) shared->plugin.prepareToPlay (setup.sampleRate > 0 ? setup.sampleRate : 44100.0);
        return kResultOk;
    }
    tresult PLUGIN_API setState (IBStream* state) override
    {
        if (state == nullptr) return kInvalidArgument;
        std::vector<char> all;
        char buffer[4096];
        state->seek (0, IBStream::kIBSeekSet, nullptr);
        for (;;)
        {
            int32 got = 0;
            const auto r = state->read (buffer, (int32) sizeof buffer, &got);
            if (got <= 0 || r != kResultTrue) break;
            all.insert (all.end(), buffer, buffer + got);
        }
        if (all.empty()) return kResultFalse;
        setStateInformation (all.data(), all.size());
        return kResultTrue;
    }
    tresult PLUGIN_API getState (IBStream* state) override
    {
        if (state == nullptr) return kInvalidArgument;
        const auto bytes = getStateInformation();
        int32 wrote = 0;
        return state->write ((void*) bytes.data(), (int32) bytes.size(), &wrote);
    }

    // IAudioProcessor
    tresult PLUGIN_API setBusArrangements (Vst::SpeakerArrangement* ins, int32 nIns, Vst::SpeakerArrangement* outs, int32 nOuts) override
    {
        if (nIns != 2 || nOuts != 2) return kResultFalse;
        for (int i = 0; i < 2; ++i)
            if ((ins[i] != Vst::SpeakerArr::kStereo && ! (i == 1 && ins[i] == 0)) || (outs[i] != Vst::SpeakerArr::kStereo && ! (i == 1 && outs[i] == 0)))
                return kResultFalse;
        return kResultTrue;
    }
    tresult PLUGIN_API getBusArrangement (Vst::BusDirection, int32 index, Vst::SpeakerArrangement& a) override
    {
        if (index < 0 || index > 1) return kResultFalse;
        a = Vst::SpeakerArr::kStereo;
        return kResultTrue;
    }
    tresult PLUGIN_API canProcessSampleSize (int32 size) override { return size == Vst::kSample32 ? kResultTrue : kResultFalse; }
    uint32 PLUGIN_API getLatencySamples() override { return (uint32) std::max (0, shared->plugin.reportedLatency()); }
    tresult PLUGIN_API setupProcessing (Vst::ProcessSetup& s) override
    {
        if (canProcessSampleSize (s.symbolicSampleSize) != kResultTrue) return kResultFalse;
        setup = s;
        return kResultTrue;
    }
    tresult PLUGIN_API setProcessing (TBool state) override
    {
        if (! state) shared->plugin.reset();
        return kResultTrue;
    }
    uint32 PLUGIN_API getTailSamples() override { return Vst::kNoTail; }
    uint32 PLUGIN_API getProcessContextRequirements() override
    {
        using R = Vst::IProcessContextRequirements::Flags;
        return R::kNeedSystemTime | R::kNeedContinousTimeSamples | R::kNeedProjectTimeMusic | R::kNeedBarPositionMusic | R::kNeedCycleMusic
             | R::kNeedSamplesToNextClock | R::kNeedTempo | R::kNeedTimeSignature | R::kNeedChord | R::kNeedFrameRate | R::kNeedTransportState;
    }

    tresult PLUGIN_API process (Vst::ProcessData& data) override
    {
        if (setup.symbolicSampleSize == Vst::kSample64) return kResultFalse;
        auto* c = controller();
        std::optional<double> ppq;
        if (data.processContext != nullptr)
        {
            const auto& ctx = *data.processContext;
            if (c != nullptr) c->playing = (ctx.state & Vst::ProcessContext::kPlaying) != 0;
            if ((ctx.state & Vst::ProcessContext::kProjectTimeMusicValid) != 0) ppq = ctx.projectTimeMusic;
        }
        else if (c != nullptr) c->playing = false;

        midi.clear();
        if (data.inputParameterChanges != nullptr) parameterChanges (*data.inputParameterChanges, c);
        if (midiIn && data.inputEvents != nullptr) eventsIn (*data.inputEvents);
        if (data.numSamples != 0 || data.numInputs != 0 || data.numOutputs != 0) audio (data, ppq);

        if (auto* changes = data.outputParameterChanges)
            for (size_t i = 0; i < shared->all.size(); ++i)
                if (shared->cachedSet[i].exchange (false))
                {
                    int32 q = 0, point = 0;
                    if (auto* queue = changes->addParameterData (shared->idOf[i], q)) queue->addPoint (0, shared->cached[i].load(), point);
                }
        if (midiOut && data.outputEvents != nullptr) eventsOut (*data.outputEvents);
        return kResultTrue;
    }

    // IUnitInfo (the component's the same as the controller's)
    int32 PLUGIN_API getUnitCount() override { return 2; }
    tresult PLUGIN_API getUnitInfo (int32 i, Vst::UnitInfo& info) override { Controller* c = controller(); return c != nullptr ? c->getUnitInfo (i, info) : kResultFalse; }
    int32 PLUGIN_API getProgramListCount() override { return 1; }
    tresult PLUGIN_API getProgramListInfo (int32 i, Vst::ProgramListInfo& info) override { Controller* c = controller(); return c != nullptr ? c->getProgramListInfo (i, info) : kResultFalse; }
    tresult PLUGIN_API getProgramName (Vst::ProgramListID l, int32 i, Vst::String128 n) override { Controller* c = controller(); return c != nullptr ? c->getProgramName (l, i, n) : kResultFalse; }
    tresult PLUGIN_API getProgramInfo (Vst::ProgramListID, int32, Vst::CString, Vst::String128) override { return kNotImplemented; }
    tresult PLUGIN_API hasProgramPitchNames (Vst::ProgramListID, int32) override { return kResultFalse; }
    tresult PLUGIN_API getProgramPitchName (Vst::ProgramListID, int32, int16, Vst::String128) override { return kResultFalse; }
    Vst::UnitID PLUGIN_API getSelectedUnit() override { return Vst::kRootUnitId; }
    tresult PLUGIN_API selectUnit (Vst::UnitID) override { return kNotImplemented; }
    tresult PLUGIN_API getUnitByBus (Vst::MediaType, Vst::BusDirection, int32, int32, Vst::UnitID& unit) override { unit = Vst::kRootUnitId; return kResultOk; }
    tresult PLUGIN_API setUnitProgramData (int32, int32, IBStream*) override { return kNotImplemented; }

private:
    FUnknown* host = nullptr;
    HostLoopUse hostLoop;   // the host's run loop on Linux (RunLoopLinux.h)
    Shared* shared = new Shared();
    Vst::ProcessSetup setup {};
    bool active[2][2] = { { false, false }, { false, false } };
    bool midiIn = true, midiOut = true;
    std::vector<MidiEvent> midi;
    std::vector<std::vector<float>> scratch;
    std::vector<float*> pointers;

    Controller* controller() const { return shared->controller.load(); }

    // The plug-in's state, then a tree of its own holding Bypass, its size and a word ("JUCEPrivateData", as songs saved with it hold).
    std::vector<char> getStateInformation() const
    {
        auto bytes = shared->plugin.getState();
        Out extra;
        extra.int64 (0);
        extra.string ("JUCEPrivateData");
        extra.compressedInt (1);
        extra.string ("Bypass");
        extra.compressedInt (1);
        const uint8_t marker = shared->bypass->getValue() >= 0.5f ? 2 : 3;   // var's true and false
        extra.raw (&marker, 1);
        extra.compressedInt (0);
        const auto privateSize = (int64_t) (extra.bytes.size() - 8);
        extra.int64 (privateSize);
        extra.raw ("JUCEPrivateData", 15);
        bytes.insert (bytes.end(), extra.bytes.begin(), extra.bytes.end());
        return bytes;
    }

    void setStateInformation (const char* data, size_t size)
    {
        auto* c = controller();
        bool unused = false;
        auto& flag = c != nullptr ? c->inSetState : unused;
        const bool was = flag;
        flag = true;
        const size_t magic = 15;
        if (size >= magic + 8 && std::memcmp (data + size - magic, "JUCEPrivateData", magic) == 0)
        {
            uint64_t privateSize = 0;
            std::memcpy (&privateSize, data + size - magic - 8, 8);
            size -= (size_t) privateSize + magic + 8;
            if (privateSize > 0) readPrivate (data + size, (size_t) privateSize);
            size -= 8;
        }
        if (size > 0) shared->plugin.setState (data, size);
        flag = was;
    }

    // That tree read: its type, its properties (only Bypass matters here).
    void readPrivate (const char* d, size_t n)
    {
        In in (d, n);
        auto compressed = [&]
        {
            if (in.done()) return 0;
            const uint8_t head = (uint8_t) in.data[in.at++];
            int v = 0;
            for (int i = 0; i < (head & 0x7f) && ! in.done(); ++i) v |= ((uint8_t) in.data[in.at++]) << (8 * i);
            return (head & 0x80) != 0 ? -v : v;
        };
        if (in.string() != "JUCEPrivateData") return;
        bool bypassed = false;
        const int properties = compressed();
        for (int i = 0; i < properties && ! in.done(); ++i)
        {
            const auto name = in.string();
            const int size = compressed();
            if (size <= 0 || in.at + (size_t) size > n) break;
            const uint8_t marker = (uint8_t) in.data[in.at];
            if (name == "Bypass") bypassed = marker == 2 || (marker == 1 && size >= 5 && in.data[in.at + 1] != 0);
            in.at += (size_t) size;
        }
        Shared::setFromHost (*shared->bypass, bypassed ? 1.0f : 0.0f);
    }

    void parameterChanges (Vst::IParameterChanges& changes, Controller* c)
    {
        for (int32 i = 0; i < changes.getParameterCount(); ++i)
            if (auto* q = changes.getParameterData (i))
            {
                const auto id = q->getParameterId();
                const auto points = q->getPointCount();
                int channel = 0, cc = 0;
                if (c != nullptr && c->midiControllerFor (id, channel, cc))
                {
                    for (int32 k = 0; k < points; ++k)
                    {
                        int32 at = 0;
                        Vst::ParamValue v = 0;
                        if (q->getPoint (k, at, v) != kResultTrue) continue;
                        MidiEvent e;
                        e.position = at;
                        if (cc == Vst::kAfterTouch) { e.bytes[0] = (uint8_t) (0xd0 | (channel - 1)); e.bytes[1] = (uint8_t) std::max (0, std::min (127, (int) (v * 128.0))); }
                        else if (cc == Vst::kPitchBend)
                        {
                            const int bend = std::max (0, std::min (0x3fff, (int) (v * 0x4000)));
                            e.bytes[0] = (uint8_t) (0xe0 | (channel - 1)); e.bytes[1] = (uint8_t) (bend & 0x7f); e.bytes[2] = (uint8_t) (bend >> 7);
                        }
                        else { e.bytes[0] = (uint8_t) (0xb0 | (channel - 1)); e.bytes[1] = (uint8_t) std::max (0, std::min (127, cc)); e.bytes[2] = (uint8_t) std::max (0, std::min (127, (int) (v * 128.0))); }
                        addMidi (e);
                    }
                }
                else if (points > 0)
                {
                    int32 at = 0;
                    Vst::ParamValue v = 0;
                    if (q->getPoint (points - 1, at, v) == kResultTrue)
                        if (auto* p = shared->paramFor (id)) Shared::setFromHost (*p, (float) v);
                }
            }
    }

    // MIDI in time order, those at the same time in the order they came.
    void addMidi (const MidiEvent& e)
    {
        auto it = std::upper_bound (midi.begin(), midi.end(), e.position, [] (int at, const MidiEvent& m) { return at < m.position; });
        midi.insert (it, e);
    }

    static uint8_t velocityByte (float v) { return (uint8_t) std::max (0, std::min (127, roundToInt (v * 127.0f))); }

    void eventsIn (Vst::IEventList& list)
    {
        for (int32 i = 0; i < list.getEventCount(); ++i)
        {
            Vst::Event e {};
            if (list.getEvent (i, e) != kResultOk) continue;
            MidiEvent m;
            m.position = e.sampleOffset;
            auto channel = [] (int16 c) { return (uint8_t) (std::max (1, std::min (16, (int) c + 1)) - 1); };
            auto note = [] (int16 n) { return (uint8_t) std::max (0, std::min (127, (int) n)); };
            switch (e.type)
            {
                case Vst::Event::kNoteOnEvent: m.bytes[0] = (uint8_t) (0x90 | channel (e.noteOn.channel)); m.bytes[1] = note (e.noteOn.pitch); m.bytes[2] = velocityByte (e.noteOn.velocity); m.number = e.noteOn.noteId; break;
                case Vst::Event::kNoteOffEvent: m.bytes[0] = (uint8_t) (0x80 | channel (e.noteOff.channel)); m.bytes[1] = note (e.noteOff.pitch); m.bytes[2] = velocityByte (e.noteOff.velocity); break;
                case Vst::Event::kPolyPressureEvent: m.bytes[0] = (uint8_t) (0xa0 | channel (e.polyPressure.channel)); m.bytes[1] = note (e.polyPressure.pitch); m.bytes[2] = velocityByte (e.polyPressure.pressure); break;
                case Vst::Event::kNoteExpressionValueEvent:
                    m.number = e.noteExpressionValue.noteId;
                    m.value = e.noteExpressionValue.value;
                    if (e.noteExpressionValue.typeId == Vst::kTuningTypeID) { m.move = MidiEvent::Move::tuning; m.value = std::round (240.0e9 * (m.value - 0.5)) / 1.0e9; }   // 12 semitones exactly, though told as 0.55
                    else if (e.noteExpressionValue.typeId == Vst::kBrightnessTypeID) m.move = MidiEvent::Move::brightness;
                    else if (e.noteExpressionValue.typeId == Controller::pressureType) m.move = MidiEvent::Move::pressure;
                    else continue;
                    break;
                default: continue;
            }
            addMidi (m);
        }
    }

    void eventsOut (Vst::IEventList& list)
    {
        for (auto& m : midi)
        {
            Vst::Event e {};
            e.busIndex = 0;
            e.sampleOffset = m.position;
            const int status = m.bytes[0] & 0xf0;
            if (status == 0x90 && m.bytes[2] != 0)
            {
                e.type = Vst::Event::kNoteOnEvent;
                e.noteOn.channel = (int16) (m.bytes[0] & 0x0f); e.noteOn.pitch = m.bytes[1]; e.noteOn.velocity = m.bytes[2] / 127.0f; e.noteOn.noteId = -1;
            }
            else if (status == 0x80 || status == 0x90)
            {
                e.type = Vst::Event::kNoteOffEvent;
                e.noteOff.channel = (int16) (m.bytes[0] & 0x0f); e.noteOff.pitch = m.bytes[1]; e.noteOff.velocity = m.bytes[2] / 127.0f; e.noteOff.noteId = -1;
            }
            else if (status == 0xa0)
            {
                e.type = Vst::Event::kPolyPressureEvent;
                e.polyPressure.channel = (int16) (m.bytes[0] & 0x0f); e.polyPressure.pitch = m.bytes[1]; e.polyPressure.pressure = m.bytes[2] / 127.0f; e.polyPressure.noteId = -1;
            }
            else continue;
            list.addEvent (e);
        }
    }

    // The host's buses into one buffer (the main input's channels, then the sidechain's when
    // it's on; outputs over the same channels), processed, and back.
    void audio (Vst::ProcessData& data, std::optional<double> ppq)
    {
        const int n = data.numSamples;
        const int side = active[0][1] ? 2 : 0, second = active[1][1] ? 2 : 0;
        const int ins = 2 + side, outs = 2 + second, total = std::max (ins, outs);
        if ((int) scratch.size() < total) scratch.resize ((size_t) total);
        pointers.assign ((size_t) total, nullptr);
        for (int c = 0; c < total; ++c)
        {
            auto& s = scratch[(size_t) c];
            if ((int) s.size() < n) s.resize ((size_t) n);
            std::fill (s.begin(), s.begin() + n, 0.0f);
            pointers[(size_t) c] = s.data();
        }
        auto hostBus = [&] (bool input, int b) -> float**
        {
            const int count = input ? data.numInputs : data.numOutputs;
            auto* buses = input ? data.inputs : data.outputs;
            if (buses == nullptr || b >= count || ! active[input ? 0 : 1][b]) return nullptr;
            return buses[b].channelBuffers32;
        };
        for (int b = 0, at = 0; b < 2; ++b)
        {
            if (b == 1 && side == 0) break;
            if (auto** from = hostBus (true, b))
                for (int c = 0; c < 2; ++c)
                    if (from[c] != nullptr) std::memcpy (pointers[(size_t) (at + c)], from[c], (size_t) n * sizeof (float));
            at += 2;
        }
        auto& plugin = shared->plugin;
        if (shared->bypass->getValue() >= 0.5f) plugin.processBlockBypassed (pointers.data(), outs, n, 2);
        else plugin.processBlock (pointers.data(), total, n, 2, side, 2, second, ppq, midi);
        for (int b = 0, at = 0; b < 2; ++b)
        {
            if (b == 1 && second == 0) break;
            if (auto** to = hostBus (false, b))
                for (int c = 0; c < 2; ++c)
                    if (to[c] != nullptr) std::memcpy (to[c], pointers[(size_t) (at + c)], (size_t) n * sizeof (float));
            at += 2;
        }
    }
};

// ---- the factory ----

class Factory final : public Com<IPluginFactory3>
{
public:
    tresult PLUGIN_API queryInterface (const TUID iid, void** obj) override
    {
        if (same (iid, FUnknown::iid) || same (iid, IPluginFactory::iid) || same (iid, IPluginFactory2::iid) || same (iid, IPluginFactory3::iid))
        { *obj = static_cast<IPluginFactory3*> (this); addRef(); return kResultOk; }
        *obj = nullptr;
        return kNoInterface;
    }
    tresult PLUGIN_API getFactoryInfo (PFactoryInfo* info) override
    {
        *info = PFactoryInfo ("Kalibre", "", "", PFactoryInfo::kUnicode);
        return kResultOk;
    }
    int32 PLUGIN_API countClasses() override { return 2; }
    tresult PLUGIN_API getClassInfo (int32 i, PClassInfo* info) override
    {
        if (i < 0 || i > 1) return kInvalidArgument;
        *info = PClassInfo (i == 0 ? ids().component : ids().controller, PClassInfo::kManyInstances,
                            i == 0 ? kVstAudioEffectClass : kVstComponentControllerClass, "Kalibre Test Plugin");
        return kResultOk;
    }
    tresult PLUGIN_API getClassInfo2 (int32 i, PClassInfo2* info) override
    {
        if (i < 0 || i > 1) return kInvalidArgument;
        *info = PClassInfo2 (i == 0 ? ids().component : ids().controller, PClassInfo::kManyInstances,
                             i == 0 ? kVstAudioEffectClass : kVstComponentControllerClass, "Kalibre Test Plugin", 0, "Fx", "Kalibre", KT_VERSION, kVstVersionString);
        return kResultOk;
    }
    tresult PLUGIN_API getClassInfoUnicode (int32 i, PClassInfoW* info) override
    {
        if (i < 0 || i > 1) return kInvalidArgument;
        PClassInfo2 two;
        getClassInfo2 (i, &two);
        std::memset (info, 0, sizeof *info);
        std::memcpy (info->cid, two.cid, sizeof (TUID));
        info->cardinality = two.cardinality;
        std::strncpy (info->category, two.category, sizeof info->category - 1);
        toString128 (info->name, two.name);
        info->classFlags = two.classFlags;
        std::strncpy (info->subCategories, two.subCategories, sizeof info->subCategories - 1);
        toString128 (info->vendor, two.vendor);
        toString128 (info->version, two.version);
        toString128 (info->sdkVersion, two.sdkVersion);
        return kResultOk;
    }
    tresult PLUGIN_API setHostContext (FUnknown* context) override
    {
        if (context != nullptr) context->addRef();
        if (host != nullptr) host->release();
        host = context;
        return host != nullptr ? kResultTrue : kNotImplemented;
    }
    tresult PLUGIN_API createInstance (FIDString cid, FIDString iid, void** obj) override
    {
        *obj = nullptr;
        FUnknown* made = nullptr;
        if (same (cid, ids().component)) made = static_cast<Vst::IComponent*> (new Component (host));
        else if (same (cid, ids().controller)) made = static_cast<Vst::IEditController*> (new Controller (host));
        if (made == nullptr) return kNoInterface;
        const auto r = made->queryInterface (iid, obj);
        made->release();
        return r;
    }

private:
    FUnknown* host = nullptr;
};
} // namespace
} // namespace kaltest

KT_EXPORT IPluginFactory* PLUGIN_API GetPluginFactory()
{
    static kaltest::Factory* factory = new kaltest::Factory();
    factory->addRef();
    return factory;
}

// How many times its file has been started and not ended, for the tests.
static int started = 0;
KT_EXPORT int kalibreTestStarted() { return started; }
// How many windows its plug-ins have made.
KT_EXPORT int kalibreTestViewsMade() { return kaltest::viewsMade; }
// How many of them are in the host's window now.
KT_EXPORT int kalibreTestViewsIn() { return kaltest::viewsIn; }
KT_EXPORT int kalibreTestClosedOutside() { return kaltest::closedOutside; }
// A job for its window, run a moment later (Melodya resizes its window so): how many ran, and how
// many only once no window of it was left, where Melodya crashes.
KT_EXPORT void kalibreTestQueueJob() { kaltest::later ([] { ++kaltest::jobsDone; if (kaltest::viewsIn == 0) ++kaltest::jobsTooLate; }); }
KT_EXPORT int kalibreTestJobsDone() { return kaltest::jobsDone; }
KT_EXPORT int kalibreTestJobsTooLate() { return kaltest::jobsTooLate; }
// Whether its next windows ask for more each time they're stretched, and how many asks have come inside one another.
KT_EXPORT void kalibreTestAskWhenStretched (bool on) { kaltest::asksWhenStretched = on; kaltest::asksDeepest = 0; }
KT_EXPORT int kalibreTestAsksDeepest() { return kaltest::asksDeepest; }

#if defined (__APPLE__)
KT_EXPORT bool bundleEntry (void*) { ++started; return true; }
KT_EXPORT bool bundleExit() { --started; return true; }
#elif defined (_WIN32)
KT_EXPORT bool InitDll() { ++started; return true; }
KT_EXPORT bool ExitDll() { --started; return true; }
#else
KT_EXPORT bool ModuleEntry (void*) { ++started; return true; }
KT_EXPORT bool ModuleExit() { --started; return true; }
#endif
