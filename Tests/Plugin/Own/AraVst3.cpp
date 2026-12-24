/*
    Kalibre ARA Test Plugin as a VST3, on VST3's own interfaces and ARA's own
    library (stage 6, 0199 layer 7, piece 4; docs/framework/test-plugins.md),
    as a host has always seen it.

    Its VST3 side: its class IDs (and the ARA main factory's), one stereo bus
    each way, Edit and then Bypass, one program, the same state bytes, the
    same calls back to the host. Its ARA side is ARA_Library's PlugIn
    classes, with its own rules on top: the factory's words, its edit kept in
    an archive (a count, then each modification's ID and gain), and silence
    when it isn't bound.

    What it does: reads each audio source's samples on a thread of its own
    and tells the host; reads the tempo and clicks on each beat; keeps a gain
    for each audio modification (Edit moves them all, on the message thread,
    by a timer every 20 ms); plays its regions itself.
    Tests/App/TestOwnTestPlugins.cpp and TestAra.cpp hold it to the kept
    answers.
*/
#include "Core.h"
#include "RunLoopLinux.h"

#include <pluginterfaces/base/funknown.h>
#include <pluginterfaces/base/ibstream.h>
#include <pluginterfaces/base/ipluginbase.h>
#include <pluginterfaces/gui/iplugview.h>
#include <pluginterfaces/vst/ivstaudioprocessor.h>
#include <pluginterfaces/vst/ivstchannelcontextinfo.h>
#include <pluginterfaces/vst/ivstcomponent.h>
#include <pluginterfaces/vst/ivsteditcontroller.h>
#include <pluginterfaces/vst/ivsthostapplication.h>
#include <pluginterfaces/vst/ivstmessage.h>
#include <pluginterfaces/vst/ivstmidicontrollers.h>
#include <pluginterfaces/vst/ivstparameterchanges.h>
#include <pluginterfaces/vst/ivstprocesscontext.h>
#include <pluginterfaces/vst/ivstremapparamid.h>
#include <pluginterfaces/vst/ivstunits.h>
#include <pluginterfaces/vst/vstspeaker.h>
#include <pluginterfaces/vst/vsttypes.h>

#include <ARA_API/ARAVST3.h>
#include <ARA_Library/PlugIn/ARAPlug.h>
#include <ARA_Library/Utilities/ARASamplePositionConversion.h>

#include <chrono>
#include <condition_variable>
#include <map>
#include <atomic>
#include <mutex>
#include <set>
#include <thread>

using namespace Steinberg;

