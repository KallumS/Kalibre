// PluginApart: the stand-in (Kalibre's side) and the helper (the plug-in's
#include "Threads.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "OwnTypes.h"
#include "System.h"
#include "Clock.h"
#include "Maths.h"
#include "MessageLoop.h"
#include "Messages.h"
// side), in one file so the two never disagree about what they write.
// See PluginApart.h, PluginApartWire.h and docs/framework/plugins-apart.md (0192).
#include "PluginApart.h"
#include "Streams.h"
#include "AraHost.h"
#include "KontaktLoad.h"
#include "PluginApartWorkgroup.h"
#include "CrashReports.h"
#include "CrashContext.h"
#include "Folders.h"
#include "PluginApartWindow.h"
#include "PluginApartWire.h"
#include "PluginManager.h"
#include "Vst3Host.h"
#include "LadspaHost.h"
#include "AuHost.h"
#if ! KF_WINDOWS
 #include "Lv2Host.h"
#endif

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <thread>

namespace kal
{
using namespace juce;
namespace apart = kf::apart;

namespace
{
std::atomic<bool> runningAsHelper { false };

//==============================================================================
// What's written to each other on the control line: a plug-in's ref, and what it is.
void writeRef (kf::OutputStream& o, const PluginRef& r)
{
    o.writeString (kf::String::fromUTF8 (r.format.c_str()));
    o.writeString (kf::String::fromUTF8 (r.identifier.c_str()));
    o.writeString (kf::String::fromUTF8 (r.name.c_str()));
    o.writeString (kf::String::fromUTF8 (r.manufacturer.c_str()));
    o.writeInt (r.uid);
    o.writeBool (r.isInstrument);
    o.writeString (kf::String::fromUTF8 (r.description.c_str()));
}

PluginRef readRef (kf::InputStream& in)
{
    PluginRef r;
    r.format = in.readString();
    r.identifier = in.readString();
    r.name = in.readString();
    r.manufacturer = in.readString();
    r.uid = in.readInt();
    r.isInstrument = in.readBool();
    r.description = in.readString();
    return r;
}

struct ParameterInfo
{
    kf::String id, name, label;
    float defaultValue = 0, value = 0;
    int steps = 0x7fffffff;
    bool discrete = false, boolean = false, automatable = true, meta = false, inverted = false;
    int category = 0;
};

void writeLayout (kf::OutputStream& o, const AudioProcessor::BusesLayout& l)
{
    for (auto* sets : { &l.inputBuses, &l.outputBuses })
    {
        o.writeInt (sets->size());
        for (auto& set : *sets) { o.writeString (set.getSpeakerArrangementAsString()); o.writeInt (set.size()); }
    }
}

AudioProcessor::BusesLayout readLayout (kf::InputStream& in)
{
    AudioProcessor::BusesLayout l;
    for (auto* sets : { &l.inputBuses, &l.outputBuses })
    {
        const int n = in.readInt();
        for (int b = 0; b < n; ++b)
        {
            const auto arrangement = toJuce (in.readString());
            const int channels = in.readInt();
            auto set = channels == 0 ? AudioChannelSet::disabled() : AudioChannelSet::fromAbbreviatedString (arrangement);
            if (set.size() != channels) set = AudioChannelSet::discreteChannels (channels);
            sets->add (set);
        }
    }
    return l;
}

void writeInfo (kf::OutputStream& o, AudioPluginInstance& p, int parameterCount)
{
    o.writeString (p.getName());
    if (auto xml = p.getPluginDescription().createXml()) o.writeString (xml->toString());
    else o.writeString ({});
    for (bool input : { true, false })
    {
        const int n = p.getBusCount (input);
        o.writeInt (n);
        for (int b = 0; b < n; ++b)
        {
            // Each bus as it's made (its default layout, never "disabled"), then the layout it has now.
            auto* bus = p.getBus (input, b);
            o.writeString (bus->getName());
            o.writeString (bus->getDefaultLayout().getSpeakerArrangementAsString());
            o.writeInt (bus->getDefaultLayout().size());
            o.writeBool (bus->isEnabledByDefault());
        }
    }
    writeLayout (o, p.getBusesLayout());
    o.writeBool (p.acceptsMidi());
    o.writeBool (p.producesMidi());
    o.writeBool (p.isMidiEffect());
    o.writeDouble (p.getTailLengthSeconds());
    o.writeInt (p.getLatencySamples());
    o.writeInt (p.getNumPrograms());
    o.writeInt (p.getCurrentProgram());
    for (int i = 0; i < p.getNumPrograms(); ++i) o.writeString (p.getProgramName (i));
    o.writeInt (parameterCount);
    auto& params = p.getParameters();
    for (int i = 0; i < parameterCount; ++i)
    {
        auto* q = params[i];
        auto* hosted = dynamic_cast<HostedAudioProcessorParameter*> (q);
        o.writeString (hosted != nullptr ? hosted->getParameterID() : kf::String (i));
        o.writeString (q->getName (1024));
        o.writeString (q->getLabel());
        o.writeFloat (q->getDefaultValue());
        o.writeFloat (q->getValue());
        o.writeInt (q->getNumSteps());
        o.writeBool (q->isDiscrete());
        o.writeBool (q->isBoolean());
        o.writeBool (q->isAutomatable());
        o.writeBool (q->isMetaParameter());
        o.writeBool (q->isOrientationInverted());
        o.writeInt ((int) q->getCategory());
    }
    o.writeBool (p.hasEditor());
#if ! KF_WINDOWS
    o.writeBool (vst3::isOwn (p) || au::isOwn (p) || lv2::isOwn (p));
#else
    o.writeBool (vst3::isOwn (p) || au::isOwn (p));
#endif
}

// Which layer of control the program's helper runs is chosen by its first argument;
// the rest are kf::apart's handles.
constexpr int controlLine = 1, soundLine = 0, lineCount = 2;
} // namespace

//==============================================================================
struct PluginApart::Lines
{
    apart::Memory sound, control;
    apart::Doorbell soundToHelper, soundToKalibre, controlToHelper, controlToKalibre;
    std::unique_ptr<apart::Caller> soundCall, controlCall;
};

std::atomic<int64_t> PluginApart::deadlineMicros { 0 };
static_assert (PluginApart::maxChangesPerCall == wire::maxChanges);
std::function<void (PluginApart&)> PluginApart::onGone;

bool PluginApart::inHelper() { return runningAsHelper.load(); }

std::function<bool (const PluginRef&)>& PluginApart::rule()
{
    static std::function<bool (const PluginRef&)> r = [] (const PluginRef& ref)
    {
        const auto wanted = kf::system::environment ("KALIBRE_PLUGINS_APART", "none");
        return wanted == "all" && ref.format != "Kalibre";   // ARA ones too, their session in their helper (layer 7)
    };
    return r;
}

//==============================================================================
// The stand-in's parameter: its value is the mirrored one; setting it is seen by the helper on its next call.
class PluginApart::Parameter : public HostedAudioProcessorParameter
{
public:
    Parameter (PluginApart& o, int i, ParameterInfo info) : owner (o), index (i), p (std::move (info)) {}

