/*
    Lv2Instance - Kalibre's own LV2 hosting, its second part (stage 6,
    decision 0199 layer 4; docs/framework/lv2-host.md): an LV2 plug-in opened
    and played, straight on lilv (LV2's own library, the copy that comes with
    JUCE), not through JUCE's hosting. The plug-in is one of Kalibre's own
    (kf::plugins::Plugin), held by its DeviceInstance as the CLAP and LADSPA hosts'
    are.
    Every choice JUCE's LV2 hosting makes, this makes the same, step for step:
    the features it offers (and a plug-in refused for one it needs and isn't
    offered), its ports (control, CV, audio, atom; any other kind refused), its
    parameters (each input control port by its symbol, then each patch:writable
    property, sorted by its URI; the lv2:enabled port as a bypass, turned the
    other way up; the latency and free-wheeling ports hidden) in their port
    groups, its buses from its port groups and channel designations, its
    presets as programs, its state kept by lilv as text (the same bytes),
    its default state given when it asks, the plug-in made again at each
    prepareToPlay (the rate can't change otherwise) with its state carried
    over, the song's position and MIDI into its atom sequences, MIDI and
    parameter changes out of them, its latency read after each block, free
    wheeling while it renders offline, and its worker (work it asks for done
    on a thread of its own, the answers given back after its next block).
    A song saved with either opens with the other, and sounds the same, bit
    for bit (Tests/App/TestOwnLv2.cpp).
    Better than JUCE's, where nothing it hears or saves changes: what the
    plug-in changes itself (a knob turned in its window, a state changed) is
    told to Kalibre on the message thread, not from the audio thread, and each
    plug-in's worker answers only it (JUCE's shared one could hand one
    plug-in's answers to another's audio thread).
    Its window too (Lv2View), as JUCE's LV2 hosting shows it, choice for
    choice: the one of the system's own kind chosen as JUCE's chooses it (a
    Cocoa view on the Mac, an X11 window on Linux), its library opened with
    the plug-in, made with what JUCE's gives it, in a view of Kalibre's own;
    its size, resizing either side, its scale, its knobs both ways (and their
    gestures), what the plug-in sends it, made again with the plug-in at
    prepareToPlay. Where JUCE's asked for memory or waited on the audio
    thread for what the plug-in sends its window, this doesn't
    (ProcessorToUi). JUCE's quirks kept are said where they are.
    Built on the Mac and Linux; Kalibre lists LV2 plug-ins on Linux only.
    No JUCE.
*/
#include "Lv2Host.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "Lv2World.h"
#include "DevicePanel.h"
#include "Plugin.h"
#include "Locks.h"
#include "Threads.h"
#include "Messages.h"
#include "System.h"
#include "Files.h"
#include "Weak.h"
#include "Lv2Ui.h"
#include "Programs.h"

#ifdef Bool
 #undef Bool   // X11's
#endif
#ifdef verify
 #undef verify   // an older Mac SDK's
#endif

#if defined (__clang__)
 #pragma clang diagnostic push
 #pragma clang diagnostic ignored "-Wzero-as-null-pointer-constant"
 #pragma clang diagnostic ignored "-Wcast-align"
 #pragma clang diagnostic ignored "-Wparentheses"
 #pragma clang diagnostic ignored "-Wnullability-extension"
 #pragma clang diagnostic ignored "-Wsign-conversion"
#elif defined (__GNUC__)
 #pragma GCC diagnostic push
 #pragma GCC diagnostic ignored "-Wzero-as-null-pointer-constant"
 #pragma GCC diagnostic ignored "-Wcast-align"
 #pragma GCC diagnostic ignored "-Wparentheses"
 #pragma GCC diagnostic ignored "-Wsign-conversion"
#endif
extern "C"
{
#include "lv2/atom/atom.h"
#include "lv2/atom/forge.h"
#include "lv2/atom/util.h"
#include "lv2/buf-size/buf-size.h"
#include "lv2/core/lv2.h"
#include "lv2/data-access/data-access.h"
#include "lv2/instance-access/instance-access.h"
#include "lv2/log/log.h"
#include "lv2/midi/midi.h"
#include "lv2/options/options.h"
#include "lv2/parameters/parameters.h"
#include "lv2/patch/patch.h"
#include "lv2/port-groups/port-groups.h"
#include "lv2/presets/presets.h"
#include "lv2/resize-port/resize-port.h"
#include "lv2/state/state.h"
#include "lv2/time/time.h"
#include "lv2/ui/ui.h"
#include "lv2/units/units.h"
#include "lv2/urid/urid.h"
#include "lv2/worker/worker.h"
}
#if defined (__clang__)
 #pragma clang diagnostic pop
#elif defined (__GNUC__)
 #pragma GCC diagnostic pop