namespace ARA
{
DEF_CLASS_IID (IMainFactory)
DEF_CLASS_IID (IPlugInEntryPoint)
DEF_CLASS_IID (IPlugInEntryPoint2)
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
// PreSonus's IPlugInViewEmbedding (public domain), which an ARA plug-in's controller offers.
class IPlugInViewEmbedding : public FUnknown
{
public:
    virtual TBool PLUGIN_API isViewEmbeddingSupported() = 0;
    virtual tresult PLUGIN_API setViewIsEmbedded (IPlugView* view, TBool embedded) = 0;
};
const TUID viewEmbeddingIid = INLINE_UID (0xda57e6d1, 0x1f3242d1, 0xad9c1a82, 0xfdb95695);

// ---- its IDs, from its words, its maker's code and its own, in VST3's byte order on each system ----

void makeId (TUID out, uint32_t word0, uint32_t word1)
{
    const uint32_t maker = 'Klbr', code = 'KAra';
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
    TUID component, controller, araFactory, shared;
    Ids()
    {
        makeId (component, 0xABCDEF01, 0x9182FAEB);
        makeId (controller, 0xABCDEF01, 0x1234ABCD);
        makeId (araFactory, 0xABCDEF01, 0xA1B2C3D4);
        makeId (shared, 0x0101ABAB, 0xABCDEF01);   // the shared plug-in's, for handing it over
    }
};
const Ids& ids() { static Ids i; return i; }

bool same (const TUID a, const TUID b) { return std::memcmp (a, b, sizeof (TUID)) == 0; }

void toString128 (Vst::String128 out, const std::string& s)
{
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

constexpr Vst::ParamID programListId = 0x70727374;   // 'prst'
constexpr Vst::ParamID bypassParamId = 0x62797073;   // 'byps'

// ---- a lock for readers and writers: reentrant, a writer may read, a reader that tries never waits ----

class ReadWriteLock
{
public:
    bool tryEnterRead()
    {
        const auto me = std::this_thread::get_id();
        std::lock_guard<std::mutex> g (lock);
        if (auto r = readers.find (me); r != readers.end()) { ++r->second; return true; }
        if (writers + waitingWriters == 0 || (writer == me && writers > 0)) { readers[me] = 1; return true; }
        return false;
    }
    void exitRead()
    {
        std::lock_guard<std::mutex> g (lock);
        if (auto r = readers.find (std::this_thread::get_id()); r != readers.end() && --r->second == 0) readers.erase (r);
        changed.notify_all();
    }
    void enterWrite()
    {
        const auto me = std::this_thread::get_id();
        std::unique_lock<std::mutex> g (lock);
        while (! canWrite (me))
        {
            ++waitingWriters;
            changed.wait (g);
            --waitingWriters;
        }
        writer = me;
        ++writers;
    }
    void exitWrite()
    {
        std::lock_guard<std::mutex> g (lock);
        if (--writers == 0) writer = {};
        changed.notify_all();
    }

private:
    std::mutex lock;
    std::condition_variable changed;
    std::map<std::thread::id, int> readers;
    std::thread::id writer;
    int writers = 0, waitingWriters = 0;

    bool canWrite (std::thread::id me) const
    {
        return (readers.empty() && writers == 0) || me == writer || (readers.size() == 1 && readers.begin()->first == me);
    }
};

struct ScopedWrite
{
    ReadWriteLock& l;
    explicit ScopedWrite (ReadWriteLock& lock) : l (lock) { l.enterWrite(); }
    ~ScopedWrite() { l.exitWrite(); }
};

// ---- a timer on the message thread: no ticks pile up while the thread is busy ----

class Timer
{
public:
    explicit Timer (std::function<void()> f) : tick (std::make_shared<Tick> (std::move (f))) {}
    ~Timer() { stop(); }
    bool running() const { return thread.joinable(); }
    void start (int ms)
    {
        if (running()) return;
        tick->live = true;
        thread = std::thread ([t = tick, ms, &quit = quit, &m = m, &wake = wake]
        {
            std::unique_lock<std::mutex> l (m);
            while (! wake.wait_for (l, std::chrono::milliseconds (ms), [&] { return quit; }))
            {
                if (t->pending.exchange (true)) continue;
                later ([t] { t->pending = false; if (t->live) t->f(); });
            }
        });
    }
    void stop()   // on the message thread: no tick runs after it
    {
        tick->live = false;
        if (! running()) return;
        { std::lock_guard<std::mutex> l (m); quit = true; }
        wake.notify_all();
        thread.join();
        quit = false;
    }

private:
    struct Tick
    {
        std::function<void()> f;
        std::atomic<bool> live { false }, pending { false };
        explicit Tick (std::function<void()> fn) : f (std::move (fn)) {}
    };
    std::shared_ptr<Tick> tick;
    std::thread thread;
    std::mutex m;
    std::condition_variable wake;
    bool quit = false;
};

// ---- the ARA side: AraTestPlugin.cpp's, on ARA_Library's classes ----

// The Edit knob's last move, by any copy in this program: its value and a count
// of moves, in one word, so a document applies only moves made in its lifetime.
std::atomic<std::uint64_t> editMoved { 0 };
std::uint64_t moveOf (float value, std::uint32_t count)
{
    std::uint32_t bits;
    std::memcpy (&bits, &value, sizeof (bits));
    return ((std::uint64_t) count << 32) | bits;
}
float valueOf (std::uint64_t move)
{
    const auto bits = (std::uint32_t) (move & 0xffffffffu);
    float value;
    std::memcpy (&value, &bits, sizeof (value));
    return value;
}

class Modification final : public ARA::PlugIn::AudioModification
{
public:
    using ARA::PlugIn::AudioModification::AudioModification;
    float gain = 0.5f;
};

struct Samples
{
    std::vector<std::vector<float>> channels;
    bool read = false;
};

// The position its playhead gives, from the host's process context.
struct Position
{
    int64 timeInSamples = 0;
    bool playing = false;
};

class Controller;

class Renderer final : public ARA::PlugIn::PlaybackRenderer
{
public:
    Renderer (ARA::PlugIn::DocumentController* dc, Controller& c) : PlaybackRenderer (dc), owner (c) {}
    void prepareToPlay (double r, int channels) { rate = r; outChannels = channels; }
    void processBlock (float* const* buffer, int numChannels, int n, const Position& position) noexcept;

private:
    Controller& owner;
    double rate = 44100.0;
    int outChannels = 2;
};

// The controllers alive, so a job left for later by one gone does nothing.
std::mutex liveLock;
std::set<const void*> live;

// The documents plug-ins still here are joined to, and how many ended before their plug-in
// (kalibreAraDocumentsEndedFirst: ARA allows it; some plug-ins crash).
std::mutex joinedLock;
std::multiset<const void*> joined;
std::atomic<int> endedFirst { 0 };

class Controller final : public ARA::PlugIn::DocumentController
{
public:
    Controller (const ARA::PlugIn::PlugInEntry* entry, const ARA::ARADocumentControllerHostInstance* instance) noexcept
        : DocumentController (entry, instance)
    {
        rememberMessageThread();
        std::lock_guard<std::mutex> g (liveLock);
        live.insert (this);
    }
    ~Controller() override
    {
        timer.stop();
        {
            std::lock_guard<std::mutex> j (joinedLock);
            if (joined.count (toRef (this)) != 0) ++endedFirst;
        }
        std::lock_guard<std::mutex> g (liveLock);
        live.erase (this);
    }

    std::uint64_t applied = editMoved.load();   // moves before it was made aren't its own

    // Read by the renderer while the document isn't being edited.
    std::map<const ARA::PlugIn::AudioSource*, Samples> samples;
    std::map<const ARA::PlugIn::MusicalContext*, std::vector<double>> beats;   // seconds of every beat
    ReadWriteLock lock;

protected:
    void willBeginEditing() noexcept override { lock.enterWrite(); }

    // Heard, and nothing done (the plug-in listens for none).
    void doUpdateMusicalContextContent (ARA::PlugIn::MusicalContext*, const ARA::ARAContentTimeRange*, ARA::ContentUpdateScopes) noexcept override {}
    void doUpdateAudioSourceContent (ARA::PlugIn::AudioSource*, const ARA::ARAContentTimeRange*, ARA::ContentUpdateScopes) noexcept override {}
    void willEnableAudioSourceSamplesAccess (ARA::PlugIn::AudioSource*, bool) noexcept override {}

    void didEndEditing() noexcept override
    {
        // The tempo, read from the host as the edit ends (a callback within the host's call).
        beats.clear();
        for (auto* context : getDocument()->getMusicalContexts())
        {
            ARA::PlugIn::HostContentReader<ARA::kARAContentTypeTempoEntries> tempos (context);
            std::vector<double> at;
            const auto n = tempos.getEventCount();
            for (ARA::ARAInt32 i = 0; i + 1 < n; ++i)
            {
                const auto* a = tempos.getDataPtrForEvent (i);
                const auto* b = tempos.getDataPtrForEvent (i + 1);
                for (double q = std::ceil (a->quarterPosition); q < b->quarterPosition; q += 1.0)
                    at.push_back (a->timePosition + (q - a->quarterPosition) / (b->quarterPosition - a->quarterPosition) * (b->timePosition - a->timePosition));
            }
            beats[context] = std::move (at);
        }
        lock.exitWrite();
        if (! timer.running()) timer.start (20);
    }

    ARA::PlugIn::AudioModification* doCreateAudioModification (ARA::PlugIn::AudioSource* source, ARA::ARAAudioModificationHostRef hostRef,
                                                               const ARA::PlugIn::AudioModification* toClone) noexcept override
    {
        auto* m = new Modification (source, hostRef, toClone);
        if (auto* from = dynamic_cast<const Modification*> (toClone)) m->gain = from->gain;
        return m;
    }

    ARA::PlugIn::PlaybackRenderer* doCreatePlaybackRenderer() noexcept override { return new Renderer (this, *this); }

    // Analysis: on a thread of its own, as Melodyne's; waited for here, so it's
    // done when the host's call returns. The host is told the source's content changed.
    void didEnableAudioSourceSamplesAccess (ARA::PlugIn::AudioSource* source, bool enable) noexcept override
    {
        if (! enable) return;
        Samples got;
        std::thread reader ([&]
        {
            ARA::PlugIn::HostAudioReader host (source);
            const auto count = (int) source->getSampleCount();
            got.channels.assign ((size_t) source->getChannelCount(), std::vector<float> ((size_t) count));
            std::vector<void*> pointers;
            for (auto& c : got.channels) pointers.push_back (c.data());
            got.read = count > 0 && host.readAudioSamples (0, count, pointers.data());
        });
        reader.join();
        {
            ScopedWrite hold (lock);
            samples[source] = std::move (got);
        }
        notifyAudioSourceContentChanged (source, ARA::ContentUpdateScopes::notesAreAffected());   // what it found in them
        // Later, as an analysis finishing would (heard by the host outside any call of its own).
        later ([doc = this, ref = source->getHostRef()]
        {
            {
                std::lock_guard<std::mutex> g (liveLock);
                if (live.count (doc) == 0) return;
            }
            if (auto* controller = doc->getHostModelUpdateController())
                controller->notifyAudioSourceAnalysisProgress (ref, ARA::kARAAnalysisProgressCompleted, 1.0f);
        });
    }

    void willDestroyAudioSource (ARA::PlugIn::AudioSource* source) noexcept override
    {
        ScopedWrite hold (lock);
        samples.erase (source);
    }

    // Read from the host's archive: short reads give 0s, not failure; numbers big-endian
    // (8 bytes), text ended by a 0, a float its 4 bytes.
    bool doRestoreObjectsFromArchive (ARA::PlugIn::HostArchiveReader* reader, const ARA::PlugIn::RestoreObjectsFilter* filter) noexcept override
    {
        const auto size = (int64) reader->getArchiveSize();
        int64 position = 0;
        bool failed = false;
        auto read = [&] (void* to, int64 n) -> int64
        {
            const auto k = std::min (n, size - position);
            if (k > 0 && ! reader->readBytesFromArchive ((ARA::ARASize) position, (ARA::ARASize) k, static_cast<ARA::ARAByte*> (to)))
            {
                failed = true;
                return 0;
            }
            position += std::max<int64> (0, k);
            return std::max<int64> (0, k);
        };
        auto readInt64 = [&]
        {
            uint8_t b[8];
            if (read (b, 8) != 8) return (int64) 0;
            uint64_t v = 0;
            for (int i = 7; i >= 0; --i) v = (v << 8) | b[i];
            return (int64) v;
        };
        auto readFloat = [&]
        {
            uint8_t b[4];
            int32_t i = 0;
            if (read (b, 4) == 4) i = (int32_t) ((uint32_t) b[0] | ((uint32_t) b[1] << 8) | ((uint32_t) b[2] << 16) | ((uint32_t) b[3] << 24));
            float v;
            std::memcpy (&v, &i, 4);
            return v;
        };
        auto readString = [&]
        {
            std::string s;
            for (;;)
            {
                char c = 0;
                read (&c, 1);
                if (c == 0) return s;
                s += c;
            }
        };
        const auto count = readInt64();
        for (int64 i = 0; i < count && ! failed; ++i)
        {
            const auto id = readString();
            const float gain = readFloat();
            if (auto* m = filter->getAudioModificationToRestoreStateWithID<Modification> (id.c_str()))
                m->gain = gain;
        }
        return ! failed;
    }

    // Written to the host's archive: a count (8 bytes), then each modification's ID and gain.
    bool doStoreObjectsToArchive (ARA::PlugIn::HostArchiveWriter* writer, const ARA::PlugIn::StoreObjectsFilter* filter) noexcept override
    {
        int64 position = 0;
        auto write = [&] (const void* d, size_t n)
        {
            if (! writer->writeBytesToArchive ((ARA::ARASize) position, n, static_cast<const ARA::ARAByte*> (d))) return false;
            position += (int64) n;
            return true;
        };
        const auto& mods = filter->getAudioModificationsToStore<Modification>();
        Out count;
        count.int64 ((int64_t) mods.size());
        if (! write (count.bytes.data(), count.bytes.size())) return false;
        for (auto* m : mods)
        {
            Out o;
            o.string (m->getPersistentID());
            if (! write (o.bytes.data(), o.bytes.size())) return false;
            Out g;
            g.real (m->gain);
            if (! write (g.bytes.data(), g.bytes.size())) return false;
        }
        return true;
    }

private:
    Timer timer { [this] { timerCallback(); } };

    void timerCallback()
    {
        const auto move = editMoved.load();
        if (move == applied) return;
        applied = move;
        const float asked = valueOf (move);
        auto* document = getDocument();
        {
            ScopedWrite hold (lock);
            for (auto* source : document->getAudioSources())
                for (auto* m : source->getAudioModifications<Modification>())
                    m->gain = asked;
        }
        for (auto* source : document->getAudioSources())
            for (auto* m : source->getAudioModifications<Modification>())
                notifyAudioModificationContentChanged (m, ARA::ContentUpdateScopes::samplesAreAffected());
    }
};

void Renderer::processBlock (float* const* buffer, int numChannels, int n, const Position& position) noexcept
{
    for (int c = 0; c < numChannels; ++c) std::fill (buffer[c], buffer[c] + n, 0.0f);
    if (! owner.lock.tryEnterRead()) return;
    struct Exit { ReadWriteLock& l; ~Exit() { l.exitRead(); } } exit { owner.lock };
    if (! position.playing) return;
    const auto start = position.timeInSamples;
    // Two spans' overlap: it starts at the later start, and is empty when it ends there.
    for (auto* region : getPlaybackRegions())
    {
        const auto placedStart = ARA::samplePositionAtTime (region->getStartInPlaybackTime(), rate);
        const auto placedEnd = ARA::samplePositionAtTime (region->getEndInPlaybackTime(), rate);
        const auto from = std::max<int64> (start, placedStart);
        const auto to = std::max<int64> (from, std::min<int64> (start + n, placedEnd));
        if (to == from) continue;
        auto* source = region->getAudioModification()->getAudioSource();
        const auto found = owner.samples.find (source);
        if (found == owner.samples.end() || ! found->second.read) continue;
        const auto& got = found->second.channels;
        const float gain = region->getAudioModification<Modification>()->gain;
        const auto offset = region->getStartInAudioModificationSamples() - placedStart;
        for (int c = 0; c < numChannels; ++c)
        {
            const auto& channel = got[(size_t) std::min (c, (int) got.size() - 1)];
            auto* out = buffer[c];
            for (auto s = from; s < to; ++s)
            {
                const auto at = s + offset;
                if (at >= 0 && at < (int64) channel.size()) out[s - start] += gain * channel[(size_t) at];
            }
        }
        // A click on every beat the region covers.
        if (auto* sequence = region->getRegionSequence())
            if (auto beat = owner.beats.find (sequence->getMusicalContext()); beat != owner.beats.end())
                for (double t : beat->second)
                {
                    const auto s = (int64) std::llround (t * rate);
                    if (from <= s && s < to)
                        for (int c = 0; c < numChannels; ++c) buffer[c][s - start] += 0.25f;
                }
    }
}

// Its factory's words, as Kalibre's tests have always had them, ARA 2.0 at most.
class FactoryConfig : public ARA::PlugIn::FactoryConfig
{
public:
    ARA::ARAAPIGeneration getHighestSupportedApiGeneration() const noexcept override { return ARA::kARAAPIGeneration_2_0_Final; }
    const char* getFactoryID() const noexcept override { return "com.kallumshah.kalibre.aratestplugin.arafactory." KT_VERSION; }
    const char* getPlugInName() const noexcept override { return "Kalibre ARA Test Plugin"; }
    const char* getManufacturerName() const noexcept override { return "Kalibre"; }
    const char* getInformationURL() const noexcept override { return "https://github.com/KallumS/Kalibre"; }
    const char* getVersion() const noexcept override { return KT_VERSION; }
    const char* getDocumentArchiveID() const noexcept override { return "com.kallumshah.kalibre.aratestplugin.aradocumentarchive.1"; }
    ARA::PlugIn::DocumentController* createDocumentController (const ARA::PlugIn::PlugInEntry* entry,
                                                               const ARA::ARADocumentControllerHostInstance* instance) const noexcept override
    {
        return new Controller (entry, instance);
    }
};

const ARA::ARAFactory* araFactory() { return ARA::PlugIn::PlugInEntry::getPlugInEntry<FactoryConfig>()->getFactory(); }

class Controller3;

// ---- the plug-in shared by both halves (Edit, then Bypass) and its ARA binding ----

struct Shared final : Com<FUnknown>, ARA::PlugIn::PlugInExtension
{
    std::unique_ptr<Param> edit = realParam ("edit", "Edit", 0.0f, 1.0f, 0.5f);
    std::unique_ptr<Param> bypass = boolParam ("byps", "Bypass", false);
    std::vector<Param*> all;
    std::vector<Vst::ParamID> idOf;
    std::atomic<float> cached[2];
    std::atomic<bool> cachedSet[2];
    std::atomic<Controller3*> controller { nullptr };
    float lastPlayed = 0.5f;   // the knob's first value
    int outChannels = 2;

    Shared()
    {
        all = { edit.get(), bypass.get() };
        idOf = { (Vst::ParamID) (hashCode ("edit") & 0x7fffffff), bypassParamId };
        for (size_t i = 0; i < all.size(); ++i)
        {
            cached[i] = 0;
            cachedSet[i] = false;
            all[i]->changed = [this, i] (Param&, float v) { told ((int) i, v); };
        }
    }

    tresult PLUGIN_API queryInterface (const TUID iid, void** obj) override
    {
        if (same (iid, ids().shared) || same (iid, FUnknown::iid)) { *obj = static_cast<FUnknown*> (this); addRef(); return kResultOk; }
        *obj = nullptr;
        return kNoInterface;
    }

    Param* paramFor (Vst::ParamID id) const
    {
        for (size_t i = 0; i < idOf.size(); ++i) if (idOf[i] == id) return all[i];
        return nullptr;
    }

    void told (int index, float v);

    static void setFromHost (Param& p, float v)
    {
        if (approximatelyEqual (p.getValue(), v)) return;
        InCallback scope;
        p.setValueNotifyingHost (v);
    }

    // AudioProcessorARAExtension's: the renderer told, when bound.
    void prepareToPlay (double rate)
    {
        if (! isBoundToARA()) return;
        if (auto* r = getPlaybackRenderer<Renderer>()) r->prepareToPlay (rate, outChannels);
    }

    // The processor's processBlock: a move of the knob since the last block told to every
    // document, then its regions played, or silence when it isn't bound.
    void processBlock (float* const* buffer, int numChannels, int n, const Position& position)
    {
        if (const float now = edit->value.load(); now != lastPlayed)
        {
            lastPlayed = now;
            const auto was = editMoved.load();
            editMoved = moveOf (now, (std::uint32_t) (was >> 32) + 1);
        }
        if (! isBoundToARA())
        {
            for (int c = 0; c < numChannels; ++c) std::fill (buffer[c], buffer[c] + n, 0.0f);
            return;
        }
        if (auto* r = getPlaybackRenderer<Renderer>()) r->processBlock (buffer, numChannels, n, position);
    }

    std::vector<char> getState() const
    {
        Out o;
        o.real (edit->value.load());
        return o.bytes;
    }
    void setState (const char* data, size_t size)
    {
        if (size >= 4)
        {
            In in (data, size);
            edit->setValueNotifyingHost (edit->convertTo0to1 (in.real()));
        }
    }
};

// ---- the controller ----

struct ParamInfo
{
    Vst::ParameterInfo info {};
    double normalized = 0;
    Param* param = nullptr;
};

class Controller3 final : public Com<Vst::IEditController, Vst::IEditController2, Vst::IConnectionPoint, Vst::IMidiMapping,
                                    Vst::IUnitInfo, Vst::IRemapParamID, Vst::ChannelContext::IInfoListener, IPlugInViewEmbedding>
{
public:
    std::atomic<bool> playing { false };
    bool inSetState = false;

    explicit Controller3 (FUnknown* hostContext) : host (hostContext), hostLoop (hostContext) { if (host != nullptr) host->addRef(); rememberMessageThread(); }
    ~Controller3() override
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
        if (same (iid, Vst::ChannelContext::IInfoListener::iid)) return give (static_cast<Vst::ChannelContext::IInfoListener*> (this));
        if (same (iid, viewEmbeddingIid)) return give (static_cast<IPlugInViewEmbedding*> (this));
        if (same (iid, ids().shared) && shared != nullptr) return give (static_cast<FUnknown*> (shared));
        *obj = nullptr;
        return kNoInterface;
    }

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

    tresult PLUGIN_API connect (Vst::IConnectionPoint* to) override
    {
        if (to == nullptr || shared != nullptr) return kResultFalse;
        if (other == nullptr) { other = to; other->addRef(); }
        if (auto* s = ask<FUnknown> (to, ids().shared)) { install (static_cast<Shared*> (s)); s->release(); }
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
        if (! params.empty()) return;
        for (size_t i = 0; i < shared->all.size(); ++i)
        {
            auto* p = shared->all[i];
            ParamInfo pi;
            pi.param = p;
            pi.info.id = shared->idOf[i];
            pi.info.unitId = Vst::kRootUnitId;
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
    }

    void paramChanged (int index, Vst::ParamID id, double v)
    {
        if (inParameterChangedCallback || inSetState) return;
        if (onMessageThread())
        {
            setParamNormalized (id, v);
            if (handler != nullptr) handler->performEdit (id, v);
        }
        else if (shared != nullptr && index >= 0)
        {
            shared->cached[index] = (float) v;
            shared->cachedSet[index] = true;
        }
    }

    tresult PLUGIN_API setComponentState (IBStream*) override
    {
        if (shared != nullptr)
            for (size_t i = 0; i < shared->idOf.size(); ++i) setParamNormalized (shared->idOf[i], (double) shared->all[i]->getValue());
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
        toString128 (out, p->param->getText ((float) v, 128));
        return kResultTrue;
    }
    tresult PLUGIN_API getParamValueByString (Vst::ParamID id, Vst::TChar* text, Vst::ParamValue& out) override
    {
        auto* p = find (id);
        if (p == nullptr) return kResultFalse;
        out = p->param->getValueForText (fromString128 (text));
        return kResultTrue;
    }
    Vst::ParamValue PLUGIN_API normalizedParamToPlain (Vst::ParamID, Vst::ParamValue v) override { return v; }
    Vst::ParamValue PLUGIN_API plainParamToNormalized (Vst::ParamID, Vst::ParamValue v) override { return v; }
    Vst::ParamValue PLUGIN_API getParamNormalized (Vst::ParamID id) override
    {
        auto* p = find (id);
        return p != nullptr ? p->normalized : 0.0;
    }
    tresult PLUGIN_API setParamNormalized (Vst::ParamID id, Vst::ParamValue v) override
    {
        auto* p = find (id);
        if (p == nullptr) return kResultFalse;
        // The processor's only while it isn't playing.
        v = std::max (0.0, std::min (1.0, v));
        if (! approximatelyEqual (v, p->normalized))
        {
            p->normalized = v;
            if (! playing) Shared::setFromHost (*p->param, (float) v);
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
    IPlugView* PLUGIN_API createView (FIDString) override { return nullptr; }   // it has no window

    tresult PLUGIN_API setKnobMode (Vst::KnobMode) override { return kResultFalse; }
    tresult PLUGIN_API openHelp (TBool) override { return kResultFalse; }
    tresult PLUGIN_API openAboutBox (TBool) override { return kResultFalse; }

    // It takes no MIDI, so no controller is mapped.
    tresult PLUGIN_API getMidiControllerAssignment (int32, int16, Vst::CtrlNumber, Vst::ParamID&) override { return kResultFalse; }

    // IUnitInfo: the top unit, with the program list of one.
    int32 PLUGIN_API getUnitCount() override { return 1; }
    tresult PLUGIN_API getUnitInfo (int32 index, Vst::UnitInfo& info) override
    {
        if (index != 0) return kResultFalse;
        info.id = Vst::kRootUnitId;
        info.parentUnitId = Vst::kNoParentUnitId;
        info.programListId = (Vst::ProgramListID) programListId;
        toString128 (info.name, "Root Unit");
        return kResultTrue;
    }
    int32 PLUGIN_API getProgramListCount() override { return 1; }
    tresult PLUGIN_API getProgramListInfo (int32 index, Vst::ProgramListInfo& info) override
    {
        if (index != 0) { std::memset (&info, 0, sizeof info); return kResultFalse; }
        info.id = (Vst::ProgramListID) programListId;
        info.programCount = 1;
        toString128 (info.name, "Factory Presets");
        return kResultTrue;
    }
    tresult PLUGIN_API getProgramName (Vst::ProgramListID list, int32 i, Vst::String128 name) override
    {
        if (list == (Vst::ProgramListID) programListId && i == 0) { toString128 (name, "Default"); return kResultTrue; }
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

    tresult PLUGIN_API getCompatibleParamID (const TUID, Vst::ParamID, Vst::ParamID&) override { return kResultFalse; }
    tresult PLUGIN_API setChannelContextInfos (Vst::IAttributeList*) override { return kResultOk; }

    // PreSonus's view embedding: only for an instance bound as ARA's editor view.
    TBool PLUGIN_API isViewEmbeddingSupported() override
    {
        return (TBool) (shared != nullptr && shared->isBoundToARA() && shared->getEditorView() != nullptr);
    }
    tresult PLUGIN_API setViewIsEmbedded (IPlugView*, TBool) override { return kResultOk; }

    Shared* shared = nullptr;
    Vst::IComponentHandler* handler = nullptr;

private:
    FUnknown* host = nullptr;
    HostLoopUse hostLoop;   // the host's run loop on Linux (RunLoopLinux.h)
    Vst::IConnectionPoint* other = nullptr;
    std::vector<ParamInfo> params;

    ParamInfo* find (Vst::ParamID id)
    {
        for (auto& p : params) if (p.info.id == id) return &p;
        return nullptr;
    }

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

// ---- the component, with ARA's entry points ----

class Component final : public Com<Vst::IComponent, Vst::IAudioProcessor, Vst::IUnitInfo, Vst::IConnectionPoint, Vst::IProcessContextRequirements,
                                   ARA::IPlugInEntryPoint, ARA::IPlugInEntryPoint2>
{
public:
    explicit Component (FUnknown* hostContext) : host (hostContext), hostLoop (hostContext) { if (host != nullptr) host->addRef(); rememberMessageThread(); }
    const void* document = nullptr;   // joined to
    ~Component() override
    {
        {
            std::lock_guard<std::mutex> j (joinedLock);
            if (const auto it = joined.find (document); it != joined.end()) joined.erase (it);
        }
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
        if (same (iid, ARA::IPlugInEntryPoint::iid)) return give (static_cast<ARA::IPlugInEntryPoint*> (this));
        if (same (iid, ARA::IPlugInEntryPoint2::iid)) return give (static_cast<ARA::IPlugInEntryPoint2*> (this));
        if (same (iid, ids().shared)) return give (static_cast<FUnknown*> (shared));
        *obj = nullptr;
        return kNoInterface;
    }

    tresult PLUGIN_API initialize (FUnknown* context) override
    {
        if (context != nullptr && context != host) { if (host != nullptr) host->release(); host = context; host->addRef(); }
        return kResultTrue;
    }
    tresult PLUGIN_API terminate() override { return kResultTrue; }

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
                if (auto* c = (Controller3*) (intptr_t) value) c->install (shared);
        }
        return kResultTrue;
    }

    // ARA's entry points: the factory, and binding (ARA 2's way; ARA 1's isn't answered).
    const ARA::ARAFactory* PLUGIN_API getFactory() override { return araFactory(); }
    const ARA::ARAPlugInExtensionInstance* PLUGIN_API bindToDocumentController (ARA::ARADocumentControllerRef) override { return nullptr; }
    const ARA::ARAPlugInExtensionInstance* PLUGIN_API bindToDocumentControllerWithRoles (ARA::ARADocumentControllerRef ref, ARA::ARAPlugInInstanceRoleFlags known,
                                                                                         ARA::ARAPlugInInstanceRoleFlags assigned) override
    {
        if (document == nullptr)
        {
            std::lock_guard<std::mutex> j (joinedLock);
            document = ref;
            joined.insert (document);
        }
        return shared->bindToARA (ref, known, assigned);
    }

    tresult PLUGIN_API getControllerClassId (TUID cid) override { std::memcpy (cid, ids().controller, sizeof (TUID)); return kResultTrue; }
    tresult PLUGIN_API setIoMode (Vst::IoMode) override { return kNotImplemented; }
    int32 PLUGIN_API getBusCount (Vst::MediaType type, Vst::BusDirection) override { return type == Vst::kAudio ? 1 : 0; }
    tresult PLUGIN_API getBusInfo (Vst::MediaType type, Vst::BusDirection dir, int32 index, Vst::BusInfo& info) override
    {
        if (type != Vst::kAudio || index != 0) return kResultFalse;
        info.mediaType = Vst::kAudio;
        info.direction = dir;
        info.channelCount = dir == Vst::kInput ? ins : outs;
        toString128 (info.name, dir == Vst::kInput ? "Input" : "Output");
        info.busType = Vst::kMain;
        info.flags = Vst::BusInfo::kDefaultActive;
        return kResultTrue;
    }
    tresult PLUGIN_API getRoutingInfo (Vst::RoutingInfo&, Vst::RoutingInfo&) override { return kNotImplemented; }
    tresult PLUGIN_API activateBus (Vst::MediaType type, Vst::BusDirection dir, int32 index, TBool state) override
    {
        if (type != Vst::kAudio || index != 0) return kResultFalse;
        active[dir == Vst::kInput ? 0 : 1] = state != 0;
        return kResultTrue;
    }
    tresult PLUGIN_API setActive (TBool state) override
    {
        if (state != 0) shared->prepareToPlay (setup.sampleRate > 0 ? setup.sampleRate : rate);   // releasing: its renderer keeps nothing to free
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

    // The layouts it takes: its output stereo or mono (the input as the host asks).
    tresult PLUGIN_API setBusArrangements (Vst::SpeakerArrangement* inArr, int32 nIns, Vst::SpeakerArrangement* outArr, int32 nOuts) override
    {
        if (nIns > 1 || nOuts > 1) return kResultFalse;
        auto channels = [] (Vst::SpeakerArrangement a) { return Vst::SpeakerArr::getChannelCount (a); };
        const int newIns = nIns == 1 ? channels (inArr[0]) : 0, newOuts = nOuts == 1 ? channels (outArr[0]) : 0;
        if (nOuts == 1 && outArr[0] != Vst::SpeakerArr::kStereo && outArr[0] != Vst::SpeakerArr::kMono) return kResultFalse;
        if (nOuts == 0) return kResultFalse;
        ins = newIns;
        outs = newOuts;
        shared->outChannels = outs;
        return kResultTrue;
    }
    tresult PLUGIN_API getBusArrangement (Vst::BusDirection dir, int32 index, Vst::SpeakerArrangement& a) override
    {
        if (index != 0) return kResultFalse;
        const int n = dir == Vst::kInput ? ins : outs;
        a = n == 1 ? Vst::SpeakerArr::kMono : n == 2 ? Vst::SpeakerArr::kStereo : Vst::SpeakerArr::kEmpty;
        return kResultTrue;
    }
    tresult PLUGIN_API canProcessSampleSize (int32 size) override { return size == Vst::kSample32 ? kResultTrue : kResultFalse; }
    uint32 PLUGIN_API getLatencySamples() override { return 0; }
    tresult PLUGIN_API setupProcessing (Vst::ProcessSetup& s) override
    {
        if (canProcessSampleSize (s.symbolicSampleSize) != kResultTrue) return kResultFalse;
        setup = s;
        rate = s.sampleRate;
        return kResultTrue;
    }
    tresult PLUGIN_API setProcessing (TBool) override { return kResultTrue; }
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
        Position position;
        if (data.processContext != nullptr)
        {
            position.timeInSamples = data.processContext->projectTimeSamples;
            position.playing = (data.processContext->state & Vst::ProcessContext::kPlaying) != 0;
        }
        if (c != nullptr) c->playing = position.playing;

        if (data.inputParameterChanges != nullptr)
        {
            auto& changes = *data.inputParameterChanges;
            for (int32 i = 0; i < changes.getParameterCount(); ++i)
                if (auto* q = changes.getParameterData (i))
                {
                    int32 at = 0;
                    Vst::ParamValue v = 0;
                    if (q->getPointCount() > 0 && q->getPoint (q->getPointCount() - 1, at, v) == kResultTrue)
                        if (auto* p = shared->paramFor (q->getParameterId())) Shared::setFromHost (*p, (float) v);
                }
        }
        if (data.numSamples != 0 || data.numInputs != 0 || data.numOutputs != 0) audio (data, position);

        if (auto* changes = data.outputParameterChanges)
            for (size_t i = 0; i < shared->all.size(); ++i)
                if (shared->cachedSet[i].exchange (false))
                {
                    int32 q = 0, point = 0;
                    if (auto* queue = changes->addParameterData (shared->idOf[i], q)) queue->addPoint (0, shared->cached[i].load(), point);
                }
        return kResultTrue;
    }

    int32 PLUGIN_API getUnitCount() override { return 1; }
    tresult PLUGIN_API getUnitInfo (int32 i, Vst::UnitInfo& info) override { auto* c = controller(); return c != nullptr ? c->getUnitInfo (i, info) : kResultFalse; }
    int32 PLUGIN_API getProgramListCount() override { return 1; }
    tresult PLUGIN_API getProgramListInfo (int32 i, Vst::ProgramListInfo& info) override { auto* c = controller(); return c != nullptr ? c->getProgramListInfo (i, info) : kResultFalse; }
    tresult PLUGIN_API getProgramName (Vst::ProgramListID l, int32 i, Vst::String128 n) override { auto* c = controller(); return c != nullptr ? c->getProgramName (l, i, n) : kResultFalse; }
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
    double rate = 0;
    int ins = 2, outs = 2;
    bool active[2] = { false, false };
    std::vector<std::vector<float>> scratch;
    std::vector<float*> pointers;

    Controller3* controller() const { return shared->controller.load(); }

    // The plug-in's state (its knob), then a tree of its own holding Bypass, its size and a word ("JUCEPrivateData", as songs saved with it hold).
    std::vector<char> getStateInformation() const
    {
        auto bytes = shared->getState();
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
        if (size > 0) shared->setState (data, size);
        flag = was;
    }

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

    // The host's buses taken: those up to the first with channels but no pointers; refused
    // when there are more than the plug-in's, a bus that's on has too few channels or none,
    // or one that's on is left out. Refused inputs are silence; refused outputs are cleared
    // after the block is processed.
    static int32 validBuses (Vst::AudioBusBuffers* buses, int32 count)
    {
        if (buses == nullptr) return 0;
        for (int32 i = 0; i < count; ++i)
            if (buses[i].channelBuffers32 == nullptr && buses[i].numChannels > 0) return i;
        return count;
    }
    bool usable (Vst::AudioBusBuffers* buses, int32 count, bool input) const
    {
        if (count > 1) return false;
        const bool on = active[input ? 0 : 1];
        if (count == 0) return ! on;
        const int expected = input ? ins : outs;
        const int actual = buses[0].numChannels;
        bool anyNull = false;
        for (int c = 0; c < std::min (expected, actual); ++c) anyNull = anyNull || buses[0].channelBuffers32[c] == nullptr;
        const bool countUsable = input ? expected <= actual : actual <= expected;
        return ! (on && (anyNull || ! countUsable));
    }

    void audio (Vst::ProcessData& data, const Position& position)
    {
        const int n = data.numSamples;
        const int total = std::max (ins, outs);
        if ((int) scratch.size() < total) scratch.resize ((size_t) total);
        pointers.assign ((size_t) total, nullptr);
        for (int c = 0; c < total; ++c)
        {
            auto& s = scratch[(size_t) c];
            if ((int) s.size() < n) s.resize ((size_t) n);
            std::fill (s.begin(), s.begin() + n, 0.0f);
            pointers[(size_t) c] = s.data();
        }
        const auto vstIns = validBuses (data.inputs, data.numInputs);
        if (usable (data.inputs, vstIns, true) && vstIns == 1 && active[0])
            for (int c = 0; c < std::min (ins, (int) data.inputs[0].numChannels); ++c)
                std::memcpy (pointers[(size_t) c], data.inputs[0].channelBuffers32[c], (size_t) n * sizeof (float));
        if (shared->bypass->getValue() >= 0.5f)
            for (int c = ins; c < outs; ++c) std::fill (pointers[(size_t) c], pointers[(size_t) c] + n, 0.0f);   // the rest of the outputs cleared
        else shared->processBlock (pointers.data(), total, n, position);
        const auto vstOuts = validBuses (data.outputs, data.numOutputs);
        if (usable (data.outputs, vstOuts, false))
        {
            if (vstOuts == 1 && active[1])
                for (int c = 0; c < (int) data.outputs[0].numChannels; ++c)
                    std::memcpy (data.outputs[0].channelBuffers32[c], pointers[(size_t) c], (size_t) n * sizeof (float));
        }
        else
            for (int b = 0; b < vstOuts; ++b)
                for (int c = 0; c < (int) data.outputs[b].numChannels; ++c)
                    if (auto* to = data.outputs[b].channelBuffers32[c]) std::fill (to, to + n, 0.0f);
    }
};

// ---- the ARA main factory class ----

class MainFactory final : public Com<ARA::IMainFactory>
{
public:
    tresult PLUGIN_API queryInterface (const TUID iid, void** obj) override
    {
        if (same (iid, ARA::IMainFactory::iid) || same (iid, FUnknown::iid) || same (iid, ids().araFactory))
        { *obj = static_cast<ARA::IMainFactory*> (this); addRef(); return kResultOk; }
        *obj = nullptr;
        return kNoInterface;
    }
    const ARA::ARAFactory* PLUGIN_API getFactory() override { return araFactory(); }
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
        *info = PFactoryInfo ("Kalibre", "https://github.com/KallumS/Kalibre", "", PFactoryInfo::kUnicode);
        return kResultOk;
    }
    int32 PLUGIN_API countClasses() override { return 3; }
    static const char* categoryOf (int32 i) { return i == 0 ? kVstAudioEffectClass : i == 1 ? kVstComponentControllerClass : kARAMainFactoryClass; }
    static const char* cidOf (int32 i) { return i == 0 ? ids().component : i == 1 ? ids().controller : ids().araFactory; }
    tresult PLUGIN_API getClassInfo (int32 i, PClassInfo* info) override
    {
        if (i < 0 || i > 2) return kInvalidArgument;
        *info = PClassInfo (cidOf (i), PClassInfo::kManyInstances, categoryOf (i), "Kalibre ARA Test Plugin");
        return kResultOk;
    }
    tresult PLUGIN_API getClassInfo2 (int32 i, PClassInfo2* info) override
    {
        if (i < 0 || i > 2) return kInvalidArgument;
        *info = PClassInfo2 (cidOf (i), PClassInfo::kManyInstances, categoryOf (i), "Kalibre ARA Test Plugin", 0, "Fx", "Kalibre", KT_VERSION, kVstVersionString);
        return kResultOk;
    }
    tresult PLUGIN_API getClassInfoUnicode (int32 i, PClassInfoW* info) override
    {
        if (i < 0 || i > 2) return kInvalidArgument;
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
        else if (same (cid, ids().controller)) made = static_cast<Vst::IEditController*> (new Controller3 (host));
        else if (same (cid, ids().araFactory)) made = static_cast<ARA::IMainFactory*> (new MainFactory());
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

KT_EXPORT int kalibreAraDocumentsEndedFirst() { return kaltest::endedFirst; }
KT_EXPORT IPluginFactory* PLUGIN_API GetPluginFactory()
{
    static kaltest::Factory* factory = new kaltest::Factory();
    factory->addRef();
    return factory;
}

#if defined (__APPLE__)
KT_EXPORT bool bundleEntry (void*) { return true; }
KT_EXPORT bool bundleExit() { return true; }
#elif defined (_WIN32)
KT_EXPORT bool InitDll() { return true; }
KT_EXPORT bool ExitDll() { return true; }
#else
KT_EXPORT bool ModuleEntry (void*) { return true; }
KT_EXPORT bool ModuleExit() { return true; }
#endif