    float getValue() const override { return mirror().value.load (std::memory_order_relaxed); }
    void setValue (float v) override
    {
        changedAt.store (kf::time::msCounter(), std::memory_order_relaxed);
        auto& m = mirror();
        m.wanted.store (v, std::memory_order_relaxed);
        m.value.store (v, std::memory_order_relaxed);   // as set, until the plug-in's had it (after its next block)
        m.fromKalibre.fetch_add (1, std::memory_order_release);
        wire::soundOf (owner.lines->sound).kalibreChanged.fetch_add (1, std::memory_order_release);
    }
    float getDefaultValue() const override { return p.defaultValue; }
    String getName (int most) const override { return toJuce (p.name.substring (0, most)); }
    String getLabel() const override { return toJuce (p.label); }
    int getNumSteps() const override { return p.steps; }
    bool isDiscrete() const override { return p.discrete; }
    bool isBoolean() const override { return p.boolean; }
    bool isAutomatable() const override { return p.automatable; }
    bool isMetaParameter() const override { return p.meta; }
    bool isOrientationInverted() const override { return p.inverted; }
    Category getCategory() const override { return (Category) p.category; }
    String getParameterID() const override { return toJuce (p.id); }

    // Its words for a value are the plug-in's: asked for on the message thread; elsewhere a number.
    String getText (float v, int most) const override
    {
        if (owner.hasGone() || ! kf::messages::isThisTheMessageThread()) return String (v, 3);
        kf::MemoryOutputStream o;
        o.writeInt (index);
        o.writeFloat (v);
        std::string answer;
        if (! owner.control ((uint32_t) wire::Op::ParameterText, o.bytes(), answer, 2'000'000)) return String (v, 3);
        kf::MemoryInputStream in (answer, false);
        return toJuce (in.readString().substring (0, most));
    }
    float getValueForText (const String& text) const override
    {
        if (owner.hasGone()) return text.getFloatValue();
        kf::MemoryOutputStream o;
        o.writeInt (index);
        o.writeString (text);
        std::string answer;
        if (! owner.control ((uint32_t) wire::Op::ParameterFromText, o.bytes(), answer, 2'000'000)) return text.getFloatValue();
        kf::MemoryInputStream in (answer, false);
        return in.readFloat();
    }