#endif

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace kal::lv2
{
namespace
{

std::atomic<int>& choice() { static std::atomic<int> c { -1 }; return c; }

//==============================================================================
// lilv's nodes, freed when they go.
struct FreeNode { void operator() (LilvNode* n) const noexcept { lilv_node_free (n); } };
using Node = std::unique_ptr<LilvNode, FreeNode>;
struct FreeNodes { void operator() (LilvNodes* n) const noexcept { lilv_nodes_free (n); } };
using Nodes = std::unique_ptr<LilvNodes, FreeNodes>;
struct FreeState { void operator() (LilvState* s) const noexcept { lilv_state_free (s); } };

Node uri (LilvWorld* w, const char* u) { return Node (lilv_new_uri (w, u)); }

template <typename Fn>
void forEach (const LilvNodes* nodes, Fn&& fn)
{
    if (nodes == nullptr) return;
    LILV_FOREACH (nodes, i, nodes) fn (lilv_nodes_get (nodes, i));
}

// A node's words: a URI's, or anything's (JUCE's lilvNodeToUriString and lilvNodeToString).
std::string uriOf (const LilvNode* n)
{
    const char* s = n != nullptr ? lilv_node_as_uri (n) : nullptr;
    return s != nullptr ? s : "";
}
std::string stringOf (const LilvNode* n)
{
    const char* s = n != nullptr ? lilv_node_as_string (n) : nullptr;
    return s != nullptr ? s : "";
}

// A number, from a float or a whole number; else the fallback (JUCE's Port::getFloatValue).
float floatOf (const LilvNode* n, float fallback)
{
    if (lilv_node_is_float (n) || lilv_node_is_int (n)) return lilv_node_as_float (n);
    return fallback;
}

//==============================================================================
// Each URI the plug-in names, numbered from 1 in the order first asked for (jalv's symap,
// as JUCE's SymbolMap): the same numbers JUCE's gives it, asked for in the same order.
class SymbolMap
{
public:
    LV2_URID map (const char* u)
    {
        const std::string s = u != nullptr ? u : "";
        const auto it = std::lower_bound (indices.begin(), indices.end(), s,
                                          [this] (std::size_t i, const std::string& str) { return strings[i] < str; });
        if (it != indices.end() && strings[*it] == s) return static_cast<LV2_URID> (*it + 1);
        const auto index = strings.size();
        indices.insert (it, index);
        strings.push_back (s);
        return static_cast<LV2_URID> (index + 1);
    }
    const char* unmap (LV2_URID urid) const
    {
        const auto index = (std::size_t) (LV2_URID) (urid - 1);
        return index < strings.size() ? strings[index].c_str() : nullptr;
    }
    LV2_URID_Map mapFeature() { return { this, [] (LV2_URID_Map_Handle h, const char* u) { return static_cast<SymbolMap*> (h)->map (u); } }; }
    LV2_URID_Unmap unmapFeature()
    {
        return { this, [] (LV2_URID_Unmap_Handle h, LV2_URID u) { return static_cast<const SymbolMap*> (h)->unmap (u); } };
    }

private:
    std::deque<std::string> strings;   // a deque: what unmap gave stays where it is
    std::vector<std::size_t> indices;
};

struct UsefulUrids
{
    explicit UsefulUrids (SymbolMap& m) : symap (m) {}
    SymbolMap& symap;
   #define X(token) const LV2_URID m##token = symap.map (token);
    X (LV2_ATOM__Bool)
    X (LV2_ATOM__Double)
    X (LV2_ATOM__Float)
    X (LV2_ATOM__Int)
    X (LV2_ATOM__Long)
    X (LV2_ATOM__Object)
    X (LV2_ATOM__Sequence)
    X (LV2_ATOM__atomTransfer)
    X (LV2_ATOM__beatTime)
    X (LV2_ATOM__eventTransfer)
    X (LV2_ATOM__frameTime)
    X (LV2_LOG__Error)
    X (LV2_LOG__Note)
    X (LV2_LOG__Trace)
    X (LV2_LOG__Warning)
    X (LV2_MIDI__MidiEvent)
    X (LV2_PATCH__Set)
    X (LV2_PATCH__property)
    X (LV2_PATCH__value)
    X (LV2_STATE__StateChanged)
    X (LV2_TIME__Position)
    X (LV2_TIME__barBeat)
    X (LV2_TIME__beat)
    X (LV2_TIME__beatUnit)
    X (LV2_TIME__beatsPerBar)
    X (LV2_TIME__beatsPerMinute)
    X (LV2_TIME__frame)
    X (LV2_TIME__speed)
    X (LV2_TIME__bar)
    X (LV2_UI__floatProtocol)
    X (LV2_UNITS__beat)
    X (LV2_UNITS__frame)
   #undef X
};

// What the plug-in says on stderr, as JUCE's (which stops a debug build on an error or warning).
class Log
{
public:
    LV2_Log_Log* feature() { return &log; }

private:
    static int vprintfCallback (LV2_Log_Handle, LV2_URID, const char* fmt, va_list ap) { return std::vfprintf (stderr, fmt, ap); }
    static int printfCallback (LV2_Log_Handle h, LV2_URID type, const char* fmt, ...)
    {
        va_list list;
        va_start (list, fmt);
        const auto result = vprintfCallback (h, type, fmt, list);
        va_end (list);
        return result;
    }
    LV2_Log_Log log { this, printfCallback, vprintfCallback };
};

// The features offered, and the list of them ending in null that a plug-in is given.
struct Features
{
    explicit Features (std::vector<LV2_Feature>&& f) : features (std::move (f))
    {
        for (const auto& x : features) pointers.push_back (&x);
        pointers.push_back (nullptr);
    }
    std::vector<LV2_Feature> features;
    std::vector<const LV2_Feature*> pointers;
};

// An atom forge for a URI map (JUCE's lv2_shared::AtomForge).
class AtomForge
{
public:
    explicit AtomForge (LV2_URID_Map m) : map (m), chunk (map.map (map.handle, LV2_ATOM__Chunk)) { lv2_atom_forge_init (&forge, &map); }
    void setBuffer (void* buf, std::size_t size) { lv2_atom_forge_set_buffer (&forge, static_cast<uint8_t*> (buf), size); }
    LV2_Atom_Forge* get() { return &forge; }
    const LV2_Atom_Forge* get() const { return &forge; }
    void writeChunk (uint32_t size) { lv2_atom_forge_atom (&forge, size, chunk); }

private:
    LV2_URID_Map map;
    LV2_Atom_Forge forge;
    LV2_URID chunk;
};

// An object written into a forge, closed when it goes.
struct ObjectFrame
{
    ObjectFrame (LV2_Atom_Forge* f, LV2_URID id, LV2_URID otype) : forge (f) { lv2_atom_forge_object (forge, &frame, id, otype); }
    ~ObjectFrame() { lv2_atom_forge_pop (forge, &frame); }
    LV2_Atom_Forge_Frame frame;
    LV2_Atom_Forge* forge;
    ObjectFrame (const ObjectFrame&) = delete;
    ObjectFrame& operator= (const ObjectFrame&) = delete;
};

// A number from an atom of any numeric kind (JUCE's NumericAtomParser).
struct NumericAtomParser
{
    explicit NumericAtomParser (LV2_URID_Map m) : mapFeature (m) {}
    LV2_URID map (const char* s) const { return mapFeature.map (mapFeature.handle, s); }

    std::optional<float> parse (const LV2_Atom* atom) const
    {
        if (atom == nullptr) return {};
        const void* data = atom + 1;
        auto as = [&] (LV2_URID type, auto sample) -> std::optional<float>
        {
            using T = decltype (sample);
            if (atom->type == type && atom->size == sizeof (T)) return (float) *static_cast<const T*> (data);
            return {};
        };
        if (auto v = as (mLV2_ATOM__Bool, int32_t {})) return v;
        if (auto v = as (mLV2_ATOM__Int, int32_t {})) return v;
        if (auto v = as (mLV2_ATOM__Long, int64_t {})) return v;
        if (auto v = as (mLV2_ATOM__Float, float {})) return v;
        if (auto v = as (mLV2_ATOM__Double, double {})) return v;
        return {};
    }

    const LV2_URID_Map mapFeature;
   #define X(str) const LV2_URID m##str = map (str);
    X (LV2_ATOM__Double)
    X (LV2_ATOM__Float)
    X (LV2_ATOM__Int)
    X (LV2_ATOM__Long)
    X (LV2_ATOM__Bool)
   #undef X
};

// A patch:Set the plug-in sends (or a window): the property it sets, if it's the plug-in's own (JUCE's PatchSetHelper).
struct PatchSetHelper
{
    PatchSetHelper (LV2_URID_Map m, const char* pluginUri) : parser (m), pluginUrid (parser.map (pluginUri)) {}

    template <typename Callback>
    void processPatchSet (const LV2_Atom_Object* object, Callback&& callback) const
    {
        if (object->body.otype != mLV2_PATCH__Set) return;
        const LV2_Atom* subject = nullptr;
        const LV2_Atom* property = nullptr;
        const LV2_Atom* value = nullptr;
        LV2_Atom_Object_Query query[] { { mLV2_PATCH__subject, &subject },
                                        { mLV2_PATCH__property, &property },
                                        { mLV2_PATCH__value, &value },
                                        LV2_ATOM_OBJECT_QUERY_END };
        lv2_atom_object_query (object, query);
        if (subject != nullptr && ! (subject->type == mLV2_ATOM__URID && reinterpret_cast<const LV2_Atom_URID*> (subject)->body == pluginUrid))
            return;
        if (property == nullptr || property->type != mLV2_ATOM__URID) return;
        const auto parsed = parser.parse (value);
        if (! parsed.has_value()) return;
        callback (reinterpret_cast<const LV2_Atom_URID*> (property)->body, *parsed);
    }

    template <typename Callback>
    void processPatchSet (const LV2_Atom_Event* event, Callback&& callback) const
    {
        if (event->body.type == mLV2_ATOM__Object)
            processPatchSet (reinterpret_cast<const LV2_Atom_Object*> (&event->body), std::forward<Callback> (callback));
    }

    NumericAtomParser parser;
    LV2_URID pluginUrid;
   #define X(str) const LV2_URID m##str = parser.map (str);
    X (LV2_ATOM__Bool)
    X (LV2_ATOM__Object)
    X (LV2_ATOM__URID)
    X (LV2_PATCH__Set)
    X (LV2_PATCH__property)
    X (LV2_PATCH__subject)
    X (LV2_PATCH__value)
   #undef X
};

//==============================================================================
// The worker (LV2's worker extension): work a plug-in asks for in its block, done on a
// thread of its own, the answers given back to it after its next block. As JUCE's, with
// one queue each way for each plug-in: what the audio thread does is lock-free.
enum class Realtime { no, yes };

// Messages of any size one way: its size, then its bytes (JUCE's WorkQueue). One writer, one reader.
class WorkQueue
{
public:
    explicit WorkQueue (int size) : fifo (size), data ((std::size_t) size) {}

    LV2_Worker_Status push (std::size_t size, const void* contents)
    {
        const auto* bytes = static_cast<const char*> (contents);
        const auto numToWrite = sizeof (std::size_t) + size;
        if ((std::size_t) fifo.getFreeSpace() < numToWrite) return LV2_WORKER_ERR_NO_SPACE;
        char header[sizeof (std::size_t)];
        std::memcpy (header, &size, sizeof size);
        const auto scope = fifo.write ((int) numToWrite);
        std::size_t index = 0;
        scope.forEach ([&] (int i)
        {
            data[(std::size_t) i] = index < sizeof header ? header[index] : bytes[index - sizeof header];
            ++index;
        });
        return LV2_WORKER_SUCCESS;
    }

    // The next message into dest (its room made beforehand); empty when there's none.
    void pop (std::vector<char>& dest)
    {
        dest.clear();
        if ((std::size_t) fifo.getNumReady() < sizeof (std::size_t)) return;
        char header[sizeof (std::size_t)];
        std::size_t index = 0;
        fifo.read ((int) sizeof header).forEach ([&] (int i) { header[index++] = data[(std::size_t) i]; });
        std::size_t size = 0;
        std::memcpy (&size, header, sizeof size);
        dest.resize (size);
        index = 0;
        fifo.read ((int) size).forEach ([&] (int i) { dest[index++] = data[(std::size_t) i]; });
    }

private:
    kf::AbstractFifo fifo;
    std::vector<char> data;
};

struct HandleHolder
{
    virtual ~HandleHolder() = default;
    virtual LV2_Handle getHandle() const = 0;
    virtual const LV2_Worker_Interface* getWorkerInterface() const = 0;
};

class WorkScheduler;

// The one thread every plug-in's work is done on (JUCE's SharedThreadedWorker): made while any
// plug-in is open; a millisecond's rest when there's nothing to do.
class SharedWorker final : private kf::Thread
{
public:
    SharedWorker() : Thread ("LV2 Worker") { startThread(); }
    ~SharedWorker() override { stopThread (-1); }

    static std::shared_ptr<SharedWorker> shared()
    {
        static std::mutex lock;
        static std::weak_ptr<SharedWorker> made;
        const std::lock_guard<std::mutex> l (lock);
        if (auto w = made.lock()) return w;
        auto w = std::make_shared<SharedWorker>();
        made = w;
        return w;
    }

    void add (WorkScheduler* s)
    {
        const kf::ScopedLock l (lock);
        schedulers.push_back (s);
    }
    // Once this returns, its plug-in's work isn't being done, and won't be.
    void remove (WorkScheduler* s)
    {
        const kf::ScopedLock l (lock);
        schedulers.erase (std::remove (schedulers.begin(), schedulers.end(), s), schedulers.end());
    }

private:
    void run() override;
    kf::CriticalSection lock;
    std::vector<WorkScheduler*> schedulers;
};

class WorkScheduler
{
public:
    explicit WorkScheduler (HandleHolder& h) : holder (h) {}

    LV2_Worker_Schedule& getWorkerSchedule() { return schedule; }

    // Its answers, given back to the plug-in after its block (the audio thread).
    void processResponses()
    {
        for (;;)
        {
            outgoing.pop (message);
            const auto* worker = holder.getWorkerInterface();
            if (message.empty() || holder.getHandle() == nullptr || worker == nullptr) break;
            worker->work_response (holder.getHandle(), (uint32_t) message.size(), message.data());
        }
    }

    void registerHandle()
    {
        worker->add (this);
        registered = true;
    }
    void deregisterHandle()
    {
        registered = false;
        worker->remove (this);
    }

    // One piece of work done, on the worker's thread: false if there was none to do.
    bool workOne()
    {
        incoming.pop (buffer);
        if (buffer.empty() || holder.getHandle() == nullptr || holder.getWorkerInterface() == nullptr) return false;
        doWork (Realtime::yes, (uint32_t) buffer.size(), buffer.data());
        return true;
    }

    // JUCE's never reaches here (its plug-in's setNonRealtime stops at FeaturesData), so work is
    // always done on the thread, offline too: kept so.
    void setNonRealtime (bool nonRealtime) { realtime = ! nonRealtime; }

private:
    struct RespondHandle
    {
        WorkScheduler& scheduler;
        Realtime realtime;
    };

    LV2_Worker_Status doWork (Realtime rt, uint32_t size, const void* data)
    {
        // The plug-in's work is never done on two threads at once (the worker spec's words).
        const kf::ScopedLock lock (workMutex);
        RespondHandle respondHandle { *this, rt };
        return holder.getWorkerInterface()->work (holder.getHandle(), respond, &respondHandle, size, data);
    }

    static LV2_Worker_Status respond (LV2_Worker_Respond_Handle h, uint32_t size, const void* data)
    {
        auto& r = *static_cast<RespondHandle*> (h);
        if (r.realtime == Realtime::yes)
            return r.scheduler.registered ? r.scheduler.outgoing.push (size, data) : LV2_WORKER_ERR_UNKNOWN;
        return r.scheduler.holder.getWorkerInterface()->work_response (r.scheduler.holder.getHandle(), size, data);
    }

    LV2_Worker_Status scheduleWork (uint32_t size, const void* data)
    {
        if (! realtime)
        {
            if (holder.getHandle() == nullptr || holder.getWorkerInterface() == nullptr) return LV2_WORKER_ERR_UNKNOWN;
            return doWork (Realtime::no, size, data);
        }
        return registered ? incoming.push (size, data) : LV2_WORKER_ERR_UNKNOWN;
    }

    static constexpr int queueSize = 8192;
    std::shared_ptr<SharedWorker> worker = SharedWorker::shared();
    HandleHolder& holder;
    LV2_Worker_Schedule schedule { this, [] (LV2_Worker_Schedule_Handle h, uint32_t size, const void* data)
                                         { return static_cast<WorkScheduler*> (h)->scheduleWork (size, data); } };
    kf::CriticalSection workMutex;
    WorkQueue incoming { queueSize }, outgoing { queueSize };
    std::vector<char> message = std::vector<char> (queueSize), buffer = std::vector<char> (queueSize);
    std::atomic<bool> registered { false };
    bool realtime = true;
};

void SharedWorker::run()
{
    while (! threadShouldExit())
    {
        bool did = false;
        {
            const kf::ScopedLock l (lock);
            for (auto* s : schedulers) did = s->workOne() || did;
        }
        if (! did) kf::Thread::sleep (1);
    }
}

//==============================================================================
struct FeaturesDataListener
{
    virtual ~FeaturesDataListener() = default;
    virtual LV2_Resize_Port_Status resizeCallback (uint32_t index, std::size_t size) = 0;
};

// What a plug-in is offered (JUCE's FeaturesData): its block sizes, the URI map, the worker,
// resizing its ports, the log (a debug build's), and states it may restore on any thread.
class FeaturesData
{
public:
    FeaturesData (HandleHolder& h, FeaturesDataListener& l, int32_t maxBlockSizeIn, int32_t sequenceSizeIn, const UsefulUrids* u)
        : urids (u), listener (l), maxBlockSize (maxBlockSizeIn), sequenceSize (sequenceSizeIn), workScheduler (h)
    {
    }

    int32_t getMaxBlockSize() const noexcept { return maxBlockSize; }
    void setNonRealtime (bool newValue) { realtime = ! newValue; }   // as JUCE's: kept here, read nowhere
    const LV2_Feature* const* getFeatureArray() const noexcept { return features.pointers.data(); }

    static std::vector<std::string> getFeatureUris()
    {
        std::vector<std::string> out;
        for (const auto& f : makeFeatures ({}, {}, {}, {}, {}, {})) out.push_back (f.URI);
        return out;
    }

    void processResponses() { workScheduler.processResponses(); }
    void registerHandle() { workScheduler.registerHandle(); }
    void deregisterHandle() { workScheduler.deregisterHandle(); }

private:
    static std::vector<LV2_Feature> makeFeatures (LV2_URID_Map* map, LV2_URID_Unmap* unmap, LV2_Options_Option* options,
                                                  LV2_Worker_Schedule* schedule, LV2_Resize_Port_Resize* resize,
                                                  [[maybe_unused]] LV2_Log_Log* log)
    {
        return { LV2_Feature { LV2_STATE__loadDefaultState, nullptr },
                 LV2_Feature { LV2_BUF_SIZE__boundedBlockLength, nullptr },
                 LV2_Feature { LV2_URID__map, map },
                 LV2_Feature { LV2_URID__unmap, unmap },
                 LV2_Feature { LV2_OPTIONS__options, options },
                 LV2_Feature { LV2_WORKER__schedule, schedule },
                 LV2_Feature { LV2_STATE__threadSafeRestore, nullptr },
                #if KF_DEBUG
                 LV2_Feature { LV2_LOG__log, log },
                #endif
                 LV2_Feature { LV2_RESIZE_PORT__resize, resize } };
    }

    LV2_Options_Option makeOption (const char* uid, const int32_t* ptr)
    {
        return { LV2_OPTIONS_INSTANCE, 0, urids->symap.map (uid), sizeof (int32_t), urids->symap.map (LV2_ATOM__Int), ptr };
    }

    const UsefulUrids* urids;
    FeaturesDataListener& listener;
    LV2_Resize_Port_Resize resize { this, [] (LV2_Resize_Port_Feature_Data d, uint32_t index, std::size_t size)
                                          { return static_cast<FeaturesData*> (d)->listener.resizeCallback (index, size); } };
    Log log;
    const int32_t minBlockSize = 0, maxBlockSize = 0, sequenceSize = 0;
    std::vector<LV2_Options_Option> options { makeOption (LV2_BUF_SIZE__minBlockLength, &minBlockSize),
                                              makeOption (LV2_BUF_SIZE__maxBlockLength, &maxBlockSize),
                                              makeOption (LV2_BUF_SIZE__sequenceSize, &sequenceSize),
                                              { LV2_OPTIONS_INSTANCE, 0, 0, 0, 0, nullptr } };   // the last nulled out
    WorkScheduler workScheduler;
    LV2_URID_Map map = urids->symap.mapFeature();
    LV2_URID_Unmap unmap = urids->symap.unmapFeature();
    Features features { makeFeatures (&map, &unmap, options.data(), &workScheduler.getWorkerSchedule(), &resize, log.feature()) };
    bool realtime = true;
};

//==============================================================================
// What its window sends the plug-in for its next block: a port, its kind, its bytes. The
// block only tries for it, as JUCE's (never waits).
struct MessageHeader
{
    uint32_t portIndex;
    uint32_t protocol;
};

class UiMessages
{
public:
    UiMessages() { data.reserve (8192); }

    void pushMessage (MessageHeader header, uint32_t size, const void* buffer)
    {
        const kf::SpinLock::ScopedLockType l (lock);
        const FullHeader full { header, size };
        const auto* h = reinterpret_cast<const char*> (&full);
        const auto* b = static_cast<const char*> (buffer);
        data.insert (data.end(), h, h + sizeof full);
        data.insert (data.end(), b, b + size);
    }

    template <typename Callback>
    void readAllAndClear (Callback&& callback)
    {
        const kf::SpinLock::ScopedTryLockType l (lock);
        if (! l.isLocked() || data.empty()) return;
        const auto* end = data.data() + data.size();
        for (const char* p = data.data(); p < end;)
        {
            FullHeader full;
            std::memcpy (&full, p, sizeof full);
            callback (full.header, full.size, p + sizeof full);
            p += sizeof full + full.size;
        }
        data.clear();
    }

private:
    struct FullHeader
    {
        MessageHeader header;
        uint32_t size;
    };
    kf::SpinLock lock;
    std::vector<char> data;
};

// What the plug-in sends its window, given it on the message thread 60 times a second
// (JUCE's ProcessorToUi): its parameters' values and its output control ports' (from the
// message thread), and what it writes in its output atom ports (from the audio thread). Each
// message for one window (its number: JUCE's listener's pointer), given only to that one, in
// the order they were sent.
// Better than JUCE's, where the plug-in hears nothing different: the audio thread never
// waits or asks for memory. JUCE's put the audio thread's messages in a growing list under a
// spin lock (memory asked for, a wait on the message thread's turn); here they go in room
// made when the plug-in's first window opens (the message thread), handed over without a
// lock, and a message that doesn't fit is dropped (JUCE's dropped none, nor waited for room).
// None is kept for no window (JUCE's kept them and dropped them when read). One for each
// plug-in, not shared by all (JUCE's: one plug-in's window busy kept every window waiting).
class ProcessorToUi
{
public:
    static constexpr int capacity = 1 << 17;   // the audio thread's room: 128 KiB

    // Room for the audio thread's messages, made once (the message thread).
    void prepare()
    {
        if (ready.load (std::memory_order_acquire)) return;
        storage.assign ((std::size_t) capacity, 0);
        ready.store (true, std::memory_order_release);
    }

    // From the message thread.
    void push (uint32_t listener, MessageHeader header, uint32_t size, const void* buffer)
    {
        const Entry e { order.fetch_add (1, std::memory_order_relaxed), listener, header, size };
        const auto* h = reinterpret_cast<const char*> (&e);
        const auto* b = static_cast<const char*> (buffer);
        fromMessageThread.insert (fromMessageThread.end(), h, h + sizeof e);
        fromMessageThread.insert (fromMessageThread.end(), b, b + size);
    }

    // From the audio thread: never waits, never asks for memory.
    void pushFromAudioThread (uint32_t listener, MessageHeader header, uint32_t size, const void* buffer) noexcept
    {
        if (! ready.load (std::memory_order_acquire)) return;
        const auto total = (int) (sizeof (Entry) + size);
        if (size > (uint32_t) capacity || fifo.getFreeSpace() < total) return;
        const Entry e { order.fetch_add (1, std::memory_order_relaxed), listener, header, size };
        int start1 = 0, size1 = 0, start2 = 0, size2 = 0;
        fifo.prepareToWrite (total, start1, size1, start2, size2);
        if (size1 + size2 < total) return;
        int written = 0;
        const auto copy = [&] (const char* from, int n)
        {
            for (int done = 0; done < n;)
            {
                const bool first = written < size1;
                const int at = first ? start1 + written : start2 + (written - size1);
                const int room = first ? size1 - written : size2 - (written - size1);
                const int chunk = std::min (room, n - done);
                std::memcpy (storage.data() + at, from + done, (std::size_t) chunk);
                done += chunk;
                written += chunk;
            }
        };
        copy (reinterpret_cast<const char*> (&e), (int) sizeof e);
        copy (static_cast<const char*> (buffer), (int) size);
        fifo.finishedWrite (total);
    }

    // Every message sent, in the order sent, then forgotten (the message thread): fn (listener, header, size, data).
    template <typename Fn>
    void readAllAndClear (Fn&& fn)
    {
        fromAudioThread.clear();
        if (ready.load (std::memory_order_acquire))
        {
            for (int left = fifo.getNumReady(); left >= (int) sizeof (Entry);)
            {
                Entry e;
                read (&e, (int) sizeof e);
                const auto at = fromAudioThread.size();
                fromAudioThread.resize (at + sizeof e + e.size);
                std::memcpy (fromAudioThread.data() + at, &e, sizeof e);
                read (fromAudioThread.data() + at + sizeof e, (int) e.size);
                left -= (int) (sizeof e + e.size);
            }
        }
        std::vector<char> fromHere;
        fromHere.swap (fromMessageThread);   // what's sent while they're given waits for the next time
        const char* a = fromAudioThread.data();
        const char* aEnd = a + fromAudioThread.size();
        const char* m = fromHere.data();
        const char* mEnd = m + fromHere.size();
        while (a < aEnd || m < mEnd)
        {
            Entry ea {}, em {};
            if (a < aEnd) std::memcpy (&ea, a, sizeof ea);
            if (m < mEnd) std::memcpy (&em, m, sizeof em);
            const bool fromAudio = a < aEnd && (m >= mEnd || ea.order < em.order);
            const char*& p = fromAudio ? a : m;
            const Entry& e = fromAudio ? ea : em;
            fn (e.listener, e.header, e.size, p + sizeof e);
            p += sizeof e + e.size;
        }
    }

private:
    struct Entry
    {
        uint64_t order;
        uint32_t listener;
        MessageHeader header;
        uint32_t size;
    };

    void read (void* to, int n)
    {
        int start1 = 0, size1 = 0, start2 = 0, size2 = 0;
        fifo.prepareToRead (n, start1, size1, start2, size2);
        auto* out = static_cast<char*> (to);
        if (size1 > 0) std::memcpy (out, storage.data() + start1, (std::size_t) size1);
        if (size2 > 0) std::memcpy (out + size1, storage.data() + start2, (std::size_t) size2);
        fifo.finishedRead (size1 + size2);
    }

    std::atomic<uint64_t> order { 0 };
    std::atomic<bool> ready { false };
    std::vector<char> storage;
    kf::AbstractFifo fifo { capacity };
    std::vector<char> fromMessageThread, fromAudioThread;
};

//==============================================================================
// A port's choices, as JUCE's StoredScalePoint: kept in order of value, one for each value.
struct ScalePoint
{
    kf::String label;
    float value;
};

struct ParameterInfo
{
    std::vector<ScalePoint> scalePoints;   // in order of value
    kf::String identifier;                     // "sym:" and a port's symbol, or "des:" and a property's URI
    float defaultValue = 0.0f, min = 0.0f, max = 1.0f;
    bool isToggle = false, isInteger = false, isEnum = false;

    static void insert (std::vector<ScalePoint>& points, ScalePoint p)
    {
        const auto it = std::lower_bound (points.begin(), points.end(), p.value, [] (const ScalePoint& a, float b) { return a.value < b; });
        if (it == points.end() || p.value < it->value) points.insert (it, std::move (p));
    }
};

enum class Direction { input, output, unknown };
enum class Kind { control, audio, cv, atom, unknown };

struct PortHeader
{
    kf::String name;
    std::string symbol;
    uint32_t index;
    Direction direction;
};

struct ControlPort
{
    ControlPort (const PortHeader& h, const ParameterInfo& i) : header (h), info (i) {}
    PortHeader header;
    ParameterInfo info;
    float currentValue = info.defaultValue;
};

struct CvPort { PortHeader header; };
struct AudioPort { PortHeader header; };

// Room aligned to 8 bytes, as JUCE's SingleSizeAlignedStorage (its size the same sum).
class AlignedStorage
{
public:
    AlignedStorage() = default;
    explicit AlignedStorage (std::size_t bytes) : storage (new char[bytes + 8]), aligned (storage.get()), space (bytes + 8)
    {
        aligned = std::align (8, bytes, aligned, space);
    }
    void* data() const { return aligned; }
    std::size_t size() const { return space; }

private:
    std::unique_ptr<char[]> storage;
    void* aligned = nullptr;
    std::size_t space = 0;
};

AlignedStorage grow (AlignedStorage storage, std::size_t size)
{
    if (size <= storage.size()) return storage;
    AlignedStorage bigger { std::max (size, (storage.size() * 3) / 2) };
    std::memcpy (bigger.data(), storage.data(), storage.size());
    return bigger;
}

// An atom port: its own room (8 bytes aligned, as atoms must be), and a forge to write in it.
class AtomPort
{
public:
    AtomPort (PortHeader h, std::size_t bytes, SymbolMap& map, bool supportsTime)
        : header (std::move (h)), contents (bytes), forge (map.mapFeature()), time (supportsTime) {}

    PortHeader header;

    void replaceWithChunk()
    {
        forge.setBuffer (data(), size());
        forge.writeChunk ((uint32_t) (size() - sizeof (LV2_Atom)));
    }
    void replaceBufferWithAtom (const LV2_Atom* atom)
    {
        const auto total = atom->size + sizeof (LV2_Atom);
        if (total <= size()) std::memcpy (data(), atom, total);
        else replaceWithChunk();
    }
    void beginSequence()
    {
        forge.setBuffer (data(), size());
        lv2_atom_forge_sequence_head (forge.get(), &frame, 0);
    }
    void endSequence() { lv2_atom_forge_pop (forge.get(), &frame); }
    void addAtomToSequence (int64_t timestamp, const LV2_Atom* atom)
    {
        addEventToSequence (timestamp, atom->type, atom->size, reinterpret_cast<const char*> (atom) + sizeof (LV2_Atom));
    }
    void addEventToSequence (int64_t timestamp, uint32_t type, uint32_t size, const void* content)
    {
        lv2_atom_forge_frame_time (forge.get(), timestamp);
        lv2_atom_forge_atom (forge.get(), size, type);
        lv2_atom_forge_write (forge.get(), content, size);
    }
    void ensureSizeInBytes (std::size_t size) { contents = grow (std::move (contents), size); }

    char* data() noexcept { return static_cast<char*> (contents.data()); }
    const char* data() const noexcept { return static_cast<const char*> (contents.data()); }
    std::size_t size() const noexcept { return contents.size(); }
    AtomForge& getForge() { return forge; }
    const AtomForge& getForge() const { return forge; }
    bool getSupportsTime() const { return time; }

private:
    AlignedStorage contents;
    AtomForge forge;
    LV2_Atom_Forge_Frame frame {};
    bool time = false;
};

Direction directionOf (LilvWorld* w, const LilvPlugin* plugin, const LilvPort* port)
{
    if (lilv_port_is_a (plugin, port, uri (w, LV2_CORE__InputPort).get())) return Direction::input;
    if (lilv_port_is_a (plugin, port, uri (w, LV2_CORE__OutputPort).get())) return Direction::output;
    return Direction::unknown;
}

Kind kindOf (LilvWorld* w, const LilvPlugin* plugin, const LilvPort* port)
{
    if (lilv_port_is_a (plugin, port, uri (w, LV2_CORE__ControlPort).get())) return Kind::control;
    if (lilv_port_is_a (plugin, port, uri (w, LV2_CORE__AudioPort).get())) return Kind::audio;
    if (lilv_port_is_a (plugin, port, uri (w, LV2_CORE__CVPort).get())) return Kind::cv;
    if (lilv_port_is_a (plugin, port, uri (w, LV2_ATOM__AtomPort).get())) return Kind::atom;
    return Kind::unknown;
}

ParameterInfo infoForPort (LilvWorld* w, const LilvPlugin* plugin, const LilvPort* port)
{
    ParameterInfo info;
    LilvNode* def = nullptr;
    LilvNode* min = nullptr;
    LilvNode* max = nullptr;
    lilv_port_get_range (plugin, port, &def, &min, &max);
    const Node defOwner (def), minOwner (min), maxOwner (max);
    if (LilvScalePoints* points = lilv_port_get_scale_points (plugin, port))
    {
        LILV_FOREACH (scale_points, i, points)
        {
            const auto* p = lilv_scale_points_get (points, i);
            const auto* value = lilv_scale_point_get_value (p);
            if (lilv_node_is_float (value) || lilv_node_is_int (value))
                ParameterInfo::insert (info.scalePoints, { kf::String (stringOf (lilv_scale_point_get_label (p))), lilv_node_as_float (value) });
        }
        lilv_scale_points_free (points);
    }
    info.identifier = "sym:" + kf::String (stringOf (lilv_port_get_symbol (plugin, port)));
    info.defaultValue = floatOf (def, 0.0f);
    info.min = floatOf (min, 0.0f);
    info.max = floatOf (max, 1.0f);
    info.isToggle = lilv_port_has_property (plugin, port, uri (w, LV2_CORE__toggled).get());
    info.isInteger = lilv_port_has_property (plugin, port, uri (w, LV2_CORE__integer).get());
    info.isEnum = lilv_port_has_property (plugin, port, uri (w, LV2_CORE__enumeration).get());
    return info;
}

// Every port, by kind (JUCE's Ports): none of a kind it doesn't know, or it isn't opened.
struct Ports
{
    static constexpr int sequenceSize = 8192;

    std::vector<ControlPort> controlPorts;
    std::vector<CvPort> cvPorts;
    std::vector<AudioPort> audioPorts;
    std::vector<AtomPort> atomPorts;

    static std::optional<Ports> getPorts (LilvWorld* w, const LilvPlugin* plugin, SymbolMap& symap)
    {
        Ports value;
        bool successful = true;
        const auto timeNode = uri (w, LV2_TIME__Position);
        for (uint32_t i = 0, n = lilv_plugin_get_num_ports (plugin); i != n; ++i)
        {
            const auto* port = lilv_plugin_get_port_by_index (plugin, i);
            LilvNode* name = lilv_port_get_name (plugin, port);
            const PortHeader header { kf::String (stringOf (name)), stringOf (lilv_port_get_symbol (plugin, port)), i, directionOf (w, plugin, port) };
            lilv_node_free (name);
            switch (kindOf (w, plugin, port))
            {
                case Kind::control: value.controlPorts.emplace_back (header, infoForPort (w, plugin, port)); break;
                case Kind::cv: value.cvPorts.push_back ({ header }); break;
                case Kind::audio: value.audioPorts.push_back ({ header }); break;
                case Kind::atom:
                    value.atomPorts.emplace_back (header, (std::size_t) sequenceSize, symap, lilv_port_supports_event (plugin, port, timeNode.get()));
                    break;
                case Kind::unknown: successful = false; break;
            }
        }
        const auto minimumSize = uri (w, LV2_RESIZE_PORT__minimumSize);
        for (auto& atomPort : value.atomPorts)
        {
            const Node minSize (lilv_port_get (plugin, lilv_plugin_get_port_by_index (plugin, atomPort.header.index), minimumSize.get()));
            if (minSize != nullptr) atomPort.ensureSizeInBytes ((std::size_t) lilv_node_as_int (minSize.get()));
        }
        if (! successful) return std::nullopt;
        return value;
    }
};

//==============================================================================
// The plug-in made (lilv's instance), with what it's given: its URI map, its ports, its
// features (JUCE's InstanceWithSupports).
class InstanceWithSupports final : private FeaturesDataListener, private HandleHolder
{
public:
    InstanceWithSupports (LilvWorld* w, const LilvPlugin* plugin, std::unique_ptr<SymbolMap>&& symapIn, Ports portsIn, int32_t initialBufferSize, double sampleRate)
        : symap (std::move (symapIn)), ports (std::move (portsIn)),
          features (*this, *this, initialBufferSize, Ports::sequenceSize, &urids),
          instance (lilv_plugin_instantiate (plugin, sampleRate, features.getFeatureArray()))
    {
        // Its worker, if it says it has one (a copy of what it gives, as JUCE's).
        if (instance != nullptr && lilv_plugin_has_extension_data (plugin, uri (w, LV2_WORKER__interface).get()))
            if (const auto* w = static_cast<const LV2_Worker_Interface*> (lilv_instance_get_extension_data (instance, LV2_WORKER__interface)))
            {
                workerInterface = *w;
                hasWorker = true;
            }
        if (instance == nullptr) return;
        handle = lilv_instance_get_handle (instance);
        for (auto& port : ports.controlPorts) lilv_instance_connect_port (instance, port.header.index, &port.currentValue);
        for (auto& port : ports.atomPorts) lilv_instance_connect_port (instance, port.header.index, port.data());
        for (auto& port : ports.cvPorts) lilv_instance_connect_port (instance, port.header.index, nullptr);
        for (auto& port : ports.audioPorts) lilv_instance_connect_port (instance, port.header.index, nullptr);
        features.registerHandle();
    }

    ~InstanceWithSupports() override
    {
        if (instance != nullptr) features.deregisterHandle();
        if (instance != nullptr) lilv_instance_free (instance);
    }

    std::unique_ptr<SymbolMap> symap;
    const UsefulUrids urids { *symap };
    Ports ports;
    FeaturesData features;
    LilvInstance* instance = nullptr;
    UiMessages uiToProcessor;

private:
    LV2_Handle handle = nullptr;
    LV2_Worker_Interface workerInterface {};
    bool hasWorker = false;

    LV2_Handle getHandle() const override { return handle; }
    const LV2_Worker_Interface* getWorkerInterface() const override { return hasWorker ? &workerInterface : nullptr; }

    // The plug-in asks for more room in one of its atom ports. As JUCE's: the number it gives
    // read as a place among the atom ports (not the port's own number), outputs only.
    LV2_Resize_Port_Status resizeCallback (uint32_t index, std::size_t size) override
    {
        if (ports.atomPorts.size() <= index) return LV2_RESIZE_PORT_ERR_UNKNOWN;
        auto& port = ports.atomPorts[index];
        if (port.header.direction != Direction::output) return LV2_RESIZE_PORT_ERR_UNKNOWN;
        port.ensureSizeInBytes (size);
        lilv_instance_connect_port (instance, port.header.index, port.data());
        return LV2_RESIZE_PORT_SUCCESS;
    }

    InstanceWithSupports (const InstanceWithSupports&) = delete;
    InstanceWithSupports& operator= (const InstanceWithSupports&) = delete;
};

//==============================================================================
// Its state, as lilv keeps one: saved from the plug-in and its control ports, given back to them.
struct StatefulPortUrids
{
    explicit StatefulPortUrids (SymbolMap& map)
        : Float (map.map (LV2_ATOM__Float)), Double (map.map (LV2_ATOM__Double)), Int (map.map (LV2_ATOM__Int)), Long (map.map (LV2_ATOM__Long)) {}
    const LV2_URID Float, Double, Int, Long;
};

class PortMap
{
public:
    explicit PortMap (Ports& ports)
    {
        for (auto& port : ports.controlPorts) symbolToControlPort.emplace (port.header.symbol, &port);
    }

    struct PortState { const void* data; uint32_t size; uint32_t kind; };

    PortState getState (const std::string& symbol, const StatefulPortUrids& urids) const
    {
        if (auto* port = find (symbol)) return { &port->currentValue, sizeof (float), urids.Float };
        return { nullptr, 0, 0 };
    }

    void restoreState (const std::string& symbol, const StatefulPortUrids& urids, PortState ps) const
    {
        auto* port = find (symbol);
        if (port == nullptr) return;   // not a control port: not given back, as JUCE's
        if (ps.kind == urids.Float) port->currentValue = valueFrom<float> (ps);
        else if (ps.kind == urids.Double) port->currentValue = valueFrom<double> (ps);
        else if (ps.kind == urids.Int) port->currentValue = valueFrom<int32_t> (ps);
        else if (ps.kind == urids.Long) port->currentValue = valueFrom<int64_t> (ps);
        else port->currentValue = 0.0f;
    }

private:
    template <typename Value>
    static float valueFrom (PortState ps)
    {
        Value v {};
        std::memcpy (&v, ps.data, std::min ((std::size_t) ps.size, sizeof (Value)));
        return (float) v;
    }
    ControlPort* find (const std::string& symbol) const
    {
        const auto it = symbolToControlPort.find (symbol);
        return it != symbolToControlPort.end() ? it->second : nullptr;
    }
    std::map<std::string, ControlPort*> symbolToControlPort;
};

class PluginState
{
public:
    PluginState() = default;
    explicit PluginState (LilvState* s) : state (s) {}

    const LilvState* get() const noexcept { return state.get(); }

    void restore (InstanceWithSupports& instance, PortMap& portMap) const
    {
        if (state != nullptr) SaveRestoreHandle { instance, portMap }.restore (state.get());
    }

    std::string toString (LilvWorld* w, LV2_URID_Map* map, LV2_URID_Unmap* unmap, const char* u) const
    {
        char* text = lilv_state_to_string (w, map, unmap, state.get(), u, nullptr);
        std::string out = text != nullptr ? text : "";
        lilv_free (text);
        // serd 0.30 (the copy JUCE carried) ended the text with a blank line, serd 0.32
        // without: put it back, so a song saved now is the same file as before (21 December).
        if (! out.empty() && out.back() == '\n' && (out.size() < 2 || out[out.size() - 2] != '\n'))
            out += '\n';
        return out;
    }

    kf::String getLabel() const
    {
        const char* l = state != nullptr ? lilv_state_get_label (state.get()) : nullptr;
        return l != nullptr ? kf::String (l) : kf::String();
    }

    class SaveRestoreHandle
    {
    public:
        SaveRestoreHandle (InstanceWithSupports& i, PortMap& portMap)
            : instance (i.instance), features (i.features.getFeatureArray()), urids (*i.symap), map (portMap) {}

        PluginState save (const LilvPlugin* plugin, LV2_URID_Map* mapFeature)
        {
            return PluginState { lilv_state_new_from_instance (plugin, instance, mapFeature, nullptr, nullptr, nullptr, nullptr,
                                                               getPortValue, this, LV2_STATE_IS_POD | LV2_STATE_IS_PORTABLE, features) };
        }
        void restore (const LilvState* s) { lilv_state_restore (s, instance, setPortValue, this, 0, features); }

    private:
        static const void* getPortValue (const char* symbol, void* userData, uint32_t* size, uint32_t* type)
        {
            auto& h = *static_cast<SaveRestoreHandle*> (userData);
            const auto st = h.map.getState (symbol, h.urids);
            *size = st.size;
            *type = st.kind;
            return st.data;
        }
        static void setPortValue (const char* symbol, void* userData, const void* value, uint32_t size, uint32_t type)
        {
            const auto& h = *static_cast<const SaveRestoreHandle*> (userData);
            h.map.restoreState (symbol, h.urids, { value, size, type });
        }

        LilvInstance* instance = nullptr;
        const LV2_Feature* const* features = nullptr;
        const StatefulPortUrids urids;
        PortMap& map;
    };

private:
    std::unique_ptr<LilvState, FreeState> state;
};

//==============================================================================
// Its parameters' values, each with two "changed" flags: one for the plug-in, one for a
// window (JUCE's ParameterValuesAndFlags and FlagCache, one bit an item).
class FlagCache
{
public:
    explicit FlagCache (std::size_t items) : flags ((items + 31) / 32) { for (auto& f : flags) f = 0; }
    void set (std::size_t index, uint32_t bits) { flags[index / 32].fetch_or ((bits & 1u) << (index % 32), std::memory_order_acq_rel); }
    template <typename Callback>
    void ifSet (Callback&& callback)
    {
        for (std::size_t w = 0; w < flags.size(); ++w)
        {
            const auto prev = flags[w].exchange (0, std::memory_order_acq_rel);
            for (std::size_t b = 0; b < 32; ++b)
                if (((prev >> b) & 1u) != 0) callback (w * 32 + b);
        }
    }
    void clear() { for (auto& f : flags) f = 0; }

private:
    std::vector<std::atomic<uint32_t>> flags;
};

enum class Update { no, yes };

class ParameterValuesAndFlags
{
public:
    explicit ParameterValuesAndFlags (std::size_t n) : values (n), needsUiUpdate (n), needsProcessorUpdate (n)
    {
        for (auto& v : values) v = 0.0f;
    }
    std::size_t size() const noexcept { return values.size(); }
    void set (std::size_t index, float value, Update update)
    {
        values[index].store (value, std::memory_order_relaxed);
        needsUiUpdate.set (index, update == Update::yes ? 1 : 0);
        needsProcessorUpdate.set (index, update == Update::yes ? 1 : 0);
    }
    float get (std::size_t index) const noexcept { return values[index].load (std::memory_order_relaxed); }
    template <typename Callback>
    void ifProcessorValuesChanged (Callback&& callback)
    {
        needsProcessorUpdate.ifSet ([&] (std::size_t i) { callback (i, values[i].load (std::memory_order_relaxed)); });
    }
    template <typename Callback>
    void ifUiValuesChanged (Callback&& callback)
    {
        needsUiUpdate.ifSet ([&] (std::size_t i) { callback (i, values[i].load (std::memory_order_relaxed)); });
    }
    void clearUiFlags() { needsUiUpdate.clear(); }

private:
    std::vector<std::atomic<float>> values;
    FlagCache needsUiUpdate, needsProcessorUpdate;
};

// A control port or a patch property as a parameter, with JUCE's LV2Parameter's answers.
class Lv2Parameter : public kf::plugins::PluginParameter
{
public:
    Lv2Parameter (const kf::String& nameIn, const ParameterInfo& infoIn, ParameterValuesAndFlags& floatCache)
        : PluginParameter (infoIn.identifier, 0, nameIn), cache (floatCache), info (infoIn), range (info.min, info.max),
          wholeName (nameIn), normalisedDefault (range.convertTo0to1 (infoIn.defaultValue))
    {
        for (std::size_t i = 1; i < info.scalePoints.size(); ++i)
            midPoints.push_back ((info.scalePoints[i - 1].value + info.scalePoints[i].value) * 0.5f);
    }

    float getValue() const override { return range.convertTo0to1 (getDenormalisedValue()); }
    void setValue (float f) override { cache.set ((std::size_t) getParameterIndex(), range.convertFrom0to1 (f), Update::yes); }

    // From a window's message (the audio thread): told to Kalibre on the message thread.
    void setDenormalisedValue (float denormalised)
    {
        cache.set ((std::size_t) getParameterIndex(), denormalised, Update::yes);
        changed = true;
    }
    // From the plug-in or its state: told to Kalibre now (the message thread) or soon (the audio thread).
    void setDenormalisedValueWithoutTriggeringUpdate (float denormalised, bool tellNow)
    {
        cache.set ((std::size_t) getParameterIndex(), denormalised, Update::no);
        if (tellNow) sendValueChangedMessageToListeners (range.convertTo0to1 (denormalised));
        else changed = true;
    }
    // What the audio thread changed, told (the message thread). As JUCE's tells it: the
    // value's 0..1 in its own range (a bypass's too, not turned over).
    void tellIfChanged()
    {
        if (changed.exchange (false)) sendValueChangedMessageToListeners (range.convertTo0to1 (getDenormalisedValue()));
    }

    float getDenormalisedValue() const noexcept { return cache.get ((std::size_t) getParameterIndex()); }
    float getDefaultValue() const override { return normalisedDefault; }
    float getDenormalisedDefaultValue() const { return info.defaultValue; }

    float getValueForText (const kf::String& text) const override
    {
        if (! info.isEnum) return range.convertTo0to1 (text.getFloatValue());
        for (const auto& p : info.scalePoints)
            if (p.label == text) return range.convertTo0to1 (p.value);
        return normalisedDefault;
    }

    int getNumSteps() const override
    {
        if (info.isToggle) return 2;
        if (info.isEnum) return (int) info.scalePoints.size();
        if (info.isInteger) return (int) (range.end - range.start) + 1;
        return Parameter::defaultNumSteps();
    }
    bool isDiscrete() const override { return info.isEnum || info.isInteger || info.isToggle; }
    bool isBoolean() const override { return info.isToggle; }

    std::vector<kf::String> getAllValueStrings() const override
    {
        if (! info.isEnum) return {};
        return Parameter::getAllValueStrings();
    }

    kf::String getText (float normalisedValue, int) const override
    {
        const auto denormalised = range.convertFrom0to1 (normalisedValue);
        if (info.isEnum && ! info.scalePoints.empty())
        {
            // The nearest choice: found between the midpoints of their values (JUCE's words).
            const auto index = std::distance (midPoints.begin(), std::lower_bound (midPoints.begin(), midPoints.end(), denormalised));
            return info.scalePoints[(std::size_t) index].label;
        }
        if (info.isToggle) return denormalised > 0.0f ? "On" : "Off";
        if (info.isInteger) return kf::String ((int) denormalised);
        return kf::String (denormalised);
    }

    kf::String getName (int maxLength) const override { return wholeName.substring (0, maxLength); }

protected:
    ParameterValuesAndFlags& cache;
    const ParameterInfo info;
    std::vector<float> midPoints;
    const kf::audio::Range<float> range;
    const kf::String wholeName;
    const float normalisedDefault;
    std::atomic<bool> changed { false };
};

// The lv2:enabled port as a bypass: on when it's off (JUCE's BypassParameter).
struct BypassParameter final : public Lv2Parameter
{
    BypassParameter (const ParameterInfo& info, ParameterValuesAndFlags& cache) : Lv2Parameter ("Bypass", info, cache) {}
    float getValue() const override { return Lv2Parameter::getValue() > 0.0f ? 0.0f : 1.0f; }
    void setValue (float v) override { Lv2Parameter::setValue (v > 0.0f ? 0.0f : 1.0f); }
    float getDefaultValue() const override { return 0.0f; }
    bool isDiscrete() const override { return true; }
    bool isBoolean() const override { return true; }
    int getNumSteps() const override { return 2; }
    std::vector<kf::String> getAllValueStrings() const override { return { "Off", "On" }; }
};

//==============================================================================
// Where a parameter's value goes to the plug-in: its control port, or a patch:Set in its
// control atom port (JUCE's ParameterWriter).
using FloatWriter = void (*) (LV2_Atom_Forge*, float);

struct ParameterWriterUrids
{
    LV2_URID mLV2_PATCH__Set, mLV2_PATCH__property, mLV2_PATCH__value, mLV2_ATOM__eventTransfer;
};

struct ParameterWriter
{
    ControlPort* port = nullptr;         // a port's
    FloatWriter write = nullptr;         // a property's
    LV2_URID urid = 0;
    uint32_t controlPortIndex = 0;

    void writeToProcessor (const ParameterWriterUrids& urids, LV2_Atom_Forge* forge, float value) const
    {
        if (port != nullptr) { port->currentValue = value; return; }
        if (forge == nullptr) return;
        lv2_atom_forge_frame_time (forge, 0);
        writeSetToForge (urids, forge, value);
    }
    // Its value as its window is told it: a port's float, or a property's patch:Set (with no
    // time) for the control atom port; the header, and how many bytes (JUCE's writeToUi).
    std::pair<MessageHeader, uint32_t> writeToUi (const ParameterWriterUrids& urids, LV2_Atom_Forge& forge, float value) const
    {
        if (port != nullptr)
        {
            lv2_atom_forge_raw (&forge, &value, sizeof (value));
            return { { port->header.index, 0 }, (uint32_t) sizeof (value) };
        }
        writeSetToForge (urids, &forge, value);
        const auto* atom = reinterpret_cast<const LV2_Atom*> (forge.buf);
        const auto written = forge.buf != nullptr && forge.size >= sizeof (LV2_Atom) ? (uint32_t) (atom->size + sizeof (LV2_Atom)) : 0u;
        return { { controlPortIndex, urids.mLV2_ATOM__eventTransfer }, written };
    }
    void writeSetToForge (const ParameterWriterUrids& urids, LV2_Atom_Forge* forge, float value) const
    {
        ObjectFrame object { forge, 0, urids.mLV2_PATCH__Set };
        lv2_atom_forge_key (forge, urids.mLV2_PATCH__property);
        lv2_atom_forge_urid (forge, urid);
        lv2_atom_forge_key (forge, urids.mLV2_PATCH__value);
        write (forge, value);
    }
    const LV2_URID* getUrid() const { return port == nullptr ? &urid : nullptr; }
    const uint32_t* getPortIndex() const { return port != nullptr ? &port->header.index : nullptr; }
};

void writeFloatToForge (LV2_Atom_Forge* f, float v) { lv2_atom_forge_float (f, v); }
void writeDoubleToForge (LV2_Atom_Forge* f, float v) { lv2_atom_forge_double (f, (double) v); }
void writeIntToForge (LV2_Atom_Forge* f, float v) { lv2_atom_forge_int (f, (int32_t) v); }
void writeLongToForge (LV2_Atom_Forge* f, float v) { lv2_atom_forge_long (f, (int64_t) v); }
void writeBoolToForge (LV2_Atom_Forge* f, float v) { lv2_atom_forge_bool (f, v > 0.5f); }

struct ParameterData
{
    ParameterInfo info;
    ParameterWriter writer;
    std::string group;
    kf::String name;
};

// Its port groups, each a group of parameters, nested as they say (JUCE's IntermediateParameterTree).
class IntermediateParameterTree
{
public:
    explicit IntermediateParameterTree (LilvWorld* worldIn) : w (worldIn)
    {
        const auto symbolNode = uri (w, LV2_CORE__symbol), nameNode = uri (w, LV2_CORE__name);
        for (const auto& group : getGroups (w))
        {
            const Node symbol (lilv_world_get (w, group.get(), symbolNode.get(), nullptr));
            const Node name (lilv_world_get (w, group.get(), nameNode.get(), nullptr));
            auto g = std::make_unique<kf::plugins::ParameterGroup>();
            g->id = stringOf (symbol.get());
            g->name = stringOf (name.get());
            g->separator = "|";
            owning.emplace (uriOf (group.get()), std::move (g));
        }
    }

    void addParameter (const std::string& group, std::unique_ptr<Lv2Parameter> param)
    {
        if (param == nullptr) return;
        const auto it = owning.find (group);
        (it != owning.end() ? *it->second : topLevel).add (std::move (param));
    }

    static kf::plugins::ParameterGroup getTree (IntermediateParameterTree tree)
    {
        auto* w = tree.w;
        std::map<std::string, kf::plugins::ParameterGroup*> nonowning;
        for (const auto& pair : tree.owning) nonowning.emplace (pair.first, pair.second.get());
        const auto subgroupNode = uri (w, LV2_PORT_GROUPS__subGroupOf);
        for (const auto& group : getGroups (w))
        {
            const auto inner = tree.owning.find (uriOf (group.get()));
            if (inner == tree.owning.end() || inner->second == nullptr) continue;
            const Node outerNode (lilv_world_get (w, group.get(), subgroupNode.get(), nullptr));
            const auto outer = nonowning.find (uriOf (outerNode.get()));
            if (outer != nonowning.end() && containsParameters (outer->second)) addChild (*outer->second, std::move (inner->second));
        }
        for (auto& sub : tree.owning)
            if (containsParameters (sub.second.get())) addChild (tree.topLevel, std::move (sub.second));
        return std::move (tree.topLevel);
    }

private:
    static std::vector<Node> getGroups (LilvWorld* w)
    {
        std::vector<Node> names;
        const auto type = uri (w, LILV_NS_RDF "type");
        for (const auto* u : { LV2_PORT_GROUPS__Group, LV2_PORT_GROUPS__InputGroup, LV2_PORT_GROUPS__OutputGroup })
        {
            const Nodes found (lilv_world_find_nodes (w, nullptr, type.get(), uri (w, u).get()));
            forEach (found.get(), [&] (const LilvNode* g) { names.emplace_back (lilv_node_duplicate (g)); });
        }
        return names;
    }
    static void addChild (kf::plugins::ParameterGroup& to, std::unique_ptr<kf::plugins::ParameterGroup> g)
    {
        kf::plugins::ParameterGroup::Node n;
        n.group = std::move (g);
        to.children.push_back (std::move (n));
    }
    static bool containsParameters (const kf::plugins::ParameterGroup* g)
    {
        if (g == nullptr) return false;
        for (const auto& n : g->children)
        {
            if (n.parameter != nullptr) return true;
            if (n.group != nullptr && containsParameters (n.group.get())) return true;
        }
        return false;
    }

    LilvWorld* w = nullptr;
    kf::plugins::ParameterGroup topLevel;
    std::map<std::string, std::unique_ptr<kf::plugins::ParameterGroup>> owning;
};

// Its control ports by their port numbers, and its output ones (JUCE's ControlPortAccelerationStructure).
class ControlPortIndex
{
public:
    void build (std::vector<ControlPort>& ports)
    {
        for (auto& port : ports)
        {
            indexed.resize (std::max ((std::size_t) port.header.index + 1, indexed.size()), nullptr);
            indexed[port.header.index] = &port;
            if (port.header.direction == Direction::output) outputPorts.push_back (&port);
        }
    }
    ControlPort* byIndex (uint32_t index) const { return index < indexed.size() ? indexed[index] : nullptr; }

    // Each output control port's value, for a window (none open: nothing). As JUCE's: every
    // one, each time, changed or not.
    void writeOutputPorts (uint32_t target, ProcessorToUi& uiMessages) const
    {
        if (target == 0) return;
        for (const auto* port : outputPorts)
            uiMessages.push (target, { port->header.index, 0 }, (uint32_t) sizeof (float), &port->currentValue);
    }

private:
    std::vector<ControlPort*> indexed;
    std::vector<const ControlPort*> outputPorts;
};

// Its parameters made, given to the plug-in in their groups, and their values kept (JUCE's ParameterValueCache).
class ParameterValueCache
{
public:
    ParameterValueCache (LilvWorld* w, kf::plugins::Plugin& processor, LV2_URID_Map mapFeature, const std::vector<ParameterData>& data, ControlPort* enabledPort)
        : uiForge (mapFeature), cache (data.size())
    {
        std::map<kf::audio::Parameter*, ParameterWriter> writerForParameter;
        IntermediateParameterTree tree (w);
        const auto* enabledPortIndex = enabledPort != nullptr ? &enabledPort->header.index : nullptr;
        for (const auto& item : data)
        {
            // The bypass is the plug-in's "enabled" turned over (JUCE's words).
            std::unique_ptr<Lv2Parameter> param;
            if (enabledPortIndex != nullptr && item.writer.getPortIndex() != nullptr && *item.writer.getPortIndex() == *enabledPortIndex)
                param = std::make_unique<BypassParameter> (item.info, cache);
            else
                param = std::make_unique<Lv2Parameter> (item.name, item.info, cache);
            if (auto* u = item.writer.getUrid()) urids.emplace (*u, param.get());
            if (auto* index = item.writer.getPortIndex()) portIndices.emplace (*index, param.get());
            writerForParameter.emplace (param.get(), item.writer);
            tree.addParameter (item.group, std::move (param));
        }
        processor.setParameterTree (IntermediateParameterTree::getTree (std::move (tree)));
        for (auto* param : processor.getParameters())
        {
            writers.push_back (writerForParameter.at (param));   // each writer at its parameter's place
            all.push_back (static_cast<Lv2Parameter*> (param));
        }
        for (auto& item : urids) item.second->setDenormalisedValueWithoutTriggeringUpdate (item.second->getDenormalisedDefaultValue(), true);
        for (auto& item : portIndices) item.second->setDenormalisedValueWithoutTriggeringUpdate (item.second->getDenormalisedDefaultValue(), true);
    }

    void postChangedParametersToProcessor (const ParameterWriterUrids& helperUrids, LV2_Atom_Forge* forge)
    {
        cache.ifProcessorValuesChanged ([&] (std::size_t index, float value) { writers[index].writeToProcessor (helperUrids, forge, value); });
    }

    Lv2Parameter* getParamByUrid (LV2_URID urid) const
    {
        const auto it = urids.find (urid);
        return it != urids.end() ? it->second : nullptr;
    }
    Lv2Parameter* getParamByPortIndex (uint32_t portIndex) const
    {
        const auto it = portIndices.find (portIndex);
        return it != portIndices.end() ? it->second : nullptr;
    }

    // The control ports' values, as their parameters' (after a state was given back: the message thread).
    void updateFromControlPorts (const ControlPortIndex& ports) const
    {
        for (const auto& pair : portIndices)
            if (auto* port = ports.byIndex (pair.first))
                if (auto* param = pair.second) param->setDenormalisedValueWithoutTriggeringUpdate (port->currentValue, true);
    }

    // What the audio thread changed, told (the message thread).
    void tellChanged() const { for (auto* p : all) p->tellIfChanged(); }

    // The values changed since a window was last told, told it (none open: nothing, and
    // they're kept for when one is, as JUCE's).
    void postChangedParametersToUi (uint32_t target, const ParameterWriterUrids& helperUrids, ProcessorToUi& uiMessages)
    {
        if (target == 0) return;
        cache.ifUiValuesChanged ([&] (std::size_t index, float value) { writeParameterToUi (target, writers[index], value, helperUrids, uiMessages); });
    }
    // Every value, told a window.
    void postAllParametersToUi (uint32_t target, const ParameterWriterUrids& helperUrids, ProcessorToUi& uiMessages)
    {
        if (target == 0) return;
        for (std::size_t i = 0; i < writers.size(); ++i) writeParameterToUi (target, writers[i], cache.get (i), helperUrids, uiMessages);
        cache.clearUiFlags();
    }

private:
    void writeParameterToUi (uint32_t target, const ParameterWriter& writer, float value, const ParameterWriterUrids& helperUrids,
                             ProcessorToUi& uiMessages)
    {
        uiForge.setBuffer (forgeStorage.data(), forgeStorage.size());
        const auto [header, size] = writer.writeToUi (helperUrids, *uiForge.get(), value);
        uiMessages.push (target, header, size, forgeStorage.data());
    }

    AlignedStorage forgeStorage { 256 };   // as JUCE's: room for one message, 8 bytes aligned
    AtomForge uiForge;   // made with the cache, as JUCE's, so the plug-in's URIs are numbered as there
    ParameterValuesAndFlags cache;
    std::vector<ParameterWriter> writers;
    std::vector<Lv2Parameter*> all;
    std::map<LV2_URID, Lv2Parameter*> urids;
    std::map<uint32_t, Lv2Parameter*> portIndices;
};

struct SupportedParameter
{
    ParameterInfo info;
    bool supported = false;
    LV2_URID type = 0;
};

SupportedParameter infoForPatchParameter (LilvWorld* w, const UsefulUrids& urids, const LilvNode* property)
{
        const Node type (lilv_world_get (w, property, uri (w, LILV_NS_RDFS "range").get(), nullptr));
    if (type == nullptr) return {};
    const auto typeUrid = urids.symap.map (lilv_node_as_uri (type.get()));
    const LV2_URID types[] { urids.mLV2_ATOM__Int, urids.mLV2_ATOM__Long, urids.mLV2_ATOM__Float, urids.mLV2_ATOM__Double, urids.mLV2_ATOM__Bool };
    if (std::find (std::begin (types), std::end (types), typeUrid) == std::end (types)) return {};
    const auto getValue = [&] (const char* u, float fallback)
    {
        const Node n (lilv_world_get (w, property, uri (w, u).get(), nullptr));
        return floatOf (n.get(), fallback);
    };
    const auto hasPortProperty = [&] (const char* u) { return lilv_world_ask (w, property, uri (w, LV2_CORE__portProperty).get(), uri (w, u).get()); };

    SupportedParameter result;
    const Nodes points (lilv_world_find_nodes (w, property, uri (w, LV2_CORE__scalePoint).get(), nullptr));
    forEach (points.get(), [&] (const LilvNode* point)
    {
        const Node label (lilv_world_get (w, point, uri (w, LILV_NS_RDFS "label").get(), nullptr));
        const Node value (lilv_world_get (w, point, uri (w, LILV_NS_RDF "value").get(), nullptr));
        if (label != nullptr && value != nullptr)   // a scale point must have both (JUCE's words)
            ParameterInfo::insert (result.info.scalePoints, { kf::String (stringOf (label.get())), lilv_node_as_float (value.get()) });
    });
    const auto minimum = getValue (LV2_CORE__minimum, 0.0f);
    const auto maximum = getValue (LV2_CORE__maximum, 1.0f);
    result.info.identifier = "des:" + kf::String (uriOf (property));
    result.info.defaultValue = getValue (LV2_CORE__default, (minimum + maximum) * 0.5f);
    result.info.min = minimum;
    result.info.max = maximum;
    result.info.isToggle = typeUrid == urids.mLV2_ATOM__Bool || hasPortProperty (LV2_CORE__toggled);
    result.info.isInteger = typeUrid == urids.mLV2_ATOM__Int || typeUrid == urids.mLV2_ATOM__Long;
    result.info.isEnum = hasPortProperty (LV2_CORE__enumeration);
    result.supported = true;
    result.type = typeUrid;
    return result;
}

std::vector<ParameterData> getPortBasedParameters (LilvWorld* w, const LilvPlugin* plugin, std::initializer_list<const ControlPort*> hidden,
                                                   std::vector<ControlPort>& controlPorts)
{
    std::vector<ParameterData> result;
    const auto groupNode = uri (w, LV2_PORT_GROUPS__group);
    for (auto& port : controlPorts)
    {
        if (port.header.direction != Direction::input) continue;
        if (std::find (hidden.begin(), hidden.end(), &port) != hidden.end()) continue;
        const Node group (lilv_port_get (plugin, lilv_plugin_get_port_by_index (plugin, port.header.index), groupNode.get()));
        ParameterWriter writer;
        writer.port = &port;
        result.push_back ({ port.info, writer, uriOf (group.get()), port.header.name });
    }
    return result;
}

// Its patch:writable properties, in order of their URIs: lilv gives them in no order of its own (JUCE's words).
std::vector<ParameterData> getPatchBasedParameters (LilvWorld* w, const LilvPlugin* plugin, const UsefulUrids& urids, uint32_t controlPortIndex)
{
        const Nodes writable (lilv_world_find_nodes (w, lilv_plugin_get_uri (plugin), uri (w, LV2_PATCH__writable).get(), nullptr));
    struct DataAndUri { ParameterData data; std::string uri; };
    std::vector<DataAndUri> withUris;
    const auto groupNode = uri (w, LV2_PORT_GROUPS__group);
    forEach (writable.get(), [&] (const LilvNode* ctrl)
    {
        const Node label (lilv_world_get (w, ctrl, uri (w, LILV_NS_RDFS "label").get(), nullptr));
        const auto labelString = label != nullptr ? kf::String (stringOf (label.get())) : kf::String();
        const auto u = uriOf (ctrl);
        const auto property = uri (w, u.c_str());
        const auto info = infoForPatchParameter (w, urids, property.get());
        if (! info.supported) return;
        ParameterWriter writer;
        writer.write = info.type == urids.mLV2_ATOM__Int ? writeIntToForge
                     : info.type == urids.mLV2_ATOM__Long ? writeLongToForge
                     : info.type == urids.mLV2_ATOM__Double ? writeDoubleToForge
                     : info.type == urids.mLV2_ATOM__Bool ? writeBoolToForge
                                                          : writeFloatToForge;
        writer.urid = urids.symap.map (u.c_str());
        writer.controlPortIndex = controlPortIndex;
        const Node group (lilv_world_get (w, ctrl, groupNode.get(), nullptr));
        withUris.push_back ({ { info.info, writer, uriOf (group.get()), labelString }, u });
    });
    std::sort (withUris.begin(), withUris.end(), [] (const DataAndUri& a, const DataAndUri& b) { return a.uri < b.uri; });
    std::vector<ParameterData> result;
    for (const auto& item : withUris) result.push_back (item.data);
    return result;
}

//==============================================================================
// Its buses, from its port groups and the channels they name (JUCE's lv2_shared::ParsedBuses).
// A channel's kind is JUCE's AudioChannelSet number for it (left 1, right 2, ... a
// numbered channel 128 on), so a bus's channels come in JUCE's order.
constexpr int discreteChannel0 = 128;

struct SinglePortInfo
{
    uint32_t index;
    int designation;
    bool optional;
    bool operator< (const SinglePortInfo& o) const { return index < o.index; }
};

struct ParsedGroup
{
    std::string uid;
    std::set<SinglePortInfo> info;

    // Its channels' kinds, in JUCE's order (an AudioChannelSet's): numbered ones if any is unknown.
    static std::vector<int> kindsOf (const std::set<SinglePortInfo>& info)
    {
        std::vector<int> kinds;
        const bool unknown = std::any_of (info.begin(), info.end(), [] (const SinglePortInfo& i) { return i.designation == 0; });
        for (int i = 0; unknown && i < (int) info.size(); ++i) kinds.push_back (discreteChannel0 + i);
        if (! unknown)
            for (const auto& p : info) kinds.push_back (p.designation);
        std::sort (kinds.begin(), kinds.end());
        kinds.erase (std::unique (kinds.begin(), kinds.end()), kinds.end());
        return kinds;
    }
    int channels() const { return (int) kindsOf (info).size(); }
    bool isRequired() const { return std::any_of (info.begin(), info.end(), [] (const SinglePortInfo& i) { return ! i.optional; }); }
};

struct ParsedBuses
{
    std::vector<ParsedGroup> inputs, outputs;
};

int designationOf (LilvWorld* w, const LilvPlugin* plugin, const LilvPort* port, std::size_t indexInGroup)
{
    static const std::map<std::string, int> designations {
        { LV2_PORT_GROUPS__center, 3 }, { LV2_PORT_GROUPS__centerLeft, 7 }, { LV2_PORT_GROUPS__centerRight, 8 },
        { LV2_PORT_GROUPS__left, 1 }, { LV2_PORT_GROUPS__lowFrequencyEffects, 4 }, { LV2_PORT_GROUPS__rearCenter, 9 },
        { LV2_PORT_GROUPS__rearLeft, 20 }, { LV2_PORT_GROUPS__rearRight, 21 }, { LV2_PORT_GROUPS__right, 2 },
        { LV2_PORT_GROUPS__sideLeft, 10 }, { LV2_PORT_GROUPS__sideRight, 11 } };
    const auto fallback = discreteChannel0 + (int) indexInGroup;
    const Node node (lilv_port_get (plugin, port, uri (w, LV2_CORE__designation).get()));
    if (node == nullptr) return fallback;
    const auto it = designations.find (uriOf (node.get()));
    return it != designations.end() ? it->second : fallback;
}

// A group naming a channel twice: its channels numbered instead (JUCE's validateAndRedesignatePorts).
std::set<SinglePortInfo> redesignated (std::set<SinglePortInfo> info)
{
    if ((int) info.size() == (int) ParsedGroup::kindsOf (info).size()) return info;
    std::set<SinglePortInfo> result;
    int designation = discreteChannel0;
    for (auto item : info)
    {
        item.designation = designation++;
        result.insert (item);
    }
    return result;
}

// Its groups in an order that stays: the main one first, the rest by their ports; with
// none, its required ports one bus and each optional one a bus of its own (JUCE's findStableBusOrder).
std::vector<ParsedGroup> stableBusOrder (const std::string& mainGroup, const std::map<std::string, std::set<SinglePortInfo>>& grouped,
                                         const std::set<SinglePortInfo>& ungrouped)
{
    std::vector<ParsedGroup> result;
    if (grouped.empty())
    {
        ParsedGroup mandatory;
        for (const auto& port : ungrouped)
            if (! port.optional) mandatory.info.insert (port);
        if (! mandatory.info.empty()) result.push_back (std::move (mandatory));
        for (const auto& port : ungrouped)
            if (port.optional) result.push_back ({ {}, { port } });
        return result;
    }
    const auto mainIt = grouped.find (mainGroup);
    if (mainIt != grouped.end()) result.push_back ({ mainIt->first, mainIt->second });
    for (auto it = grouped.begin(); it != grouped.end(); ++it)
        if (it != mainIt) result.push_back ({ it->first, it->second });
    for (const auto& port : ungrouped) result.push_back ({ {}, { port } });
    if (! result.empty())
        std::sort (std::next (result.begin()), result.end(), [] (const ParsedGroup& a, const ParsedGroup& b) { return a.info < b.info; });
    return result;
}

ParsedBuses parsedBuses (LilvWorld* w, const LilvPlugin* plugin)
{
    const auto groupProperty = uri (w, LV2_PORT_GROUPS__group);
    const auto optional = uri (w, LV2_CORE__connectionOptional);
    std::map<std::string, std::set<SinglePortInfo>> inputGroups, outputGroups;
    std::set<SinglePortInfo> ungroupedInputs, ungroupedOutputs;
    for (uint32_t i = 0, n = lilv_plugin_get_num_ports (plugin); i < n; ++i)
    {
        const auto* port = lilv_plugin_get_port_by_index (plugin, i);
        if (kindOf (w, plugin, port) != Kind::audio) continue;
        const Node groupNode (lilv_port_get (plugin, port, groupProperty.get()));
        const auto group = uriOf (groupNode.get());
        const bool input = directionOf (w, plugin, port) == Direction::input;
        auto& set = group.empty() ? (input ? ungroupedInputs : ungroupedOutputs) : (input ? inputGroups : outputGroups)[group];
        set.insert ({ lilv_port_get_index (plugin, port), designationOf (w, plugin, port, set.size()), lilv_port_has_property (plugin, port, optional.get()) });
    }
    for (auto* groups : { &inputGroups, &outputGroups })
        for (auto& pair : *groups) pair.second = redesignated (std::move (pair.second));
    const auto mainGroup = [&] (const char* property)
    {
        const Nodes values (lilv_plugin_get_value (plugin, uri (w, property).get()));
        std::string first;
        bool found = false;
        forEach (values.get(), [&] (const LilvNode* v) { if (! found) { first = uriOf (v); found = true; } });
        return first;
    };
    return { stableBusOrder (mainGroup (LV2_PORT_GROUPS__mainInput), inputGroups, ungroupedInputs),
             stableBusOrder (mainGroup (LV2_PORT_GROUPS__mainOutput), outputGroups, ungroupedOutputs) };
}

kf::String nameForUri (LilvWorld* w, const std::string& u)
{
    if (u.empty()) return {};
    const Node node (lilv_world_get (w, uri (w, u.c_str()).get(), uri (w, LV2_CORE__name).get(), nullptr));
    return node != nullptr ? kf::String (stringOf (node.get())) : kf::String();
}

//==============================================================================
// Its presets, its programs. JUCE's takes them in the order lilv gives them, which is the
// order of where in memory lilv happened to put each (a set kept by address): not the same
// from one run to the next. Here in order of their URIs, the order lilv finds them in, and
// the one JUCE's gives whenever memory comes out in order (as in a program just started).
std::vector<std::string> presetUrisFor (LilvWorld* w, const LilvPlugin* plugin)
{
    std::vector<std::string> out;
    const Nodes presets (lilv_plugin_get_related (plugin, uri (w, LV2_PRESETS__Preset).get()));
    forEach (presets.get(), [&] (const LilvNode* p) { out.push_back (stringOf (p)); });
    std::sort (out.begin(), out.end());
    return out;
}

//==============================================================================
// Its window (JUCE's LV2 hosting's UI parts, juce_LV2PluginFormat.cpp and its headless
// half): the one it offers that this system can show, its library opened with the plug-in,
// made in a view of Kalibre's own (kf::plugins::PluginView), as JUCE's made it in its
// editor, choice for choice.

// A window's library, open while anything holds it (JUCE's UiDescriptorLibrary, a
// DynamicLibrary: RTLD_LOCAL | RTLD_NOW, an empty path the program itself).
struct UiLibrary
{
    explicit UiLibrary (const std::string& path) { library.open (kf::String (path)); }
    kf::DynamicLibrary library;
    UiLibrary (const UiLibrary&) = delete;
    UiLibrary& operator= (const UiLibrary&) = delete;
};

// The window's descriptor, from its library (JUCE's UiDescriptor): lv2ui_descriptor asked
// for each in turn, from 0, until one has its URI.
class UiDescriptor
{
public:
    UiDescriptor() = default;
    UiDescriptor (LilvWorld* worldIn, const std::string& libraryPath, const std::string& uiUri)
        : w (worldIn), library (std::make_shared<UiLibrary> (libraryPath))
    {
        using GetDescriptor = const LV2UI_Descriptor* (*) (uint32_t);
        const auto get = reinterpret_cast<GetDescriptor> (library->library.getFunction ("lv2ui_descriptor"));
        if (get == nullptr) return;
        for (uint32_t i = 0;; ++i)
        {
            const auto* d = get (i);
            if (d == nullptr) return;
            if (std::strcmp (uiUri.c_str(), d->URI) == 0) { descriptor = d; return; }
        }
    }

    const LV2UI_Descriptor* get() const noexcept { return descriptor; }

    void portEvent (LV2UI_Handle ui, uint32_t portIndex, uint32_t bufferSize, uint32_t format, const void* buffer) const
    {
        if (descriptor != nullptr && descriptor->port_event != nullptr) descriptor->port_event (ui, portIndex, bufferSize, format, buffer);
    }

    // As JUCE's: what its description says it has (the world asked), not what it gives.
    bool hasExtensionData (const char* uid) const
    {
        if (descriptor == nullptr) return false;
        return lilv_world_ask (w, uri (w, descriptor->URI).get(), uri (w, LV2_CORE__extensionData).get(), uri (w, uid).get());
    }
    // A copy of what it gives, if its description says it has it. (JUCE's copied from
    // whatever it gave, null too: none, here.)
    template <typename Extension>
    std::optional<Extension> getExtensionData (const char* uid) const
    {
        if (! hasExtensionData (uid)) return {};
        if (descriptor->extension_data != nullptr)
            if (const auto* e = descriptor->extension_data (uid))
            {
                Extension copy;
                std::memcpy (&copy, e, sizeof copy);
                return copy;
            }
        return {};
    }

private:
    LilvWorld* w = nullptr;   // the plug-in's, which its holder keeps
    std::shared_ptr<UiLibrary> library;
    const LV2UI_Descriptor* descriptor = nullptr;
};

// What a window is offered (JUCE's UiFeatureUris), in JUCE's order.
std::vector<LV2_Feature> makeUiFeatures (LV2UI_Resize* resize, LV2UI_Widget parent, LV2_Handle handle, LV2_Extension_Data_Feature* data,
                                         LV2_URID_Map* map, LV2_URID_Unmap* unmap, LV2UI_Port_Map* portMap, LV2UI_Touch* touch,
                                         LV2_Options_Option* options, LV2_Log_Log* log)
{
    return { LV2_Feature { LV2_UI__resize, resize },
             LV2_Feature { LV2_UI__parent, parent },
             LV2_Feature { LV2_UI__idleInterface, nullptr },
             LV2_Feature { LV2_INSTANCE_ACCESS_URI, handle },
             LV2_Feature { LV2_DATA_ACCESS_URI, data },
             LV2_Feature { LV2_URID__map, map },
             LV2_Feature { LV2_URID__unmap, unmap },
             LV2_Feature { LV2_UI__portMap, portMap },
             LV2_Feature { LV2_UI__touch, touch },
             LV2_Feature { LV2_OPTIONS__options, options },
             LV2_Feature { LV2_LOG__log, log } };
}
std::vector<std::string> uiFeatureUris()
{
    std::vector<std::string> out;
    for (const auto& f : makeUiFeatures ({}, {}, {}, {}, {}, {}, {}, {}, {}, {})) out.push_back (f.URI);
    return out;
}

// The window it offers that Kalibre can show (JUCE's findEmbeddableUi, then what its
// createPluginInstance does with it): every window the plug-in names, the system's own kind
// best (a Cocoa view on the Mac, an X11 window on Linux; lilv says which kind each is),
// sorted by that (std::sort, as JUCE's: of two as good, the one it leaves last), the last
// taken if it's of that kind; its description read into the world; none if it needs a
// feature a window isn't offered. Its library opened now (as JUCE's: with the plug-in, so
// even if its window is never opened).
struct UiChoice
{
    UiDescriptor descriptor;
    std::string bundleUri;
};

UiChoice chooseUi (LilvWorld* w, const LilvPlugin* plugin)
{
   #if defined (__APPLE__)
    const char* nativeKind = LV2_UI__CocoaUI;
   #elif defined (__linux__)
    const char* nativeKind = LV2_UI__X11UI;
   #else
    const char* nativeKind = nullptr;
   #endif
    if (nativeKind == nullptr) return {};
    struct FreeUis { void operator() (LilvUIs* u) const noexcept { lilv_uis_free (u); } };
    const std::unique_ptr<LilvUIs, FreeUis> uis (lilv_plugin_get_uis (plugin));
    if (uis == nullptr) return {};
    std::vector<const LilvUI*> all;
    LILV_FOREACH (uis, i, uis.get()) all.push_back (lilv_uis_get (uis.get(), i));
    if (all.empty()) return {};

    struct UiWithSuitability
    {
        const LilvUI* ui;
        unsigned suitability;
        bool operator< (const UiWithSuitability& other) const noexcept { return suitability < other.suitability; }
        static unsigned uiIsSupported (const char* hostUri, const char* pluginUri) { return std::strcmp (hostUri, pluginUri) == 0 ? 1 : 0; }
    };
    const auto native = uri (w, nativeKind);
    std::vector<UiWithSuitability> withSuitability;
    for (const auto* ui : all)
    {
        const LilvNode* type = nullptr;
        withSuitability.push_back ({ ui, lilv_ui_is_supported (ui, UiWithSuitability::uiIsSupported, native.get(), &type) });
    }
    std::sort (withSuitability.begin(), withSuitability.end());
    if (withSuitability.back().suitability == 0) return {};
    const auto* best = withSuitability.back().ui;

    const auto* uiUri = lilv_ui_get_uri (best);
    lilv_world_load_resource (w, uiUri);
    const auto available = uiFeatureUris();
    const Nodes required (lilv_world_find_nodes (w, uiUri, uri (w, LV2_CORE__requiredFeature).get(), nullptr));
    bool missing = false;
    forEach (required.get(), [&] (const LilvNode* n)
    {
        if (std::find (available.begin(), available.end(), uriOf (n)) == available.end()) missing = true;
    });
    if (missing) return {};

    UiChoice choice;
    choice.bundleUri = uriOf (lilv_ui_get_bundle_uri (best));
    std::string libraryPath;
    if (const char* binary = lilv_node_as_uri (lilv_ui_get_binary_uri (best)))
        if (char* path = lilv_file_uri_parse (binary, nullptr))
        {
            libraryPath = path;
            lilv_free (path);
        }
    choice.descriptor = UiDescriptor (w, libraryPath, uriOf (uiUri));
    return choice;
}

// The plug-in's URI as JUCE's window was given it: read as a URL and written again
// (juce::URL, toString (true)): an anchor after '#' and parameters after '?' unescaped,
// then escaped again in JUCE's way. A URI with neither (most) is given as it is.
std::string unescapedAsJuce (std::string s)
{
    std::replace (s.begin(), s.end(), '+', ' ');
    if (s.find ('%') == std::string::npos) return s;
    const auto hex = [] (int c) -> int
    {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    std::string out;
    for (std::size_t i = 0; i < s.size(); ++i)
    {
        const int a = i + 1 < s.size() ? hex ((unsigned char) s[i + 1]) : -1;
        const int b = i + 2 < s.size() ? hex ((unsigned char) s[i + 2]) : -1;
        if (s[i] == '%' && a >= 0 && b >= 0) { out += (char) ((a << 4) + b); i += 2; }
        else out += s[i];
    }
    return out;
}
std::string escapedAsJuce (const std::string& s)   // a parameter's, round brackets kept (JUCE's addEscapeChars (s, true))
{
    static const char* digits = "0123456789ABCDEF";
    std::string out;
    for (const char c : s)
    {
        const auto u = (unsigned char) c;
        const bool legal = (u < 128 && std::isalnum (u)) || std::strchr ("_-.~()", c) != nullptr;
        if (legal && c != 0) out += c;
        else { out += '%'; out += digits[u >> 4]; out += digits[u & 15]; }
    }
    return out;
}
std::string pluginUriAsJuce (std::string u)
{
    std::string anchor;
    if (const auto i = u.find ('#'); i != std::string::npos)
    {
        anchor = unescapedAsJuce (u.substr (i + 1));
        u = u.substr (0, i);
    }
    std::vector<std::pair<std::string, std::string>> parameters;
    if (auto i = u.find ('?'); i != std::string::npos)
    {
        const auto find = [&] (std::size_t from, char c) -> long
        {
            const auto at = u.find (c, from);
            return at == std::string::npos ? -1 : (long) at;
        };
        long at = (long) i;
        do
        {
            const auto nextAmp = find ((std::size_t) at + 1, '&');
            const auto equalsPos = find ((std::size_t) at + 1, '=');
            const auto part = [&] (long from, long to) { return u.substr ((std::size_t) from, to < 0 ? std::string::npos : (std::size_t) (to - from)); };
            if (nextAmp < 0)
                parameters.push_back ({ unescapedAsJuce (equalsPos < 0 ? part (at + 1, -1) : part (at + 1, equalsPos)),
                                        equalsPos < 0 ? std::string() : unescapedAsJuce (part (equalsPos + 1, -1)) });
            else if (nextAmp > 0 && equalsPos < nextAmp)   // as JUCE's: one with no '=' before one with is dropped
                parameters.push_back ({ unescapedAsJuce (equalsPos < 0 ? part (at + 1, nextAmp) : part (at + 1, equalsPos)),
                                        equalsPos < 0 ? std::string() : unescapedAsJuce (part (equalsPos + 1, nextAmp)) });
            at = nextAmp;
        }
        while (at >= 0);
        u = u.substr (0, i);
    }
    if (! parameters.empty())
    {
        u += '?';
        for (std::size_t p = 0; p < parameters.size(); ++p)
        {
            if (p > 0) u += '&';
            u += escapedAsJuce (parameters[p].first);
            if (! parameters[p].second.empty()) u += '=' + escapedAsJuce (parameters[p].second);
        }
    }
    if (! anchor.empty()) u += '#' + escapedAsJuce (anchor);
    return u;
}

// What a window says to its host (JUCE's PhysicalResizeListener, LogicalResizeListener and TouchListener).
struct PhysicalResizeListener
{
    virtual ~PhysicalResizeListener() = default;
    virtual void viewRequestedResizeInPhysicalPixels (int width, int height) = 0;
};
struct LogicalResizeListener
{
    virtual ~LogicalResizeListener() = default;
    virtual void viewRequestedResizeInLogicalPixels (int width, int height) = 0;
};
struct TouchListener
{
    virtual ~TouchListener() = default;
    virtual void controlGrabbed (uint32_t port, bool grabbed) = 0;
};

// What a window is given (JUCE's UiFeaturesData): resizing itself, the window it's in, the
// plug-in itself and its extension data, the URI map, each port's number by its symbol,
// knobs touched, its scale and the rate, the log.
class UiFeaturesData
{
public:
    UiFeaturesData (PhysicalResizeListener& rl, TouchListener& tl, LV2_Handle instanceIn, LV2UI_Widget parentIn,
                    const void* (*getExtensionData) (const char*), const Ports& ports, SymbolMap& symapIn,
                    float initialScaleFactor, float sampleRate)
        : scaleFactor (initialScaleFactor), rate (sampleRate), resizeListener (rl), touchListener (tl), instance (instanceIn),
          parent (parentIn), symap (symapIn), dataAccess { getExtensionData }, portIndices (makePortIndices (ports))
    {
    }

    const LV2_Feature* const* getFeatureArray() const noexcept { return features.pointers.data(); }
    int lastRequestedWidth() const { return requestedWidth; }
    int lastRequestedHeight() const { return requestedHeight; }

private:
    static int resizeCallback (LV2UI_Feature_Handle handle, int width, int height)
    {
        auto& self = *static_cast<UiFeaturesData*> (handle);
        self.requestedWidth = width;
        self.requestedHeight = height;
        self.resizeListener.viewRequestedResizeInPhysicalPixels (width, height);
        return 0;
    }
    static uint32_t portIndexCallback (LV2UI_Feature_Handle handle, const char* symbol)
    {
        const auto& map = static_cast<const UiFeaturesData*> (handle)->portIndices;
        const auto it = map.find (symbol != nullptr ? symbol : "");
        return it != map.cend() ? it->second : LV2UI_INVALID_PORT_INDEX;
    }
    static void touchCallback (LV2UI_Feature_Handle handle, uint32_t index, bool grabbed)
    {
        static_cast<const UiFeaturesData*> (handle)->touchListener.controlGrabbed (index, grabbed);
    }
    // Each port by its symbol: control, CV, audio, then atom ports (the first of a symbol kept).
    static std::map<std::string, uint32_t> makePortIndices (const Ports& ports)
    {
        std::map<std::string, uint32_t> result;
        for (const auto& p : ports.controlPorts) result.emplace (p.header.symbol, p.header.index);
        for (const auto& p : ports.cvPorts) result.emplace (p.header.symbol, p.header.index);
        for (const auto& p : ports.audioPorts) result.emplace (p.header.symbol, p.header.index);
        for (const auto& p : ports.atomPorts) result.emplace (p.header.symbol, p.header.index);
        return result;
    }

    const float scaleFactor, rate;
    PhysicalResizeListener& resizeListener;
    TouchListener& touchListener;
    LV2_Handle instance {};
    LV2UI_Widget parent {};
    SymbolMap& symap;
    const UsefulUrids urids { symap };   // as JUCE's: its own, so nothing new is numbered before the options
    Log log;
    int requestedWidth = 0, requestedHeight = 0;
    std::vector<LV2_Options_Option> options { { LV2_OPTIONS_INSTANCE, 0, symap.map (LV2_UI__scaleFactor), sizeof (float), symap.map (LV2_ATOM__Float), &scaleFactor },
                                              { LV2_OPTIONS_INSTANCE, 0, symap.map (LV2_PARAMETERS__sampleRate), sizeof (float), symap.map (LV2_ATOM__Float), &rate },
                                              { LV2_OPTIONS_INSTANCE, 0, 0, 0, 0, nullptr } };   // the last nulled out
    LV2UI_Resize resize { this, resizeCallback };
    LV2_URID_Map map = symap.mapFeature();
    LV2_URID_Unmap unmap = symap.unmapFeature();
    LV2UI_Port_Map portMap { this, portIndexCallback };
    LV2UI_Touch touch { this, touchCallback };
    LV2_Extension_Data_Feature dataAccess;
    std::map<std::string, uint32_t> portIndices;
    Features features { makeUiFeatures (&resize, parent, instance, &dataAccess, &map, &unmap, &portMap, &touch, options.data(), log.feature()) };

    UiFeaturesData (const UiFeaturesData&) = delete;
    UiFeaturesData& operator= (const UiFeaturesData&) = delete;
};

// The window made (JUCE's UiInstance): instantiated with the plug-in's URI and its bundle's
// folder, what it writes to the plug-in's ports passed on (a float, or an atom, in any of the
// four ways JUCE's took), its idle interface, its size as its view says it, and (on the Mac)
// its view watched, so its own resizing is followed. Cleaned up when it goes.
class UiInstance
{
public:
    UiInstance (const UiDescriptor& descriptorIn, const std::string& pluginUri, const std::string& bundlePath,
                const LV2_Feature* const* features, UiMessages& messagesIn, SymbolMap& map, PhysicalResizeListener& rl)
        : descriptor (descriptorIn), resizeListener (rl), uiToProcessor (messagesIn),
          mLV2_UI__floatProtocol (map.map (LV2_UI__floatProtocol)),
          mLV2_ATOM__atomTransfer (map.map (LV2_ATOM__atomTransfer)),
          mLV2_ATOM__eventTransfer (map.map (LV2_ATOM__eventTransfer)),
          handle (descriptor.get() != nullptr && descriptor.get()->instantiate != nullptr ? descriptor.get()->instantiate (descriptor.get(), pluginUri.c_str(), bundlePath.c_str(),
                                                                                writeFunction, this, &widget, features)
                                              : nullptr),
          idleCallback (descriptor.getExtensionData<LV2UI_Idle_Interface> (LV2_UI__idleInterface))
    {
        watch();
    }

    ~UiInstance()
    {
       #if defined (__APPLE__)
        frameWatcher.reset();   // as JUCE's: the watch goes before the window
       #endif
        if (handle != nullptr && descriptor.get()->cleanup != nullptr) descriptor.get()->cleanup (handle);
    }

    LV2UI_Handle getHandle() const noexcept { return handle; }
    LV2UI_Widget getWidget() const noexcept { return widget; }

    // A message from the plug-in. (JUCE's gave it a window that couldn't be made too: not here.)
    void pushMessage (MessageHeader header, uint32_t size, const void* buffer)
    {
        if (handle != nullptr) descriptor.portEvent (handle, header.portIndex, size, header.protocol, buffer);
    }

    int idle()
    {
        if (handle != nullptr && idleCallback.has_value() && idleCallback->idle != nullptr) return idleCallback->idle (handle);
        return 0;
    }

    template <typename Extension>
    std::optional<Extension> getExtensionData (const char* uid) const { return descriptor.getExtensionData<Extension> (uid); }

    // Its size as its view says it, in the system's pixels (the Mac's points).
    void getDetectedViewBounds (int& width, int& height) const
    {
        width = height = 0;
        if (widget == nullptr) return;
       #if defined (__APPLE__)
        native::frameSize (widget, width, height);
       #elif defined (__linux__)
        native::windowSize ((unsigned long) (uintptr_t) widget, width, height);
       #endif
    }

private:
    // Watched from now (the Mac; JUCE's watch was made with it, after it was instantiated).
    void watch()
    {
       #if defined (__APPLE__)
        frameWatcher = std::make_unique<native::FrameWatcher> (widget, [this]
        {
            int w = 0, h = 0;
            getDetectedViewBounds (w, h);
            resizeListener.viewRequestedResizeInPhysicalPixels (w, h);
        });
       #endif
    }

    void write (uint32_t portIndex, uint32_t bufferSize, uint32_t protocol, const void* buffer)
    {
        const LV2_URID protocols[] { 0, mLV2_UI__floatProtocol, mLV2_ATOM__atomTransfer, mLV2_ATOM__eventTransfer };
        if (std::find (std::begin (protocols), std::end (protocols), protocol) != std::end (protocols))
            uiToProcessor.pushMessage ({ portIndex, protocol }, bufferSize, buffer);
    }
    static void writeFunction (LV2UI_Controller controller, uint32_t portIndex, uint32_t bufferSize, uint32_t portProtocol, const void* buffer)
    {
        if (controller != nullptr) static_cast<UiInstance*> (controller)->write (portIndex, bufferSize, portProtocol, buffer);
    }

    const UiDescriptor& descriptor;
    PhysicalResizeListener& resizeListener;
    UiMessages& uiToProcessor;
    LV2UI_Widget widget = nullptr;
    const LV2_URID mLV2_UI__floatProtocol, mLV2_ATOM__atomTransfer, mLV2_ATOM__eventTransfer;
    LV2UI_Handle handle = nullptr;
    std::optional<LV2UI_Idle_Interface> idleCallback;
   #if defined (__APPLE__)
    std::unique_ptr<native::FrameWatcher> frameWatcher;
   #endif

    UiInstance (const UiInstance&) = delete;
    UiInstance& operator= (const UiInstance&) = delete;
};

// What it's given, then the window (JUCE's UiInstanceWithSupports).
struct UiInstanceWithSupports
{
    UiInstanceWithSupports (PhysicalResizeListener& resizeListener, TouchListener& touchListener, const UiDescriptor& descriptor,
                            const std::string& pluginUri, const std::string& bundlePath, LV2UI_Widget parent,
                            InstanceWithSupports& engineInstance, float initialScaleFactor, float sampleRate)
        : features (resizeListener, touchListener, lilv_instance_get_handle (engineInstance.instance), parent,
                    lilv_instance_get_descriptor (engineInstance.instance)->extension_data, engineInstance.ports, *engineInstance.symap,
                    initialScaleFactor, sampleRate),
          instance (descriptor, pluginUri, bundlePath, features.getFeatureArray(), engineInstance.uiToProcessor, *engineInstance.symap, resizeListener)
    {
    }

    UiFeaturesData features;
    UiInstance instance;
};

// A function on the message thread, now and then or once soon (JUCE's TimedCallback and AsyncFn).
struct CallbackTimer final : public kf::Timer
{
    explicit CallbackTimer (std::function<void()> f) : fn (std::move (f)) {}
    ~CallbackTimer() override { stopTimer(); }
    void timerCallback() override { fn(); }
    std::function<void()> fn;
};
struct CallbackUpdater final : public kf::AsyncUpdater
{
    explicit CallbackUpdater (std::function<void()> f) : fn (std::move (f)) {}
    ~CallbackUpdater() override { cancelPendingUpdate(); }
    void handleAsyncUpdate() override { fn(); }
    std::function<void()> fn;
};

class Lv2View;

//==============================================================================
// An LV2 plug-in as Kalibre's own (JUCE's LV2AudioPluginInstanceHeadless, and its app's
// LV2AudioPluginInstance with its window).
class Lv2Instance final : public kf::plugins::Plugin, private kf::Timer, private TouchListener
{
public:
    Lv2Instance (std::shared_ptr<World> worldIn, const LilvPlugin* p, std::unique_ptr<InstanceWithSupports>&& in, kf::plugins::Description desc,
                 std::vector<std::string> knownPresetUris, PluginState stateToApply, UiChoice ui)
        : world (std::move (worldIn)), w (world->get()), plugin (p), declaredBusLayout (parsedBuses (w, p)), description (std::move (desc)),
          presetUris (std::move (knownPresetUris)), instance (std::move (in)),
          uiDescriptor (std::move (ui.descriptor)), uiBundleUri (std::move (ui.bundleUri))
    {
        for (auto& port : instance->ports.atomPorts)
        {
            atomPorts.resize (std::max ((std::size_t) port.header.index + 1, atomPorts.size()), nullptr);
            atomPorts[port.header.index] = &port;
        }
        const auto inputPort = uri (w, LV2_CORE__InputPort);
        auto designated = [&] (const char* designation) -> const LilvPort*
        {
            return lilv_plugin_get_port_by_designation (plugin, inputPort.get(), uri (w, designation).get());
        };
        if (const auto* port = designated (LV2_CORE__control))
            if (const auto index = lilv_port_get_index (plugin, port); index < atomPorts.size()) controlPort = atomPorts[index];
        if (lilv_plugin_has_latency (plugin)) latencyPort = findControlPortWithIndex (lilv_plugin_get_latency_port_index (plugin));
        if (const auto* port = designated (LV2_CORE__freeWheeling)) freeWheelingPort = findControlPortWithIndex (lilv_port_get_index (plugin, port));
        if (const auto* port = designated (LV2_CORE_PREFIX "enabled")) enabledPort = findControlPortWithIndex (lilv_port_get_index (plugin, port));
        patchSetHelper = std::make_unique<PatchSetHelper> (instance->symap->mapFeature(), lilv_node_as_uri (lilv_plugin_get_uri (plugin)));
        controlPortStructure.build (instance->ports.controlPorts);
        auto data = getPortBasedParameters (w, plugin, { latencyPort, freeWheelingPort }, instance->ports.controlPorts);
        auto patch = getPatchBasedParameters (w, plugin, instance->urids, controlPort != nullptr ? controlPort->header.index : 0);
        data.insert (data.end(), patch.begin(), patch.end());
        parameterValues = std::make_unique<ParameterValueCache> (w, *this, instance->symap->mapFeature(), data, enabledPort);
        bypassParam = enabledPort != nullptr ? parameterValues->getParamByPortIndex (enabledPort->header.index) : nullptr;
        // Asked of its extension data, as JUCE's asks (a feature, so never there): restored under the lock.
        hasThreadSafeRestore = lilv_plugin_has_extension_data (plugin, uri (w, LV2_STATE__threadSafeRestore).get());
        for (const auto& g : declaredBusLayout.inputs) seenIn.push_back (-1 - g.channels());
        for (const auto& g : declaredBusLayout.outputs) seenOut.push_back (-1 - g.channels());
        channelOfPort.assign ((std::size_t) lilv_plugin_get_num_ports (plugin), -1);
        applyStateWithAppropriateLocking (std::move (stateToApply), Concurrent::no);
        startTimerHz (30);
        asyncFullUiParameterUpdate.triggerAsyncUpdate();   // as JUCE's: every value, soon, to a window (none yet: nothing)
    }

    ~Lv2Instance() override;

    DeviceInstance* holder = nullptr;   // the device holding it: its lock, held while a block plays

    kf::plugins::Description describePlugin() const override { return description; }
    kf::String getName() const override { return description.name; }

    Layout layout() const override
    {
        Layout l;
        auto fill = [this] (const std::vector<ParsedGroup>& groups, int& main, kf::String& name, bool& on, std::vector<Bus>& more)
        {
            main = 0;
            for (std::size_t i = 0; i < groups.size(); ++i)
            {
                const auto& g = groups[i];
                if (i == 0) { main = g.channels(); name = nameForUri (w, g.uid); on = g.isRequired(); }
                else more.push_back ({ nameForUri (w, g.uid), g.channels(), g.isRequired() });
            }
        };
        fill (declaredBusLayout.inputs, l.inputs, l.inputName, l.inputOnAtFirst, l.moreInputs);
        fill (declaredBusLayout.outputs, l.outputs, l.outputName, l.outputOnAtFirst, l.moreOutputs);
        return l;
    }

    // Each bus as it declares it, or off if it may be (JUCE's isBusesLayoutSupported).
    bool supportsBuses (const std::vector<int>& in, const std::vector<int>& out) const override
    {
        for (const auto& [requested, allowed] : { std::pair (&in, &declaredBusLayout.inputs), std::pair (&out, &declaredBusLayout.outputs) })
        {
            if (requested->size() != allowed->size()) return false;
            for (std::size_t i = 0; i < allowed->size(); ++i)
            {
                const auto& g = (*allowed)[i];
                const int n = (*requested)[i];
                if (! (n == g.channels() || (! g.isRequired() && n == 0))) return false;
            }
        }
        return true;
    }

    void prepareToPlay (double sampleRate, int numSamples) override;

    void releaseResources() override { deactivate(); }

    void processBlock (kf::audio::Buffer<float>& audio, kf::midi::Buffer& midi) override { processBlockImpl (audio, midi); }
    bool processBlockBypassed (kf::audio::Buffer<float>& audio, kf::midi::Buffer& midi) override
    {
        if (bypassParam == nullptr) return false;
        processBlockImpl (audio, midi);
        return true;
    }
    kf::audio::Parameter* getBypassParameter() const override { return bypassParam; }

    double getTailLengthSeconds() const override { return 0.0; }
    bool acceptsMidi() const override { return anyAtomPortSupportsMidi (Direction::input); }
    bool producesMidi() const override { return anyAtomPortSupportsMidi (Direction::output); }

    int getNumPrograms() const override { return (int) presetUris.size(); }
    int getCurrentProgram() const override { return lastAppliedPreset; }
    void setCurrentProgram (int newProgram) override
    {
        if (newProgram >= 0 && newProgram < (int) presetUris.size())
        {
            lastAppliedPreset = newProgram;
            applyStateWithAppropriateLocking (loadStateWithUri (presetUris[(std::size_t) newProgram]), Concurrent::yes);
        }
        asyncFullUiParameterUpdate.triggerAsyncUpdate();   // as JUCE's: a program it hasn't too
    }
    kf::String getProgramName (int program) const override
    {
        if (program >= 0 && program < (int) presetUris.size()) return loadStateWithUri (presetUris[(std::size_t) program]).getLabel();
        return {};
    }

    std::vector<std::uint8_t> getState() const override
    {
        PortMap portStateManager (instance->ports);
        const auto stateUri = std::string (lilv_instance_get_uri (instance->instance)) + "/savedState";
        auto mapFeature = instance->symap->mapFeature();
        auto unmapFeature = instance->symap->unmapFeature();
        const auto state = PluginState::SaveRestoreHandle (*instance, portStateManager).save (plugin, &mapFeature);
        const auto text = state.toString (w, &mapFeature, &unmapFeature, stateUri.c_str());
        return std::vector<std::uint8_t> (text.begin(), text.end());
    }
    void setState (const std::uint8_t* data, std::size_t size) override
    {
        setStateInformationImpl (data, size, Concurrent::yes);
        asyncFullUiParameterUpdate.triggerAsyncUpdate();
    }

    // Its window: the one chosen when it was opened, if there was one (JUCE's hasEditor).
    bool hasWindow() const override { return uiDescriptor.get() != nullptr; }
    std::unique_ptr<kf::plugins::PluginView> openView() override;

    void setNonRealtime (bool offline) noexcept override
    {
        Plugin::setNonRealtime (offline);
        instance->features.setNonRealtime (offline);
    }

private:
    friend class Lv2View;
    enum class Concurrent { no, yes };

    // Its world first, so it goes last: the plug-in, its ports and its window's description are in it.
    const std::shared_ptr<World> world;
    LilvWorld* const w;
    const LilvPlugin* plugin;
    const ParsedBuses declaredBusLayout;
    kf::plugins::Description description;
    std::vector<std::string> presetUris;
    std::unique_ptr<InstanceWithSupports> instance;
    std::vector<AtomPort*> atomPorts;   // by port number
    AtomPort* controlPort = nullptr;
    ControlPort* latencyPort = nullptr;
    ControlPort* freeWheelingPort = nullptr;
    ControlPort* enabledPort = nullptr;
    std::unique_ptr<PatchSetHelper> patchSetHelper;
    ControlPortIndex controlPortStructure;
    std::unique_ptr<ParameterValueCache> parameterValues;
    Lv2Parameter* bypassParam = nullptr;
    int lastAppliedPreset = 0;
    bool hasThreadSafeRestore = false;
    bool active = false;
    std::atomic<bool> stateChanged { false };
    // Each audio port's channel in the block's buffer (-1: none), worked out again when its
    // buses change (JUCE's PortToAudioBufferMap), with no memory asked for while it plays.
    std::vector<int> channelOfPort, seenIn, seenOut;

    // Its window's side (JUCE's LV2AudioPluginInstance and its OptionalEditor).
    UiDescriptor uiDescriptor;
    std::string uiBundleUri;
    ProcessorToUi processorToUi;
    std::atomic<uint32_t> uiListener { 0 };   // the open window's number (JUCE's uiEventListener); 0: none
    uint32_t windowsOpened = 0;
    Lv2View* activeView = nullptr;
    // 60 times a second while a window is open: what the plug-in sent given it, then what's
    // changed sent (JUCE's ProcessorToUi's timer, and its changedParameterFlusher's).
    CallbackTimer uiTimer { [this] { uiTick(); } };
    CallbackUpdater asyncFullUiParameterUpdate { [this] { postAllParametersToUi(); } };

    float uiSampleRate() const { return (float) (holder != nullptr ? holder->getSampleRate() : getSampleRate()); }
    void uiTick();
    void postAllParametersToUi()
    {
        const auto target = uiListener.load();
        parameterValues->postAllParametersToUi (target, parameterWriterUrids(), processorToUi);
        controlPortStructure.writeOutputPorts (target, processorToUi);
    }
    void postChangedParametersToUi()
    {
        const auto target = uiListener.load();
        parameterValues->postChangedParametersToUi (target, parameterWriterUrids(), processorToUi);
        controlPortStructure.writeOutputPorts (target, processorToUi);
    }
    // JUCE's EditorListener: a window's plug-in side made (again, after prepareToPlay), or going.
    void viewCreated (uint32_t listener)
    {
        uiListener = listener;
        postAllParametersToUi();
    }
    void viewClosing (Lv2View* view)
    {
        if (activeView != view) return;
        uiTimer.stopTimer();
        uiListener = 0;
        activeView = nullptr;
    }
    // A knob held in its window, or let go: a port's parameter's gesture (JUCE's controlGrabbed).
    void controlGrabbed (uint32_t port, bool grabbed) override
    {
        if (auto* param = parameterValues->getParamByPortIndex (port))
        {
            if (grabbed) param->beginChangeGesture();
            else param->endChangeGesture();
        }
    }
    // Its window closed with it (as the CLAP host's: its device's panel deleted, which tells the device).
    void editorClosing()
    {
        if (holder == nullptr) return;
        delete holder->getActiveEditor();   // the panel tells its device it's gone
    }

    void timerCallback() override
    {
        parameterValues->tellChanged();
        if (stateChanged.exchange (false)) tellStateChanged (Changed::settings);
    }

    ControlPort* findControlPortWithIndex (uint32_t index) const
    {
        for (auto& p : instance->ports.controlPorts)
            if (p.header.index == index) return &p;
        return nullptr;
    }

    bool anyAtomPortSupportsMidi (Direction direction) const
    {
        if (instance == nullptr) return false;
        const auto midiEvent = uri (w, LV2_MIDI__MidiEvent);
        for (const auto& a : instance->ports.atomPorts)
            if (a.header.direction == direction)
                if (const auto* port = lilv_plugin_get_port_by_index (plugin, a.header.index))
                    if (lilv_port_supports_event (plugin, port, midiEvent.get())) return true;
        return false;
    }

    void setStateInformationImpl (const void* data, std::size_t size, Concurrent concurrent)
    {
        if (data == nullptr || size == 0) return;
        const auto* begin = static_cast<const char*> (data);
        std::vector<char> copy (begin, begin + size);
        copy.push_back (0);
        auto mapFeature = instance->symap->mapFeature();
        applyStateWithAppropriateLocking (PluginState { lilv_state_new_from_string (w, &mapFeature, copy.data()) }, concurrent);
    }

    void activate()
    {
        if (! active) lilv_instance_activate (instance->instance);
        active = true;
    }
    void deactivate()
    {
        if (active) lilv_instance_deactivate (instance->instance);
        active = false;
    }

    // A state given to it: while a block plays only if it says it can take one then (it never
    // does, as asked), else under its holder's lock, which the graph holds while it plays.
    void applyStateWithAppropriateLocking (PluginState&& state, Concurrent concurrent)
    {
        PortMap portStateManager (instance->ports);
        if (hasThreadSafeRestore || concurrent == Concurrent::no || holder == nullptr) state.restore (*instance, portStateManager);
        else
        {
            const kf::ScopedLock lock (holder->getCallbackLock());
            state.restore (*instance, portStateManager);
        }
        parameterValues->updateFromControlPorts (controlPortStructure);
    }

    PluginState loadStateWithUri (const std::string& u) const
    {
        auto mapFeature = instance->symap->mapFeature();
        const auto presetUri = uri (w, u.c_str());
        lilv_world_load_resource (w, presetUri.get());
        return PluginState { lilv_state_new_from_world (w, &mapFeature, presetUri.get()) };
    }

    ParameterWriterUrids parameterWriterUrids() const
    {
        const auto& u = instance->urids;
        return { u.mLV2_PATCH__Set, u.mLV2_PATCH__property, u.mLV2_PATCH__value, u.mLV2_ATOM__eventTransfer };
    }

    //==========================================================================
    void processBlockImpl (kf::audio::Buffer<float>& audio, kf::midi::Buffer& midi)
    {
        mapChannelsIfBusesChanged();
        preparePortsForRun (audio, midi);
        lilv_instance_run (instance->instance, (uint32_t) audio.getNumSamples());
        instance->features.processResponses();
        processPortsAfterRun (midi);
    }

    // Each audio port's channel: a bus's channels in JUCE's order of their kinds, a bus that's
    // off none; none at all if the buses aren't as declared (JUCE's getPortLayout).
    void mapChannelsIfBusesChanged()
    {
        const auto& in = inputBuses();
        const auto& out = outputBuses();
        if (in.size() == seenIn.size() && out.size() == seenOut.size() && std::equal (in.begin(), in.end(), seenIn.begin())
            && std::equal (out.begin(), out.end(), seenOut.begin()))
            return;
        std::fill (channelOfPort.begin(), channelOfPort.end(), -1);
        const bool inOk = mapDirection (in, declaredBusLayout.inputs), outOk = mapDirection (out, declaredBusLayout.outputs);
        if (! inOk || ! outOk)
        {
            // Wrong in one direction: that direction's ports none, as JUCE's.
            if (! inOk) unmap (declaredBusLayout.inputs);
            if (! outOk) unmap (declaredBusLayout.outputs);
        }
        if (in.size() == seenIn.size()) std::copy (in.begin(), in.end(), seenIn.begin());
        if (out.size() == seenOut.size()) std::copy (out.begin(), out.end(), seenOut.begin());
    }

    // JUCE's getPortLayout for one direction: each port at its kind's place in its bus (a
    // channel set's channels come in order of their kinds), a bus that's off none; false
    // (and so none at all) unless every channel has a port.
    bool mapDirection (const std::vector<int>& buses, const std::vector<ParsedGroup>& groups)
    {
        if (buses.size() != groups.size()) return false;
        int offset = 0, mapped = 0;
        for (std::size_t b = 0; b < buses.size(); ++b)
        {
            const int channels = buses[b];
            // A bus is only ever as it's declared or off (supportsBuses): its channels its kinds.
            if (channels > 0 && channels == groups[b].channels())
                for (const auto& port : groups[b].info)
                {
                    int rank = 0;
                    for (const auto& other : groups[b].info)
                        if (other.designation < port.designation) ++rank;
                    if (port.index < channelOfPort.size())
                    {
                        channelOfPort[port.index] = offset + rank;
                        ++mapped;
                    }
                }
            offset += channels;
        }
        return mapped == offset;
    }

    void unmap (const std::vector<ParsedGroup>& groups)
    {
        for (const auto& g : groups)
            for (const auto& port : g.info)
                if (port.index < channelOfPort.size()) channelOfPort[port.index] = -1;
    }

    void connectPorts (kf::audio::Buffer<float>& audio)
    {
        // A plug-in that can't play in place says inPlaceBroken, which isn't offered: so this
        // one can (JUCE's words).
        for (const auto& port : instance->ports.audioPorts)
        {
            const auto channel = port.header.index < channelOfPort.size() ? channelOfPort[port.header.index] : -1;
            auto* ptr = channel >= 0 && channel < audio.getNumChannels() ? audio.getWritePointer (channel) : nullptr;
            lilv_instance_connect_port (instance->instance, port.header.index, ptr);
        }
        for (const auto& port : instance->ports.cvPorts) lilv_instance_connect_port (instance->instance, port.header.index, nullptr);
        for (auto& port : instance->ports.atomPorts) lilv_instance_connect_port (instance->instance, port.header.index, port.data());
    }

    // The song's position, at the block's start, into an input port that takes it.
    void writeTimeInfoToPort (AtomPort& port)
    {
        if (port.header.direction != Direction::input || ! port.getSupportsTime()) return;
        auto* forge = port.getForge().get();
        const auto* playhead = getPlayHead();
        if (playhead == nullptr) return;
        const auto info = playhead->getPosition();
        if (! info.has_value()) return;
        const auto& u = instance->urids;
        lv2_atom_forge_frame_time (forge, 0);
        ObjectFrame object { forge, 0, u.mLV2_TIME__Position };
        lv2_atom_forge_key (forge, u.mLV2_TIME__speed);
        lv2_atom_forge_float (forge, info->playing ? 1.0f : 0.0f);
        if (info->samples)
        {
            lv2_atom_forge_key (forge, u.mLV2_TIME__frame);
            lv2_atom_forge_long (forge, *info->samples);
        }
        if (info->barCount)
        {
            lv2_atom_forge_key (forge, u.mLV2_TIME__bar);
            lv2_atom_forge_long (forge, *info->barCount);
        }
        if (info->ppq)
        {
            if (info->barStartPpq)
            {
                lv2_atom_forge_key (forge, u.mLV2_TIME__barBeat);
                lv2_atom_forge_float (forge, (float) (*info->ppq - *info->barStartPpq));
            }
            lv2_atom_forge_key (forge, u.mLV2_TIME__beat);
            lv2_atom_forge_double (forge, *info->ppq);
        }
        if (info->metre)
        {
            lv2_atom_forge_key (forge, u.mLV2_TIME__beatUnit);
            lv2_atom_forge_int (forge, info->metre->denominator);
            lv2_atom_forge_key (forge, u.mLV2_TIME__beatsPerBar);
            lv2_atom_forge_float (forge, (float) info->metre->numerator);
        }
        if (info->bpm)
        {
            lv2_atom_forge_key (forge, u.mLV2_TIME__beatsPerMinute);
            lv2_atom_forge_float (forge, (float) *info->bpm);
        }
    }

    void preparePortsForRun (kf::audio::Buffer<float>& audio, kf::midi::Buffer& midi)
    {
        connectPorts (audio);
        for (auto& port : instance->ports.atomPorts)
        {
            if (port.header.direction == Direction::input) port.beginSequence();
            else if (port.header.direction == Direction::output) port.replaceWithChunk();
        }
        for (auto& port : instance->ports.atomPorts) writeTimeInfoToPort (port);
        auto* controlPortForge = controlPort != nullptr ? controlPort->getForge().get() : nullptr;
        parameterValues->postChangedParametersToProcessor (parameterWriterUrids(), controlPortForge);
        instance->uiToProcessor.readAllAndClear ([this] (MessageHeader header, uint32_t size, const void* buffer) { pushMessage (header, size, buffer); });
        // Every input atom port gets the block's MIDI (as JUCE's: whether it takes MIDI or not).
        for (auto& port : instance->ports.atomPorts)
        {
            if (port.header.direction != Direction::input) continue;
            for (const auto meta : midi)
                port.addEventToSequence (meta.samplePosition, instance->urids.mLV2_MIDI__MidiEvent, (uint32_t) meta.numBytes, meta.data);
            port.endSequence();
        }
        if (freeWheelingPort != nullptr)
            freeWheelingPort->currentValue = isNonRealtime() ? freeWheelingPort->info.max : freeWheelingPort->info.min;
    }

    // Its window's message for the plug-in.
    void pushMessage (MessageHeader header, uint32_t size, const void* data)
    {
        const auto& u = instance->urids;
        if (header.protocol == 0 || header.protocol == u.mLV2_UI__floatProtocol)
        {
            float value;
            std::memcpy (&value, data, sizeof value);
            if (auto* param = parameterValues->getParamByPortIndex (header.portIndex)) param->setDenormalisedValue (value);
            else if (auto* port = controlPortStructure.byIndex (header.portIndex)) port->currentValue = value;   // no parameter for it
        }
        else if (auto* atomPort = header.portIndex < atomPorts.size() ? atomPorts[header.portIndex] : nullptr)
        {
            const auto* atom = asAtom (data, size);
            if (atom == nullptr) return;
            if (header.protocol == u.mLV2_ATOM__eventTransfer)
            {
                atomPort->addAtomToSequence (0, atom);
                if (atom->type == u.mLV2_ATOM__Object)
                    patchSetHelper->processPatchSet (reinterpret_cast<const LV2_Atom_Object*> (data), [this] (LV2_URID property, float value)
                    {
                        if (auto* param = parameterValues->getParamByUrid (property)) param->setDenormalisedValueWithoutTriggeringUpdate (value, false);
                    });
            }
            else if (header.protocol == u.mLV2_ATOM__atomTransfer) atomPort->replaceBufferWithAtom (atom);
        }
    }

    static const LV2_Atom* asAtom (const void* ptr, std::size_t size)
    {
        if (size < sizeof (LV2_Atom)) return nullptr;
        LV2_Atom header;
        std::memcpy (&header, ptr, sizeof header);
        if (size < header.size + sizeof (LV2_Atom)) return nullptr;
        return static_cast<const LV2_Atom*> (ptr);
    }

    void processPortsAfterRun (kf::midi::Buffer& midi)
    {
        midi.clear();
        for (auto& port : instance->ports.atomPorts) processAtomPort (port, midi);
        if (latencyPort != nullptr) setLatencySamples ((int) latencyPort->currentValue);
    }

    // What the plug-in wrote in an output port: its MIDI out, its own parameters changed, its state changed.
    void processAtomPort (const AtomPort& port, kf::midi::Buffer& midi)
    {
        if (port.header.direction != Direction::output) return;
        const auto* atom = reinterpret_cast<const LV2_Atom*> (port.data());
        if (atom->type != instance->urids.mLV2_ATOM__Sequence) return;
        const auto* sequence = reinterpret_cast<const LV2_Atom_Sequence*> (port.data());
        LV2_ATOM_SEQUENCE_FOREACH (sequence, event)
        {
            // Each event to the window too (if one's open: JUCE's sent them to none too).
            if (const auto listener = uiListener.load (std::memory_order_acquire); listener != 0)
                processorToUi.pushFromAudioThread (listener, { port.header.index, instance->urids.mLV2_ATOM__eventTransfer },
                                                   (uint32_t) (event->body.size + sizeof (LV2_Atom)), &event->body);
            if (event->body.type == instance->urids.mLV2_MIDI__MidiEvent)
                midi.addEvent (event + 1, (int) event->body.size, (int) event->time.frames);
            if (lv2_atom_forge_is_object_type (port.getForge().get(), event->body.type))
                if (reinterpret_cast<const LV2_Atom_Object_Body*> (event + 1)->otype == instance->urids.mLV2_STATE__StateChanged)
                    stateChanged = true;
            patchSetHelper->processPatchSet (event, [this] (LV2_URID property, float value)
            {
                // The plug-in's own value (a window will show itself so, JUCE's words).
                if (auto* param = parameterValues->getParamByUrid (property)) param->setDenormalisedValueWithoutTriggeringUpdate (value, false);
            });
        }
    }
};

//==============================================================================
// The plug-in's window in a view of Kalibre's own (JUCE's LV2 Editor, with its
// ConfiguredEditorComponent and the view it hosted the window in), choice for choice:
// - Made 10 by 10, then the window made in it and the view made its size: the size it
//   asked for while it was made, if more than 10 by 10 each way, else its view's own; told
//   that size back (its ui:resize, if it has it: JUCE's sends its own size back at once).
// - Resizable if it says it can resize itself (ui:resize in its description's extension
//   data) and doesn't say ui:noUserResize; any size, as JUCE's editor's constrainer allows.
// - Resized by Kalibre: the window told its new size (ui:resize), and anything it asks
//   for meanwhile not followed. Resizing itself (asking with ui:resize, or, on the Mac, its
//   view's frame changed): followed, and not told back.
// - Its size counted in the system's pixels, the view's in points: 1 to 1 on the Mac, the
//   window's scale on Linux once it's in one (before then, 1).
// - Once it's first in a window, the size it last asked for (or was made) applied, and then,
//   soon, its scale given (the options interface's set, if it has it: the window's scale
//   times Kalibre's zoom). Zoomed by Kalibre: its scale given at once; not drawn bigger.
// - Its scale given when made: Kalibre's zoom times the window's scale (1 if it's in none
//   yet); the rate as the holder knows it (JUCE's processor's getSampleRate: 0 until a graph
//   gives it one).
// - Made again into the same view when the plug-in is (prepareToPlay): the old one cleaned
//   up first; its zoom then forgotten by what it's told later (JUCE's quirk: the editor's
//   inner part kept its own, from 1 again), though it's made with it.
// - Black where it doesn't cover.
// Not as JUCE's: only the first time it's put in a window counts as its window changing
// (JUCE's counted each window, and each change of the screen's scale), and the desktop's
// own scale is taken as 1 (Kalibre's is).
class Lv2View final : public kf::plugins::PluginView, private LogicalResizeListener
{
public:
    Lv2View (Lv2Instance& o, uint32_t number) : owner (&o), generation (number), canResize (resizableAsJuce())
    {
        owner->activeView = this;
        area().onFirstPlaced = [this] { peerChanged(); };
        createView (*owner->instance);
    }

    ~Lv2View() override
    {
        if (owner != nullptr) owner->viewClosing (this);   // as JUCE's: the plug-in told first, then the window cleaned up
        configured.reset();
    }

    int width() const override { return w; }
    int height() const override { return h; }
    bool resizable() const override { return canResize; }
    void allowed (int&, int&) override {}
    void resize (int width, int height) override { setEditorSize (width, height, false); }
    bool setScale (float s) override
    {
        userScale = s;
        if (configured != nullptr)
        {
            configured->userScale = s;
            configured->sendScaleFactorToPlugin();
        }
        return true;
    }

    uint32_t number() const { return generation; }

    void createView (InstanceWithSupports& in)
    {
        const auto initialScale = userScale * (area().inWindow() ? platformScale() : 1.0f);
        const auto sampleRate = owner->uiSampleRate();
        configured.reset();
        configured = std::make_unique<Configured> (*this, in, initialScale, sampleRate);
        if (area().inWindow()) peerChanged();   // JUCE's parentHierarchyChanged: shown already, so in its window now
        setEditorSize (configured->width, configured->height, true);
        owner->viewCreated (generation);
    }
    void destroyView() { configured.reset(); }

    void pushMessage (MessageHeader header, uint32_t size, const void* buffer)
    {
        if (configured != nullptr) configured->ui->instance.pushMessage (header, size, buffer);
    }
    int idle() { return configured != nullptr ? configured->ui->instance.idle() : 0; }
    void poll()
    {
       #if defined (__linux__)
        if (configured != nullptr) configured->host.poll();
       #endif
    }

    // The plug-in going first (deleted with its window open, its editor not deleted by it).
    void ownerGone()
    {
        configured.reset();
        owner = nullptr;
    }

private:
    // JUCE's ConfiguredEditorComponent: the window made in its view, at the size it asks.
    struct Configured final : public PhysicalResizeListener
    {
        Configured (Lv2View& v, InstanceWithSupports& in, float initialScale, float sampleRate)
            : view (v),
              floatUrid (in.symap->map (LV2_ATOM__Float)),
              scaleFactorUrid (in.symap->map (LV2_UI__scaleFactor)),
              ui (std::make_unique<UiInstanceWithSupports> (*this, static_cast<TouchListener&> (*v.owner), v.owner->uiDescriptor,
                                                            pluginUriAsJuce (lilv_instance_get_uri (in.instance)),
                                                            bundlePathOf (v.owner->uiBundleUri), widgetParent(), in, initialScale, sampleRate)),
              resizeClient (ui->instance.getExtensionData<LV2UI_Resize> (LV2_UI__resize)),
              optionsInterface (ui->instance.getExtensionData<LV2_Options_Interface> (LV2_OPTIONS__interface))
        {
            int bw = ui->features.lastRequestedWidth(), bh = ui->features.lastRequestedHeight();
            if (! (bw > 10 && bh > 10)) ui->instance.getDetectedViewBounds (bw, bh);
            lastPhysicalWidth = bw;
            lastPhysicalHeight = bh;
            int lw = 0, lh = 0;
            view.toLogical (bw, bh, lw, lh);
            setBounds (lw, lh);
            resizingSelf = false;   // the window made: what it asks for from now on is followed
        }

        ~Configured() override
        {
           #if defined (__linux__)
            host.removeClient();   // JUCE's prepareForDestruction: its window out of the host's, before it's deleted
           #endif
        }

        void setBounds (int nw, int nh)
        {
            if (nw == width && nh == height) return;
            width = nw;
            height = nh;
            const Scoped scope (resizingSelf);   // JUCE's resized: its view made this size
           #if defined (__linux__)
            int pw = 0, ph = 0;
            view.toPhysical (width, height, pw, ph);
            host.fit (pw, ph);
           #endif
        }

        // Its new size told the window, unless the window asked for it.
        void updateViewBounds()
        {
            if (resizeFromClient) return;
            if (resizeClient.has_value() && resizeClient->ui_resize != nullptr && ui->instance.getHandle() != nullptr)
            {
                int pw = 0, ph = 0;
                view.toPhysical (width, height, pw, ph);
                resizeClient->ui_resize (ui->instance.getHandle(), pw, ph);
            }
        }

        void viewRequestedResizeInPhysicalPixels (int pw, int ph) override
        {
            if (resizingSelf) return;
            const Scoped scope (resizeFromClient);
            lastPhysicalWidth = pw;
            lastPhysicalHeight = ph;
            int lw = 0, lh = 0;
            view.toLogical (pw, ph, lw, lh);
            view.viewRequestedResizeInLogicalPixels (lw, lh);
        }

        void applyLastRequestedPhysicalSize() { viewRequestedResizeInPhysicalPixels (lastPhysicalWidth, lastPhysicalHeight); }

        void sendScaleFactorToPlugin()
        {
            const float factor = view.platformScale() * userScale;
            const LV2_Options_Option options[] { { LV2_OPTIONS_INSTANCE, 0, scaleFactorUrid, sizeof (float), floatUrid, &factor },
                                                 { LV2_OPTIONS_INSTANCE, 0, 0, 0, 0, nullptr } };
            if (optionsInterface.has_value() && optionsInterface->set != nullptr && ui->instance.getHandle() != nullptr)
                optionsInterface->set (ui->instance.getHandle(), options);
        }

        // Its bundle's folder, as JUCE's File gave it (parsed from its URI, with a slash after).
        static std::string bundlePathOf (const std::string& bundleUri)
        {
            std::string parsed;
            if (char* p = lilv_file_uri_parse (bundleUri.c_str(), nullptr))
            {
                parsed = p;
                lilv_free (p);
            }
            return kf::File::addTrailingSeparator (kf::File (kf::String (parsed)).getFullPathName());
        }

        LV2UI_Widget widgetParent()
        {
           #if defined (__linux__)
            return (LV2UI_Widget) (uintptr_t) host.id();
           #else
            return view.area().handle();
           #endif
        }

        struct Scoped
        {
            explicit Scoped (bool& f) : flag (f), before (f) { flag = true; }
            ~Scoped() { flag = before; }
            bool& flag;
            const bool before;
        };

        Lv2View& view;
        int lastPhysicalWidth = 0, lastPhysicalHeight = 0;
        float userScale = 1.0f;
        int width = 0, height = 0;
        // Set before the window's made (declared before `ui`, which makes it). JUCE's
        // ConfiguredEditorComponent declares its flag after the window, so it's read there
        // before it's set; these are what it reads in practice on each system. On Linux, set:
        // what the window asks for while it's instantiated isn't followed, and it's told its
        // size back at once in createView. On the Mac, clear: followed, and not told back.
       #if defined (__linux__)
        bool resizingSelf = true, resizeFromClient = false;
       #else
        bool resizingSelf = false, resizeFromClient = false;
       #endif
       #if defined (__linux__)
        native::HostWindow host;   // made before the window, which is made in it
       #endif
        const LV2_URID floatUrid, scaleFactorUrid;
        std::unique_ptr<UiInstanceWithSupports> ui;
        const std::optional<LV2UI_Resize> resizeClient;
        const std::optional<LV2_Options_Interface> optionsInterface;
        KF_DECLARE_WEAK_REFERENCEABLE (Configured)
    };

    Lv2Instance* owner;
    const uint32_t generation;
    const bool canResize;
    int w = 10, h = 10;   // as JUCE's editor was made, before its window
    float userScale = 1.0f;
    bool resizeFromHost = false;
    std::unique_ptr<Configured> configured;

    bool resizableAsJuce() const
    {
        const auto& d = owner->uiDescriptor;
        auto* w = owner->w;
        if (! d.hasExtensionData (LV2_UI__resize)) return false;
        for (const char* kind : { LV2_CORE__requiredFeature, LV2_CORE__optionalFeature })
        {
            const Nodes features (lilv_world_find_nodes (w, uri (w, d.get()->URI).get(), uri (w, kind).get(), nullptr));
            bool noUserResize = false;
            forEach (features.get(), [&] (const LilvNode* n) { if (uriOf (n) == LV2_UI__noUserResize) noUserResize = true; });
            if (noUserResize) return false;
        }
        return true;
    }

    // The system's pixels for each point: 1 on the Mac, the window's on Linux once it's in one (JUCE's peer's scale).
    float platformScale() const
    {
       #if defined (__linux__)
        auto& a = const_cast<Lv2View*> (this)->area();
        return a.inWindow() ? a.pixelsPerPoint() : 1.0f;
       #else
        return 1.0f;
       #endif
    }
    void toPhysical (int lw, int lh, int& pw, int& ph) const
    {
        const auto s = platformScale();
        pw = (int) std::lround ((float) lw * s);
        ph = (int) std::lround ((float) lh * s);
    }
    void toLogical (int pw, int ph, int& lw, int& lh) const
    {
        const auto s = platformScale();
        lw = (int) std::lround ((float) pw / s);
        lh = (int) std::lround ((float) ph / s);
    }

    // The editor's own setSize: nothing if it's that size; else its inner part made it, and the
    // window told unless it asked; whoever holds it follows, unless they asked.
    void setEditorSize (int nw, int nh, bool tellHolder)
    {
        if (nw == w && nh == h) return;
        w = nw;
        h = nh;
        {
            const Configured::Scoped scope (resizeFromHost);
            if (configured != nullptr)
            {
                configured->setBounds (w, h);
                configured->updateViewBounds();
            }
        }
        if (tellHolder && onResized) onResized (w, h);
    }

    void viewRequestedResizeInLogicalPixels (int lw, int lh) override
    {
        if (! resizeFromHost) setEditorSize (lw, lh, true);
    }

    // In a window (JUCE's peer changed): the window put in it (Linux), the size it last asked
    // for applied, and its scale given soon.
    void peerChanged()
    {
        if (configured == nullptr) return;
       #if defined (__linux__)
        int pw = 0, ph = 0;
        toPhysical (configured->width, configured->height, pw, ph);
        configured->host.placeIn ((unsigned long) (uintptr_t) area().handle(), pw, ph);
       #endif
        configured->applyLastRequestedPhysicalSize();
        kf::messages::post ([weak = kf::WeakReference<Configured> (configured.get())]
        {
            if (auto* c = weak.get()) c->sendScaleFactorToPlugin();
        });
    }
};

Lv2Instance::~Lv2Instance()
{
    editorClosing();
    if (activeView != nullptr) activeView->ownerGone();
    uiTimer.stopTimer();
    stopTimer();
}

std::unique_ptr<kf::plugins::PluginView> Lv2Instance::openView()
{
    if (! hasWindow() || activeView != nullptr || instance == nullptr || instance->instance == nullptr) return nullptr;
    processorToUi.prepare();
    auto view = std::make_unique<Lv2View> (*this, ++windowsOpened);
    uiTimer.startTimerHz (60);
    return view;
}

void Lv2Instance::prepareToPlay (double sampleRate, int numSamples)
{
    // As JUCE's: the window's plug-in side cleaned up first (it may point into the plug-in),
    // then made again into the same view once the plug-in is.
    if (activeView != nullptr) activeView->destroyView();
    // The plug-in made again: its rate can't be changed any other way. Its state is
    // carried over (as REAPER does it, JUCE's words); not too often, it's slow.
    setRateAndBlockSize (sampleRate, numSamples);
    deactivate();
    const auto mb = getState();
    instance = std::make_unique<InstanceWithSupports> (w, plugin, std::move (instance->symap), std::move (instance->ports), numSamples, sampleRate);
    setStateInformationImpl (mb.data(), mb.size(), Concurrent::no);
    activate();
    if (activeView != nullptr && instance->instance != nullptr) activeView->createView (*instance);
}

// What's changed sent, then everything sent given the window. (JUCE's did each on a timer of
// its own, so which came first in each sixtieth of a second was chance; here, sent then given
// at once, nothing waits a turn.)
void Lv2Instance::uiTick()
{
    postChangedParametersToUi();
    if (activeView == nullptr) return;
    activeView->poll();
    // As JUCE's: none given while the window's idle says it's busy (not 0).
    if (activeView->idle() != 0) return;
    processorToUi.readAllAndClear ([this] (uint32_t listener, MessageHeader header, uint32_t size, const char* data)
    {
        if (activeView != nullptr && listener == activeView->number()) activeView->pushMessage (header, size, data);
    });
}

//==============================================================================
// JUCE's createPluginInstance: the plug-in its URI names, refused for a feature it needs and
// isn't offered or a port of a kind not known; its default state, if it asks for one; made.
std::unique_ptr<Lv2Instance> open (const std::shared_ptr<World>& world, const kf::plugins::Description& desc, double sampleRate, int blockSize, kf::String& error)
{
    if (world == nullptr)
    {
        error = "Unable to locate plugin with the requested URI";
        return nullptr;
    }
    auto* w = world->get();
    const auto* plugin = world->byUri (desc.fileOrIdentifier);
    if (plugin == nullptr)
    {
        error = "Unable to locate plugin with the requested URI";
        return nullptr;
    }
    auto symap = std::make_unique<SymbolMap>();
    {
        const auto available = FeaturesData::getFeatureUris();
        std::vector<kf::String> missing;
        const Nodes required (lilv_plugin_get_required_features (plugin));
        forEach (required.get(), [&] (const LilvNode* n)
        {
            const auto u = uriOf (n);
            if (std::find (available.begin(), available.end(), u) == available.end()) missing.push_back (kf::String (u));
        });
        if (! missing.empty())
        {
            error = "plugin requires missing features: " + kf::join (missing, ", ");
            return nullptr;
        }
    }
    PluginState stateToApply;
    if (lilv_plugin_has_feature (plugin, uri (w, LV2_STATE__loadDefaultState).get()))
    {
        auto map = symap->mapFeature();
        stateToApply = PluginState { lilv_state_new_from_world (w, &map, lilv_plugin_get_uri (plugin)) };
    }
    auto ports = Ports::getPorts (w, plugin, *symap);
    if (! ports.has_value())
    {
        error = "Plugin has ports of an unsupported type";
        return nullptr;
    }
    auto instance = std::make_unique<InstanceWithSupports> (w, plugin, std::move (symap), std::move (*ports), (int32_t) blockSize, sampleRate);
    if (instance->instance == nullptr)
    {
        error = "Plugin was located, but could not be opened";
        return nullptr;
    }
    auto ui = chooseUi (w, plugin);
    return std::make_unique<Lv2Instance> (world, plugin, std::move (instance), world->describe (plugin), presetUrisFor (w, plugin), std::move (stateToApply),
                                          std::move (ui));
}
} // namespace

//==============================================================================
bool chosen()
{
    // Kalibre's own; JUCE's only when a test asks (KALIBRE_JUCE_HOSTING gone, 0199 layer 7, piece 5c).
    if (const auto c = choice().load(); c >= 0) return c == 1;
    return true;
}
void choose (std::optional<bool> own) { choice() = own.has_value() ? (*own ? 1 : 0) : -1; }

std::unique_ptr<DeviceInstance> create (std::shared_ptr<World> world, const kf::plugins::Description& desc, double sampleRate,
                                                   int blockSize, kf::String& error)
{
    auto instance = open (world, desc, sampleRate, blockSize, error);
    if (instance == nullptr) return nullptr;
    auto* made = instance.get();
    auto held = std::make_unique<DeviceInstance> (std::move (instance));
    made->holder = held.get();
    return held;
}

bool isOwn (DeviceInstance& d) { return kfOf<Lv2Instance> (&d) != nullptr; }
} // namespace kal::lv2