    std::atomic<uint32_t> changedAt { 0 };   // by Kalibre or the plug-in (layer 4: what's carried to Load Again)

private:
    wire::Parameter& mirror() const { return wire::parametersOf (owner.lines->sound)[index]; }
    PluginApart& owner;
    int index;
    ParameterInfo p;
};

//==============================================================================
std::unique_ptr<PluginApart> PluginApart::create (const PluginRef& ref, double sampleRate, int blockSize, kf::String& error)
{
    auto lines = std::make_unique<Lines>();
    std::string why;
    lines->sound = apart::Memory::create (wire::soundBytes, why);
    if (why.empty()) lines->control = apart::Memory::create (wire::controlBytes, why);
    if (why.empty()) lines->soundToHelper = apart::Doorbell::create (why);
    if (why.empty()) lines->soundToKalibre = apart::Doorbell::create (why);
    if (why.empty()) lines->controlToHelper = apart::Doorbell::create (why);
    if (why.empty()) lines->controlToKalibre = apart::Doorbell::create (why);
    if (! why.empty()) { error = "Its helper couldn't be made ready: " + kf::String (why); return nullptr; }

    new (lines->sound.data()) apart::Header();
    new (apart::payloadOf (lines->sound)) wire::Sound();
    auto* params = wire::parametersOf (lines->sound);
    for (int i = 0; i < wire::maxParameters; ++i) new (params + i) wire::Parameter();
    new (lines->control.data()) apart::Header();
    new (apart::payloadOf (lines->control)) wire::Control();
    lines->soundCall = std::make_unique<apart::Caller> (lines->sound, lines->soundToHelper, lines->soundToKalibre);
    lines->controlCall = std::make_unique<apart::Caller> (lines->control, lines->controlToHelper, lines->controlToKalibre);

    // Where its helper writes a report if it crashes, beside Kalibre's own (0073): named
    // here, so Kalibre knows which is whose; "Plug-in" so the next start doesn't take it for Kalibre's.
    static std::atomic<int> helpers { 0 };
    const auto report = own (kf::folders::support()).getChildFile ("Crash Reports")
                            .getChildFile ("Kalibre Plug-in Crash " + kf::Time::now().formatted ("%Y-%m-%d %H%M%S")
                                           + " " + kf::String (helpers++) + " " + kf::File::createLegalFileName (kf::String (ref.name)) + ".txt");
    report.getParentDirectory().createDirectory();
    auto helper = apart::Helper::start (apart::thisProgram(), { helperFlag, "--crash-report", report.getFullPathName() },
                                        { { &lines->sound, &lines->soundToHelper, &lines->soundToKalibre },
                                          { &lines->control, &lines->controlToHelper, &lines->controlToKalibre } }, why);
    if (! helper.started()) { error = "Its helper couldn't be started: " + kf::String (why); return nullptr; }
    if (lines->controlCall->waitForHelper (30'000'000) != apart::Caller::Result::Answered)
    {
        error = "Its helper didn't start.";
        return nullptr;
    }

    // Opened as the scanner's helper opens a plug-in: two minutes for one that's slow to start (0047).
    kf::MemoryOutputStream request;
    writeRef (request, ref);
    request.writeDouble (sampleRate);
    request.writeInt (kf::smallest (blockSize, wire::maxSamples));
    request.writeBool (vst3::chosen());   // which hosting opens a VST3, and an AU: Kalibre's choice
    request.writeBool (au::chosen());
    request.writeBool (ladspa::chosen());
#if ! KF_WINDOWS
    request.writeBool (lv2::chosen());
#endif
    auto* raw = new PluginApart (std::move (lines), std::move (helper), {}, BusesProperties());
    std::unique_ptr<PluginApart> opening (raw);
    std::string info;
    if (! opening->control ((uint32_t) wire::Op::Open, request.bytes(), info, 120'000'000))
    {
        const auto said = kf::String::fromUTF8 (info.data(), (int) info.size());   // as JUCE's MemoryBlock::toString
        error = said.isNotEmpty() ? said : kf::String ("Its helper couldn't open it.");
        // How it ended, if it did: for the troubleshooting page (docs/framework/plugins-apart.md).
        auto& h = opening->helper;
        for (int i = 0; i < 20 && h.running(); ++i) std::this_thread::sleep_for (std::chrono::milliseconds (10));
        if (! h.running()) error << " (its helper ended with " << h.exitCode() << ")";
        return nullptr;
    }
    // Made again with what it is, now that's known (its buses are fixed when it's made).
    kf::MemoryInputStream in (info, false);
    in.readString();
    in.readString();
    BusesProperties buses;
    for (bool input : { true, false })
    {
        const int n = in.readInt();
        for (int b = 0; b < n; ++b)
        {
            const auto name = toJuce (in.readString());
            const auto arrangement = toJuce (in.readString());
            const int channels = in.readInt();
            const bool enabled = in.readBool();
            auto set = AudioChannelSet::fromAbbreviatedString (arrangement);
            if (set.size() != channels) set = AudioChannelSet::discreteChannels (channels);
            buses.addBus (input, name, set, enabled);
        }
    }
    auto made = std::unique_ptr<PluginApart> (new PluginApart (std::move (opening->lines), std::move (opening->helper), info, buses));
    made->ref = ref;
    made->report = report;
    opening->gone = true;   // the first stand-in, emptied, has nothing to stop
    made->prepareToPlay (sampleRate, blockSize);
    return made;
}

PluginApart::PluginApart (std::unique_ptr<Lines> l, apart::Helper h, const std::string& info, const BusesProperties& buses)
    : AudioPluginInstance (buses), lines (std::move (l)), helper (std::move (h))
{
    if (info.empty()) return;
    kf::MemoryInputStream in (info, false);
    description.name = toJuce (in.readString());
    if (auto xml = parseXML (toJuce (in.readString()))) description.loadFromXml (*xml);
    description.name = description.name.isNotEmpty() ? description.name : String ("Plug-in");
    for (int pass = 0; pass < 2; ++pass)
    {
        const int n = in.readInt();
        for (int b = 0; b < n; ++b) { in.readString(); in.readString(); in.readInt(); in.readBool(); }
    }
    setBusesLayout (readLayout (in));   // as the plug-in has them now (taken as it is: `made` isn't set yet)
    midiIn = in.readBool();
    midiOut = in.readBool();
    midiEffect = in.readBool();
    tail = in.readDouble();
    latencyHeard = in.readInt();
    setLatencySamples (latencyHeard);
    const int programs = in.readInt();
    currentProgram = in.readInt();
    for (int i = 0; i < programs; ++i) programNames.push_back (in.readString());
    const int count = in.readInt();
    for (int i = 0; i < count; ++i)
    {
        ParameterInfo p;
        p.id = in.readString();
        p.name = in.readString();
        p.label = in.readString();
        p.defaultValue = in.readFloat();
        p.value = in.readFloat();
        p.steps = in.readInt();
        p.discrete = in.readBool();
        p.boolean = in.readBool();
        p.automatable = in.readBool();
        p.meta = in.readBool();
        p.inverted = in.readBool();
        p.category = in.readInt();
        wire::parametersOf (lines->sound)[i].value.store (p.value);
        addHostedParameter (std::make_unique<Parameter> (*this, i, std::move (p)));
    }
    fromPluginSeen.assign ((size_t) count, 0);
    gesturesSeen.assign ((size_t) count, 0);
    for (int i = 0; i < count; ++i)
    {
        auto& m = wire::parametersOf (lines->sound)[i];
        fromPluginSeen[(size_t) i] = m.fromPlugin.load();
        gesturesSeen[(size_t) i] = m.gestures.load();
    }
    pluginChangesSeen = wire::soundOf (lines->sound).pluginChanged.load();
    midiAnswer.ensureSize ((size_t) wire::maxMidiBytes);   // the most an answer carries: never grown on the audio thread
    hasWindow = in.readBool();
    ownHosting = in.readBool();
    made = true;
}

wire::Window& PluginApart::windowShared() { return wire::soundOf (lines->sound).window; }

AudioProcessorEditor* PluginApart::createEditor()
{
    if (! hasWindow || gone.load()) return nullptr;
    std::string nothing, opened;
    // As long as a plug-in takes to open its window in Kalibre (Kontakt: seconds).
    if (! control ((uint32_t) wire::Op::OpenWindow, nothing, opened, 60'000'000)) return nullptr;
    return apartwindow::makeEditor (*this, wire::soundOf (lines->sound).window, opened);
}

bool PluginApart::isBusesLayoutSupported (const BusesLayout& l) const
{
    if (l == getBusesLayout() || ! made) return true;
    kf::MemoryOutputStream o;
    writeLayout (o, l);
    std::string answer;
    if (! const_cast<PluginApart*> (this)->control ((uint32_t) wire::Op::CheckLayout, o.bytes(), answer)) return false;
    kf::MemoryInputStream in (answer, false);
    return in.readBool();
}

void PluginApart::processorLayoutsChanged()
{
    if (! made) return;
    kf::MemoryOutputStream o;
    writeLayout (o, getBusesLayout());
    std::string answer;
    control ((uint32_t) wire::Op::SetLayout, o.bytes(), answer);
}

PluginApart::~PluginApart()
{
    cancelPendingUpdate();
    if (lines == nullptr) return;
    if (! gone.load() && helper.started())
    {
        std::string nothing, answer;
        control ((uint32_t) wire::Op::Stop, nothing, answer, 2'000'000);
    }
    // The helper is given a few seconds to end by itself (the plug-in let go of
    // properly), then ended; off the message thread, so nothing waits for it.
    if (helper.started())
        std::thread ([h = std::move (helper)] () mutable
        {
            for (int i = 0; i < 50 && h.running(); ++i) std::this_thread::sleep_for (std::chrono::milliseconds (100));
            h.stop();
        }).detach();
}

//==============================================================================
bool PluginApart::control (uint32_t op, const std::string& in, std::string& out, int64_t timeoutMicros)
{
    out.clear();
    if (lines == nullptr || gone.load()) { out.append ("its helper has gone", 19); return false; }
    std::lock_guard<std::mutex> hold (controlLock);
    auto& c = wire::controlOf (lines->control);
    auto& call = *lines->controlCall;
    auto fail = [&] (apart::Caller::Result r)
    {
        if (r == apart::Caller::Result::Gone) wentAway();
        const kf::String why = r == apart::Caller::Result::Gone ? "its helper has gone" : "its helper didn't answer in time";
        out.clear();
        out.append (why.toRawUTF8(), why.getNumBytesAsUTF8());
        return false;
    };
    // A call before this one that missed its deadline: its answer may still come, and would
    // land over this request. Wait for it first (no longer than this call may wait).
    if (! call.answered())
        if (const auto r = call.catchUp (timeoutMicros); r != apart::Caller::Result::Answered) return fail (r);
    const size_t room = sizeof (c.data), total = in.size();
    size_t sent = 0;
    // A request bigger than the line goes in parts; the last carries the op.
    while (total - sent > room)
    {
        c.op = (uint32_t) wire::Op::Part; c.partOf = op; c.total = total; c.offset = sent; c.bytes = (uint32_t) room;
        std::memcpy (c.data, in.data() + sent, room);
        if (auto r = call.call (timeoutMicros); r != apart::Caller::Result::Answered) return fail (r);
        sent += room;
    }
    c.op = op; c.partOf = 0; c.total = total; c.offset = sent; c.bytes = (uint32_t) (total - sent);
    if (c.bytes > 0) std::memcpy (c.data, in.data() + sent, c.bytes);
    if (auto r = call.call (timeoutMicros); r != apart::Caller::Result::Answered) return fail (r);
    const bool ok = c.ok != 0;
    const uint64_t whole = c.total;
    out.append ((const char*) c.data, c.bytes);
    while (out.size() < whole)
    {
        c.op = (uint32_t) wire::Op::More; c.offset = out.size(); c.bytes = 0;
        if (auto r = call.call (timeoutMicros); r != apart::Caller::Result::Answered) return fail (r);
        if (c.bytes == 0) break;
        out.append ((const char*) c.data, c.bytes);
    }
    return ok;
}

void PluginApart::prepareToPlay (double r, int block)
{
    rate = r;
    kf::MemoryOutputStream o;
    o.writeDouble (r);
    o.writeInt (kf::smallest (block, wire::maxSamples));
    o.writeBool (offline.load());
    // Where to ask for Kalibre's audio workgroup (the Mac; layer 5), and which device's.
    o.writeString (apartworkgroup::serviceName());
    o.writeInt ((int) apartworkgroup::version());
    std::string answer;
    if (control ((uint32_t) wire::Op::Prepare, o.bytes(), answer))
    {
        kf::MemoryInputStream in (answer, false);
        latencyHeard = in.readInt();
        setLatencySamples (latencyHeard);
    }
    midiAnswer.ensureSize ((size_t) wire::maxMidiBytes);   // the most an answer carries: never grown on the audio thread
}

void PluginApart::releaseResources()
{
    std::string nothing, answer;
    control ((uint32_t) wire::Op::Release, nothing, answer);
}

void PluginApart::reset()
{
    std::string nothing, answer;
    control ((uint32_t) wire::Op::Reset, nothing, answer);
}

void PluginApart::setNonRealtime (bool off) noexcept
{
    AudioPluginInstance::setNonRealtime (off);
    offline = off;
    kf::MemoryOutputStream o;
    o.writeBool (off);
    std::string answer;
    control ((uint32_t) wire::Op::SetOffline, o.bytes(), answer);
}

void PluginApart::setCurrentProgram (int i)
{
    kf::MemoryOutputStream o;
    o.writeInt (i);
    std::string answer;
    if (control ((uint32_t) wire::Op::SetProgram, o.bytes(), answer)) currentProgram = i;
}

void PluginApart::changeProgramName (int i, const String& name)
{
    kf::MemoryOutputStream o;
    o.writeInt (i);
    o.writeString (name);
    std::string answer;
    // The name the plug-in has after it: some don't take a new one (as JUCE asks it, so Kalibre's list is the plug-in's).
    if (control ((uint32_t) wire::Op::ChangeProgramName, o.bytes(), answer) && i >= 0)
    {
        auto now = kf::MemoryInputStream (answer, false).readString();
        if (i < (int) programNames.size()) programNames[(size_t) i] = std::move (now);
        else programNames.push_back (std::move (now));   // as JUCE's StringArray::set past its end
    }
}

// Its helper gone, the settings last kept are given (layer 4): a save after a
// crash keeps them, and Load Again starts from them.
void PluginApart::getStateInformation (juce::MemoryBlock& state)
{
    std::string got;
    if (control ((uint32_t) wire::Op::GetState, {}, got, 60'000'000))
    {
        kept = got;
        keptValues.clear();
        for (auto* p : getParameters()) keptValues.push_back (p->getValue());
        keepState (state, got);
        return;
    }
    keepState (state, gone.load() ? kept : std::string());
}

void PluginApart::setStateInformation (const void* data, int size)
{
    std::string state = data != nullptr && size > 0 ? std::string (static_cast<const char*> (data), (size_t) size) : std::string(), answer;
    kept = state;
    keptValues.clear();   // what its parameters are now is the plug-in's to say, after its next block
    control ((uint32_t) wire::Op::SetState, state, answer, 120'000'000);
}

std::vector<std::pair<int, float>> PluginApart::changedSinceKept() const
{
    std::vector<std::pair<int, float>> out;
    const auto& params = getParameters();
    const uint32_t went = goneAt.load();
    for (int i = 0; i < params.size() && i < (int) keptValues.size(); ++i)
    {
        auto* p = static_cast<Parameter*> (params[i]);
        const float v = p->getValue();
        const uint32_t at = p->changedAt.load();
        if (v != keptValues[(size_t) i] && (went == 0 || went - at > 1000)) out.emplace_back (i, v);
    }
    return out;
}

kf::String PluginApart::whyGone()
{
    if (report.existsAsFile())
        if (const auto what = crash::what (toJuce (report)); what.isNotEmpty()) return what;
    for (int i = 0; i < 100 && helper.started() && helper.running(); ++i) std::this_thread::sleep_for (std::chrono::milliseconds (10));
    if (report.existsAsFile())
        if (const auto what = crash::what (toJuce (report)); what.isNotEmpty()) return what;
    if (! helper.started() || helper.running()) return "it stopped answering";
    const int code = helper.exitCode();
    if (code == -9 || code == -15) return "it was ended";   // ended from outside (Activity Monitor's Quit or Force Quit)
    if (code < 0) return "it crashed (signal " + kf::String (-code) + ")";
    return "it ended by itself (with " + kf::String (code) + ")";
}

void PluginApart::wentAway()
{
    if (gone.exchange (true)) return;
    goneAt = kf::largest<uint32_t> (1, kf::time::msCounter());
    triggerAsyncUpdate();
}

//==============================================================================
bool PluginApart::inWorkgroup() const { return lines != nullptr && wire::soundOf (lines->sound).inWorkgroup != 0; }

uint32_t PluginApart::soundCalls() const { return lines != nullptr && lines->soundCall != nullptr ? lines->soundCall->lastCall() : 0; }

void PluginApart::processBlock (AudioBuffer<float>& audio, MidiBuffer& midi)
{
    processBlockWithChanges (audio, midi, nullptr, nullptr, nullptr, 0);
}

void PluginApart::processBlockWithChanges (AudioBuffer<float>& audio, MidiBuffer& midi, const int* samples,
                                           const int* parameters, const float* values, int count)
{
    const int n = audio.getNumSamples();
    if (gone.load()) { audio.clear(); midi.clear(); return; }
    midiAnswer.clear();
    for (int start = 0; start < n; start += wire::maxSamples)
        playPart (audio, midi, start, kf::smallest (wire::maxSamples, n - start), samples, parameters, values, count);
    // What the plug-in left in its MIDI buffer is what follows it, as in Kalibre.
    midi.clear();
    midi.addEvents (midiAnswer, 0, -1, 0);
    noticeThePluginsChanges();
}

void PluginApart::playPart (AudioBuffer<float>& audio, MidiBuffer& midi, int start, int length,
                            const int* samples, const int* parameters, const float* values, int count)
{
    auto& s = wire::soundOf (lines->sound);
    const int channels = kf::smallest (audio.getNumChannels(), wire::maxChannels);
    s.samples = (uint32_t) length;
    s.channels = (uint32_t) channels;
    for (int c = 0; c < channels; ++c)
        std::memcpy (s.audio[c], audio.getReadPointer (c, start), sizeof (float) * (size_t) length);

    // Where the song is: the block's start, for every part of it, as the plug-in would see it in Kalibre.
    auto& t = s.transport;
    t.has = 0;
    if (auto* head = getPlayHead())
        if (auto pos = head->getPosition())
        {
            t.has = wire::Transport::HasAny;
            t.playing = pos->getIsPlaying(); t.recording = pos->getIsRecording(); t.looping = pos->getIsLooping();
            if (auto v = pos->getBpm()) { t.bpm = *v; t.has |= wire::Transport::HasBpm; }
            if (auto v = pos->getPpqPosition()) { t.ppq = *v; t.has |= wire::Transport::HasPpq; }
            if (auto v = pos->getPpqPositionOfLastBarStart()) { t.ppqOfBar = *v; t.has |= wire::Transport::HasBar; }
            if (auto v = pos->getTimeInSeconds()) { t.seconds = *v; t.has |= wire::Transport::HasSeconds; }
            if (auto v = pos->getTimeInSamples()) { t.samples = *v; t.has |= wire::Transport::HasSamples; }
            if (auto v = pos->getTimeSignature()) { t.numerator = v->numerator; t.denominator = v->denominator; t.has |= wire::Transport::HasSignature; }
            if (auto v = pos->getLoopPoints()) { t.loopStart = v->ppqStart; t.loopEnd = v->ppqEnd; t.has |= wire::Transport::HasLoop; }
            if (auto v = pos->getHostTimeNs()) { t.hostTimeNs = *v; t.has |= wire::Transport::HasHostTime; }
        }

    auto& in = s.midiIn;
    in.count = 0; in.bytes = 0;
    for (const auto m : midi)
    {
        if (m.samplePosition < start || m.samplePosition >= start + length) continue;
        if (in.count >= (uint32_t) wire::maxMidiEvents || in.bytes + (uint32_t) m.numBytes > (uint32_t) wire::maxMidiBytes) break;
        in.events[in.count] = { m.samplePosition - start, (uint32_t) m.numBytes, in.bytes };
        std::memcpy (in.data + in.bytes, m.data, (size_t) m.numBytes);
        in.bytes += (uint32_t) m.numBytes;
        ++in.count;
    }
    s.changeCount = 0;
    for (int i = 0; i < count && s.changeCount < (uint32_t) wire::maxChanges; ++i)
        if (samples[i] >= start && samples[i] < start + length)
            s.changes[s.changeCount++] = { samples[i] - start, parameters[i], values[i] };

    int64_t deadline = deadlineMicros.load();
    if (deadline <= 0) deadline = offline.load() ? 60'000'000 : kf::largest<int64_t> (1000, (int64_t) (1.0e6 * length / rate));
    switch (lines->soundCall->call (deadline))
    {
        case apart::Caller::Result::Answered:
        {
            for (int c = 0; c < channels; ++c)
                std::memcpy (audio.getWritePointer (c, start), s.audio[c], sizeof (float) * (size_t) length);
            auto& out = s.midiOut;
            for (uint32_t i = 0; i < out.count && i < (uint32_t) wire::maxMidiEvents; ++i)
                midiAnswer.addEvent (out.data + out.events[i].at, (int) out.events[i].size, out.events[i].sample + start);
            if (s.latency != latencyHeard.load()) { latencyHeard = s.latency; triggerAsyncUpdate(); }
            break;
        }
        case apart::Caller::Result::Late:
            for (int c = 0; c < audio.getNumChannels(); ++c) audio.clear (c, start, length);
            ++late;
            break;
        case apart::Caller::Result::Gone:
            for (int c = 0; c < audio.getNumChannels(); ++c) audio.clear (c, start, length);
            wentAway();
            break;
    }
}

// The plug-in's own knob turns and gestures, told to Kalibre's listeners (automation, last touched).
void PluginApart::noticeThePluginsChanges()
{
    auto& s = wire::soundOf (lines->sound);
    const uint32_t changed = s.pluginChanged.load (std::memory_order_acquire);
    if (changed == pluginChangesSeen) return;
    pluginChangesSeen = changed;
    auto& params = getParameters();
    auto* mirror = wire::parametersOf (lines->sound);
    for (size_t i = 0; i < fromPluginSeen.size(); ++i)
    {
        auto* p = params[(int) i];
        const uint32_t g = mirror[i].gestures.load (std::memory_order_acquire);
        const uint32_t f = mirror[i].fromPlugin.load (std::memory_order_acquire);
        if (g != gesturesSeen[i] && (gesturesSeen[i] & 1) == 0) { p->beginChangeGesture(); ++gesturesSeen[i]; }
        if (f != fromPluginSeen[i])
        {
            fromPluginSeen[i] = f;
            static_cast<Parameter*> (p)->changedAt.store (kf::time::msCounter(), std::memory_order_relaxed);
            p->sendValueChangedMessageToListeners (mirror[i].value.load());
        }
        while (gesturesSeen[i] != g)
        {
            ++gesturesSeen[i];
            if (gesturesSeen[i] & 1) p->beginChangeGesture(); else p->endChangeGesture();
        }
    }
}

void PluginApart::handleAsyncUpdate()
{
    if (latencyHeard.load() != getLatencySamples()) setLatencySamples (latencyHeard.load());
    static thread_local bool telling = false;
    if (gone.load() && onGone && ! telling) { telling = true; onGone (*this); telling = false; }
}

//==============================================================================
// ARA apart (layer 7): Kalibre's side of a session that runs in the helper. It
// sends the layout Kalibre works out and asks for the archive and the news;
// the helper reads the recordings and answers the plug-in's ARA calls itself.
namespace
{
class ApartAra final : public AraSession, private kf::Timer
{
public:
    ApartAra (PluginApart& s, std::string startedWith, std::function<void()> ready)
        : stand (s), kept (std::move (startedWith)), onReady (std::move (ready))
    {
        startTimer (50);
    }

    ~ApartAra() override
    {
        stopTimer();
        std::string none, answer;
        if (! stand.hasGone()) stand.control ((uint32_t) wire::Op::AraEnd, none, answer, 10'000'000);
    }

    // Not ready while its helper isn't answering (hung, or busy for long): the song's layout waits.
    bool ready() const override { poll(); return isReady && ! stand.hasGone() && ! quiet(); }
    int heard() const override { poll(); return news; }

    void apply (const AraLayout& layout, const WhilePluginStopped& whilePluginStopped) override
    {
        kf::MemoryOutputStream o;
        layout.write (o);
        const auto send = [&]
        {
            std::string answer;
            stand.control ((uint32_t) wire::Op::AraUpdate, o.bytes(), answer, 60'000'000);
        };
        if (whilePluginStopped) whilePluginStopped (send); else send();
        fetchArchive();
    }

    // Asked of the helper; if it has gone, the last one it gave (a save after a crash keeps the edit).
    std::string archive() override { fetchArchive(); return kept; }

private:
    // A helper that doesn't answer is asked again only after two seconds, and never held
    // for long: Kalibre's window doesn't wait on a plug-in (AraHost.h).
    bool quiet() const { return kf::time::msCounter() < quietUntil; }
    void wentQuiet() const { quietUntil = kf::time::msCounter() + 2000; }

    void poll() const
    {
        if (stand.hasGone() || quiet()) return;
        std::string none, answer;
        if (! stand.control ((uint32_t) wire::Op::AraState, none, answer, 250'000)) { wentQuiet(); return; }
        kf::MemoryInputStream in (answer, false);
        isReady = in.readBool();
        news = in.readInt();
    }

    void fetchArchive()
    {
        if (stand.hasGone() || ! isReady || quiet()) return;
        std::string none, answer;
        if (! stand.control ((uint32_t) wire::Op::AraArchive, none, answer, 30'000'000)) { wentQuiet(); return; }
        kf::MemoryInputStream in (answer, false);
        kept = in.readString();
        fetchedAt = kf::time::msCounter();
    }

    void timerCallback() override
    {
        const int before = news;
        poll();
        if (isReady && ! told) { told = true; if (onReady) onReady(); }
        // Its news may be an edit: kept here too (at most once a second), in case its helper goes.
        if (news != before && kf::time::msCounter() - fetchedAt > 1000) fetchArchive();
    }

    PluginApart& stand;
    std::string kept;
    std::function<void()> onReady;
    mutable bool isReady = false;
    mutable int news = 0;
    mutable uint32 quietUntil = 0;
    bool told = false;
    uint32 fetchedAt = 0;
};
} // namespace

std::unique_ptr<AraSession> PluginApart::startAra (const std::string& archive, std::function<void()> onReady)
{
    kf::MemoryOutputStream o;
    o.writeString (kf::String::fromUTF8 (archive.c_str()));
    std::string answer;
    if (gone.load() || ! control ((uint32_t) wire::Op::AraStart, o.bytes(), answer, 30'000'000)) return nullptr;
    return std::make_unique<ApartAra> (*this, archive, std::move (onReady));
}

//==============================================================================
// The helper: the real plug-in, played as Kalibre asks.
namespace
{
struct Helper : private AudioProcessorListener
{
    apart::Memory soundMemory, controlMemory;
    apart::Doorbell soundIn, soundOut, controlIn, controlOut;
    std::unique_ptr<apart::Answerer> sound, control;
    PluginManager* plugins = nullptr;
    std::unique_ptr<AudioPluginInstance> plugin;
    int parameterCount = 0;
    std::atomic<bool> prepared { false };
    std::atomic<bool> inBlock { false };   // the sound thread is inside a block (the plug-in in use)

    // Not played from here on, and any block being played finished first: so the plug-in can be
    // released, re-laid-out or joined to its ARA session safely. Whether it had been prepared.
    bool stop()
    {
        const bool was = prepared.exchange (false);
        while (inBlock.load()) std::this_thread::yield();
        return was;
    }
    std::vector<uint32_t> fromKalibreSeen;
    uint32_t kalibreChangesSeen = 0;
    uint32 workgroupVersion = 0;   // of Kalibre's audio workgroup, as last fetched (layer 5)
    MidiBuffer midi, piece, out;
    std::string request, answer;
    std::thread soundThread;
    std::unique_ptr<apartwindow::Host> window;   // its window, while Kalibre shows it
    std::unique_ptr<AraSession> ara;             // its ARA session (layer 7): ended before the plug-in

    // A change ARA asks to be made with the plug-in stopped (joining it, ending its session),
    // when Kalibre hasn't stopped it already.
    void whileStopped (const std::function<void()>& change)
    {
        const bool was = stop();
        if (was) plugin->releaseResources();
        change();
        if (was) plugin->prepareToPlay (rate, block);
        prepared = was;
    }
    double rate = 48000;
    int block = 512;

    // Kalibre's own sets, applied here, aren't told back as the plug-in's.
    static bool& applying() { static thread_local bool a = false; return a; }

    struct Head : AudioPlayHead
    {
        const wire::Transport* t = nullptr;
        Optional<PositionInfo> getPosition() const override
        {
            if (t == nullptr || (t->has & wire::Transport::HasAny) == 0) return {};
            PositionInfo p;
            p.setIsPlaying (t->playing != 0); p.setIsRecording (t->recording != 0); p.setIsLooping (t->looping != 0);
            if (t->has & wire::Transport::HasBpm) p.setBpm (t->bpm);
            if (t->has & wire::Transport::HasPpq) p.setPpqPosition (t->ppq);
            if (t->has & wire::Transport::HasBar) p.setPpqPositionOfLastBarStart (t->ppqOfBar);
            if (t->has & wire::Transport::HasSeconds) p.setTimeInSeconds (t->seconds);
            if (t->has & wire::Transport::HasSamples) p.setTimeInSamples (t->samples);
            if (t->has & wire::Transport::HasSignature) p.setTimeSignature (TimeSignature { t->numerator, t->denominator });
            if (t->has & wire::Transport::HasLoop) p.setLoopPoints (LoopPoints { t->loopStart, t->loopEnd });
            if (t->has & wire::Transport::HasHostTime) p.setHostTimeNs (t->hostTimeNs);
            return p;
        }
    } head;

    wire::Sound& s() const { return wire::soundOf (soundMemory); }
    wire::Parameter* mirror() const { return wire::parametersOf (soundMemory); }

    void audioProcessorParameterChanged (AudioProcessor*, int index, float value) override
    {
        if (index < 0 || index >= parameterCount) return;
        mirror()[index].value.store (value, std::memory_order_relaxed);
        if (applying()) return;
        mirror()[index].fromPlugin.fetch_add (1, std::memory_order_release);
        s().pluginChanged.fetch_add (1, std::memory_order_release);
    }
    void audioProcessorChanged (AudioProcessor*, const ChangeDetails&) override {}
    void audioProcessorParameterChangeGestureBegin (AudioProcessor*, int index) override { gesture (index); }
    void audioProcessorParameterChangeGestureEnd (AudioProcessor*, int index) override { gesture (index); }
    void gesture (int index)
    {
        if (index < 0 || index >= parameterCount || applying()) return;
        mirror()[index].gestures.fetch_add (1, std::memory_order_release);
        s().pluginChanged.fetch_add (1, std::memory_order_release);
    }

    //==========================================================================
    // A control request, run on the message thread, as plug-ins expect.
    bool handle (wire::Op op, kf::MemoryInputStream& in, kf::MemoryOutputStream& o)
    {
        switch (op)
        {
            case wire::Op::Open:
            {
                const auto ref = readRef (in);
                rate = in.readDouble();
                block = in.readInt();
                vst3::choose (in.readBool());
                au::choose (in.readBool());
                ladspa::choose (in.readBool());
#if ! KF_WINDOWS
                lv2::choose (in.readBool());
#endif
                kf::String error;
                kf::String (ref.name).copyToUTF8 (crashcontext::helperPlugin, sizeof (crashcontext::helperPlugin) - 1);   // a crash while it opens is its too
                plugin = plugins->create (ref, rate, block, error);
                if (plugin == nullptr) { o.writeString (error.isNotEmpty() ? error : kf::String ("it couldn't be opened")); return false; }
                plugin->getName().copyToUTF8 (crashcontext::helperPlugin, sizeof (crashcontext::helperPlugin) - 1);
                parameterCount = kf::smallest (plugin->getParameters().size(), wire::maxParameters);
                for (int i = 0; i < parameterCount; ++i) mirror()[i].value.store (plugin->getParameters()[i]->getValue());
                s().parameterCount = (uint32_t) parameterCount;
                fromKalibreSeen.assign ((size_t) parameterCount, 0);
                plugin->addListener (this);
                plugin->setPlayHead (&head);
                head.t = &s().transport;
                writeInfo (o, *plugin, parameterCount);
                // The plug-in's own thread for its sound, real-time as Kalibre's audio thread is.
                soundThread = std::thread ([this] { playing(); });
                return true;
            }
            case wire::Op::Prepare:
            {
                rate = in.readDouble();
                block = in.readInt();
                const bool offline = in.readBool();
                const auto service = toJuce (in.readString());
                const auto version = (uint32) in.readInt();
                // Kalibre's audio workgroup, asked for again when its device has changed.
                if (! offline && version != workgroupVersion && apartworkgroup::fetch (service)) workgroupVersion = version;
                stop();
                plugin->setNonRealtime (offline);
                plugin->setRateAndBufferSizeDetails (rate, block);
                plugin->prepareToPlay (rate, block);
                midi.ensureSize (8192); piece.ensureSize (8192); out.ensureSize (8192);
                prepared = true;
                o.writeInt (plugin->getLatencySamples());
                return true;
            }
            case wire::Op::Release: stop(); plugin->releaseResources(); return true;
            case wire::Op::Reset: plugin->reset(); return true;
            case wire::Op::SetOffline: plugin->setNonRealtime (in.readBool()); return true;
            case wire::Op::GetState:
            {
                juce::MemoryBlock state;   // JUCE's, as the plug-in gives it
                plugin->getStateInformation (state);
                o.write (state.getData(), state.getSize());
                return true;
            }
            case wire::Op::SetState:
            {
                std::string state;
                in.readIntoString (state);
                plugin->setStateInformation (state.data(), (int) state.size());
                return true;
            }
            case wire::Op::CheckLayout: o.writeBool (plugin->checkBusesLayoutSupported (readLayout (in))); return true;
            case wire::Op::SetLayout:
            {
                const bool was = stop();   // not played while its buses change
                const bool ok = plugin->setBusesLayout (readLayout (in));
                if (was) plugin->prepareToPlay (rate, block);
                prepared = was;
                return ok;
            }
            case wire::Op::OpenWindow:
                window.reset();
                window = apartwindow::Host::open (*plugin, s().window);
                window->writeOpened (o);
                return true;
            case wire::Op::CloseWindow: window.reset(); return true;
            case wire::Op::SetWindowSize:
            {
                if (window == nullptr) return false;
                const int w = in.readInt(), h = in.readInt();
                window->resize (w, h, o);
                return true;
            }
            case wire::Op::SetWindowScale:
                if (window == nullptr) return false;
                window->scale (in.readFloat(), o);
                return true;
            case wire::Op::WindowPicture:
                if (window == nullptr) return false;
                window->picture (o);
                return true;
            case wire::Op::DropFile:
            {
                const kf::File file (in.readString());   // dropped on the plug-in's JUCE view
                const float x = in.readFloat(), y = in.readFloat();
                if (window == nullptr) { o.writeString ("its window isn't open"); return false; }
                kf::String said;
                const bool ok = kontakt::dropFile (window->shown(), file, { x, y }, said);
                o.writeString (said);
                return ok;
            }
            case wire::Op::AraStart:
            {
                const std::string archive = in.readString();
                if (ara != nullptr) whileStopped ([this] { ara.reset(); });
                ara = startAraHere (*plugin, archive, {}, [this] (std::function<void()> change) { whileStopped (change); });
                if (ara == nullptr) { o.writeString (araAvailable() ? "it doesn't offer ARA" : "this Kalibre is built without ARA"); return false; }
                return true;
            }
            case wire::Op::AraState:
                o.writeBool (ara != nullptr && ara->ready());
                o.writeInt (ara != nullptr ? ara->heard() : 0);
                return true;
            case wire::Op::AraUpdate:
                // Kalibre has stopped the plug-in for it (Release), as ARA asks.
                if (ara == nullptr) return false;
                ara->apply (AraLayout::read (in), {});
                return true;
            case wire::Op::AraArchive:
                if (ara == nullptr) return false;
                o.writeString (kf::String::fromUTF8 (ara->archive().c_str()));
                return true;
            case wire::Op::AraEnd:
                if (ara != nullptr) whileStopped ([this] { ara.reset(); });
                return true;
            case wire::Op::SetProgram: plugin->setCurrentProgram (in.readInt()); o.writeInt (plugin->getLatencySamples()); return true;
            case wire::Op::ChangeProgramName:
            {
                const int i = in.readInt();
                plugin->changeProgramName (i, toJuce (in.readString()));
                o.writeString (plugin->getProgramName (i));
                return true;
            }
            case wire::Op::ParameterText:
            {
                const int i = in.readInt();
                const float v = in.readFloat();
                if (i < 0 || i >= parameterCount) return false;
                o.writeString (plugin->getParameters()[i]->getText (v, 1024));
                return true;
            }
            case wire::Op::ParameterFromText:
            {
                const int i = in.readInt();
                const auto text = toJuce (in.readString());
                if (i < 0 || i >= parameterCount) return false;
                o.writeFloat (plugin->getParameters()[i]->getValueForText (text));
                return true;
            }
            default: return false;
        }
    }

    // The control line, on a thread of its own; each request run on the message thread.
    void controlling()
    {
        auto& c = wire::controlOf (controlMemory);
        std::string reply;
        for (;;)
        {
            const auto next = control->next();
            if (next != apart::Answerer::Next::Call) std::_Exit (0);   // Kalibre asked, or has gone
            const auto op = (wire::Op) c.op;
            if (op == wire::Op::Part)
            {
                if (c.offset == 0) request.clear();
                request.append ((const char*) c.data, c.bytes);
                c.ok = 1; c.total = 0; c.bytes = 0;
                control->answered();
                continue;
            }
            if (op == wire::Op::More)
            {
                const auto at = (size_t) c.offset;
                const auto n = at < reply.size() ? kf::smallest (reply.size() - at, sizeof (c.data)) : (size_t) 0;
                if (n > 0) std::memcpy (c.data, reply.data() + at, n);
                c.bytes = (uint32_t) n;
                control->answered();
                continue;
            }
            if (c.offset == 0) request.clear();
            request.append ((const char*) c.data, c.bytes);
            bool ok = false;
            reply.clear();
            if (op == wire::Op::Stop)
            {
                c.ok = 1; c.total = 0; c.bytes = 0;
                control->answered();
                std::_Exit (0);   // as the scanner's helper: a plug-in that crashes as it's let go of can't spoil anything
            }
            kf::WaitableEvent done;
            kf::messages::post ([&]
            {
                kf::MemoryInputStream in (request, false);
                kf::MemoryOutputStream o (reply, false);
                ok = plugin != nullptr || op == wire::Op::Open ? handle (op, in, o) : false;
                if (! ok && reply.empty()) o.writeString ("not done");
                o.flush();
                done.signal();
            });
            done.wait();
            c.ok = ok ? 1 : 0;
            c.total = reply.size();
            const auto n = kf::smallest (reply.size(), sizeof (c.data));
            if (n > 0) std::memcpy (c.data, reply.data(), n);
            c.bytes = (uint32_t) n;
            control->answered();
        }
    }

    //==========================================================================
    // The sound line: one call, one block (or a part of one), played in place.
    void playing()
    {
        apart::makeRealtime ((int64_t) (1.0e6 * block / rate));
        float* pointers[wire::maxChannels];
        AudioBuffer<float> view;
        for (;;)
        {
            const auto next = sound->next();
            if (next != apart::Answerer::Next::Call) std::_Exit (0);
            auto& w = s();
            w.inWorkgroup = apartworkgroup::joinNewest() ? 1 : 0;   // joined (again) before it plays
            const int n = kf::smallest ((int) w.samples, wire::maxSamples), channels = kf::smallest ((int) w.channels, wire::maxChannels);
            inBlock = true;   // said before looking, so stop() either sees it or this sees it stopped
            if (! prepared.load() || plugin == nullptr)
            {
                inBlock = false;
                for (int c = 0; c < channels; ++c) std::fill (w.audio[c], w.audio[c] + n, 0.0f);
                w.midiOut.count = 0; w.midiOut.bytes = 0;
                sound->answered();
                continue;
            }
            // Kalibre's parameter sets since the last call.
            if (const auto k = w.kalibreChanged.load (std::memory_order_acquire); k != kalibreChangesSeen)
            {
                kalibreChangesSeen = k;
                auto& params = plugin->getParameters();
                applying() = true;
                for (int i = 0; i < parameterCount; ++i)
                    if (const auto f = mirror()[i].fromKalibre.load (std::memory_order_acquire); f != fromKalibreSeen[(size_t) i])
                    {
                        fromKalibreSeen[(size_t) i] = f;
                        params[i]->setValue (mirror()[i].wanted.load (std::memory_order_relaxed));
                        // Read back as the plug-in has it (rounded to its steps), as Kalibre would see it in
                        // Kalibre; unless Kalibre has set it again meanwhile: that's applied next call.
                        if (mirror()[i].fromKalibre.load (std::memory_order_acquire) == f)
                            mirror()[i].value.store (params[i]->getValue(), std::memory_order_relaxed);
                    }
                applying() = false;
            }
            midi.clear();
            for (uint32_t i = 0; i < w.midiIn.count && i < (uint32_t) wire::maxMidiEvents; ++i)
                midi.addEvent (w.midiIn.data + w.midiIn.events[i].at, (int) w.midiIn.events[i].size, w.midiIn.events[i].sample);
            out.clear();
            // Cut where Kalibre's changes fall, each set at its sample (0089).
            int at = 0;
            uint32_t ci = 0;
            auto& params = plugin->getParameters();
            while (at < n)
            {
                applying() = true;
                while (ci < w.changeCount && w.changes[ci].sample <= at)
                {
                    const auto& ch = w.changes[ci++];
                    if (ch.parameter >= 0 && ch.parameter < parameterCount)
                    {
                        params[ch.parameter]->setValue (ch.value);
                        mirror()[ch.parameter].value.store (params[ch.parameter]->getValue(), std::memory_order_relaxed);
                    }
                }
                applying() = false;
                const int end = ci < w.changeCount ? kf::limit (at + 1, n, (int) w.changes[ci].sample) : n;
                for (int c = 0; c < channels; ++c) pointers[c] = w.audio[c] + at;
                view.setDataToReferTo (pointers, channels, end - at);
                if (at == 0 && end == n)
                {
                    plugin->processBlock (view, midi);
                    out.swapWith (midi);
                }
                else
                {
                    piece.clear();
                    piece.addEvents (midi, at, end - at, -at);
                    plugin->processBlock (view, piece);
                    out.addEvents (piece, 0, -1, at);
                }
                at = end;
            }
            auto& mo = w.midiOut;
            mo.count = 0; mo.bytes = 0;
            for (const auto m : out)
            {
                if (mo.count >= (uint32_t) wire::maxMidiEvents || mo.bytes + (uint32_t) m.numBytes > (uint32_t) wire::maxMidiBytes) break;
                mo.events[mo.count++] = { m.samplePosition, (uint32_t) m.numBytes, mo.bytes };
                std::memcpy (mo.data + mo.bytes, m.data, (size_t) m.numBytes);
                mo.bytes += (uint32_t) m.numBytes;
            }
            w.latency = plugin->getLatencySamples();
            inBlock = false;
            sound->answered();
        }
    }
};
} // namespace

int PluginApart::runHelper (int argc, char* argv[])
{
    runningAsHelper = true;
    useJuceMessageLoop();   // kf's messages, here too (0194, layer 6)
    std::vector<std::string> args (argv, argv + argc);
    std::vector<std::string> rest (args.begin() + 1, args.end());
    // Its crash written where Kalibre said, naming its plug-in (layer 4, 0073).
    for (size_t i = 0; i + 1 < rest.size(); ++i)
        if (rest[i] == "--crash-report") crash::installForHelper (File (String (rest[i + 1])), KALIBRE_VERSION);
    const auto soundHanded = apart::handedOver (rest, soundLine, lineCount);
    const auto controlHanded = apart::handedOver (rest, controlLine, lineCount);

    ScopedJuceInitialiser_GUI gui;
   #if KF_MAC
    Process::setDockIconVisible (false);
   #endif
    auto* h = new Helper();   // never deleted: the helper ends with _Exit, as the scanner's does (0047)
    std::string why;
    h->soundMemory = apart::Memory::adopt (soundHanded.memory, wire::soundBytes, why);
    h->controlMemory = apart::Memory::adopt (controlHanded.memory, wire::controlBytes, why);
    if (! h->soundMemory.valid() || ! h->controlMemory.valid()) { std::fprintf (stderr, "plug-in helper: %s\n", why.c_str()); return 2; }
    h->soundIn = apart::Doorbell::adoptWaiting (soundHanded.toHelper, soundHanded.kalibre);
    h->soundOut = apart::Doorbell::adoptRinging (soundHanded.toKalibre);
    h->controlIn = apart::Doorbell::adoptWaiting (controlHanded.toHelper, controlHanded.kalibre);
    h->controlOut = apart::Doorbell::adoptRinging (controlHanded.toKalibre);
    h->sound = std::make_unique<apart::Answerer> (h->soundMemory, h->soundIn, h->soundOut);
    h->control = std::make_unique<apart::Answerer> (h->controlMemory, h->controlIn, h->controlOut);
    if (! h->sound->agrees() || ! h->control->agrees()) { std::fprintf (stderr, "plug-in helper: not the same channel as Kalibre's\n"); return 3; }
    h->plugins = new PluginManager();   // its own list, read from Kalibre's folder (never saved: _Exit)
    std::thread ([h] { h->controlling(); }).detach();
    h->control->ready();
    // Run in steps, not runDispatchLoop: in a program with no app around it (the
    // tests', the benchmark's) AppKit's own loop returns at once on the Mac.
    for (;;) MessageManager::getInstance()->runDispatchLoopUntil (1000);
    std::_Exit (0);
}

} // namespace kal
