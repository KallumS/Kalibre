#include "Threads.h"
#include "Denormals.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "Locks.h"
#include "System.h"
#include "Clock.h"
#include "Maths.h"
#include "ParallelGraph.h"
#include "Messages.h"
#include "Graph.h"
#include "Apart.h"
#include "Events.h"
#include "AudioBuffer.h"

#include <algorithm>
#include <bit>
#include <map>
#include <tuple>
#include <set>
#include <thread>

#if KF_MAC
 #include <sys/sysctl.h>
 #include <os/workgroup.h>
#endif
#if defined (_MSC_VER)
 #include <intrin.h>
#endif

namespace kal
{
using IOProc = GraphEnd;
using int64 = std::int64_t;
using uint32 = std::uint32_t;

kf::String GraphEnd::getName() const
{
    // The ends' names, as songs and the plug-in list have them.
    switch (type)
    {
        case audioInputNode:  return "Audio Input";
        case audioOutputNode: return "Audio Output";
        case midiInputNode:   return "MIDI Input";
        case midiOutputNode:  return "MIDI Output";
    }
    return {};
}

namespace
{
inline void pause()
{
   #if defined (_MSC_VER) && (defined (_M_X64) || defined (_M_IX86))
    _mm_pause();
   #elif defined (_MSC_VER) && defined (_M_ARM64)
    __yield();
   #elif defined (__aarch64__) || defined (__arm64__)
    __asm__ __volatile__ ("yield");
   #elif defined (__x86_64__) || defined (__i386__)
    __builtin_ia32_pause();
   #endif
}
} // namespace

//==============================================================================
struct ParallelGraph::Plan
{
    enum Kind { Processor, AudioIn, AudioOut, MidiIn, MidiOut };

    struct Input { int src = 0, srcChannel = 0, channel = 0, line = -1; };

    struct Item
    {
        Node::Ptr node;
        DeviceInstance* proc = nullptr;         // played straight on Kalibre's buffers (0199)
        Kind kind = Processor;
        int ins = 0, outs = 0, chans = 0;
        bool producesMidi = false;
        std::vector<Input> audio;               // sorted by the channel they arrive on
        std::vector<int> channelEnd;            // per channel: where its inputs end in `audio`
        std::vector<double> sum;                // where several meet on a channel: added at 64 bits
        std::vector<int> midiFrom, next;
        int indegree = 0;
        // Kalibre's own buffers (0199, layer 3): its sound, and its MIDI as timed bytes.
        kf::audio::Buffer<float> buffer, view;  // `view`: the block's length of `buffer`, handed to it
        kf::midi::Buffer midi;
        int midiRoom = 0;                       // the bytes `midi` was made with
        std::vector<float*> ptrs;
        // What this block left on each channel (0203): whether it's only silence, and for how many
        // samples every bit is zero, so clearing it again can be passed over.
        std::vector<std::uint8_t> quiet;
        std::vector<int> zeroFor;
        int leftOut = 0;                        // its inputs that brought only silence, so weren't added
    };

    // A connection made later by plug-in delay compensation: a ring as long as the delay.
    struct Line
    {
        std::vector<float> ring, out;
        size_t pos = 0;
        size_t zeros = 0;                       // how many samples of silence went in last, to the ring's length
        // The connection it's on: a newer plan takes on what a line on the same one holds.
        uint32 src = 0, dst = 0;
        int srcChannel = 0, dstChannel = 0;
        bool same (const Line& o) const { return src == o.src && dst == o.dst && srcChannel == o.srcChannel && dstChannel == o.dstChannel && ring.size() == o.ring.size(); }
        // `quiet`: what comes in is only silence. Null when what goes out is too: the ring
        // holds nothing else, so there's nothing to move (0203).
        const float* run (const float* in, int n, bool quiet)
        {
            const size_t d = ring.size();
            if (quiet && zeros >= d) return nullptr;
            zeros = quiet ? kf::smallest (d, zeros + (size_t) n) : 0;
            for (int i = 0; i < n; ++i)
            {
                out[(size_t) i] = ring[pos];
                ring[pos] = in[i];
                if (++pos == d) pos = 0;
            }
            return out.data();
        }
    };

    double rate = 0;
    int block = 0, version = 0, latency = -1;
    std::vector<Item> items;
    std::vector<Line> lines;
    std::vector<int> roots;
    std::unique_ptr<std::atomic<int>[]> pending, slots;
    std::atomic<int> head { 0 }, tail { 0 }, remaining { 0 };
    // Helpers with nothing to do sleep here rather than spin (0142): `signal` moves on
    // when a node is ready and when the block is done; `parked` says whether anyone's asleep.
    std::atomic<int> signal { 0 }, parked { 0 };
    kf::audio::Buffer<float> out;

    // Set by the audio thread for each block, before anyone works on it.
    const kf::audio::Buffer<float>* graphIn = nullptr;   // Kalibre's own (0199, layer 3)
    const kf::midi::Buffer* graphMidi = nullptr;
    const kf::audio::PlayHead* playHead = nullptr;
    int numSamples = 0;

    // Kalibre's own graph: the plan before, whose delay lines this one takes on at its
    // first block (pairs: this plan's line, that plan's), and whether it has played yet.
    Plan* previous = nullptr;
    std::vector<std::pair<int, int>> carry;
    std::atomic<bool> played { false };

    // The audio thread, at this plan's first block: what the lines before held, carried on.
    void takeOnLines()
    {
        if (played.load (std::memory_order_acquire)) return;
        if (previous != nullptr)
            for (auto [mine, theirs] : carry)
            {
                auto& to = lines[(size_t) mine];
                const auto& from = previous->lines[(size_t) theirs];
                std::copy (from.ring.begin(), from.ring.end(), to.ring.begin());
                to.pos = from.pos;
                to.zeros = from.zeros;
            }
        played.store (true, std::memory_order_release);
    }

    void push (int i)
    {
        const int t = tail.fetch_add (1, std::memory_order_seq_cst);
        slots[(size_t) t].store (i, std::memory_order_release);
        // A helper asleep is woken for it (see `park`: it announces itself, then looks again).
        std::atomic_thread_fence (std::memory_order_seq_cst);
        if (parked.load (std::memory_order_seq_cst) > 0) wake (false);
    }

    void wake (bool all)
    {
        signal.fetch_add (1, std::memory_order_seq_cst);
        if (all) signal.notify_all(); else signal.notify_one();
    }

    // A helper with nothing to do sleeps until a node is ready or the block is done.
    // It says it's asleep before it looks a last time, so a node pushed meanwhile wakes it.
    void park()
    {
        const int s = signal.load (std::memory_order_seq_cst);
        parked.fetch_add (1, std::memory_order_seq_cst);
        std::atomic_thread_fence (std::memory_order_seq_cst);
        if (remaining.load (std::memory_order_seq_cst) > 0 && head.load (std::memory_order_seq_cst) >= tail.load (std::memory_order_seq_cst))
            signal.wait (s, std::memory_order_seq_cst);
        parked.fetch_sub (1, std::memory_order_seq_cst);
    }

    int pop()
    {
        for (;;)
        {
            int h = head.load (std::memory_order_acquire);
            if (h >= tail.load (std::memory_order_acquire)) return -1;
            if (head.compare_exchange_weak (h, h + 1, std::memory_order_acq_rel))
            {
                int v;
                while ((v = slots[(size_t) h].load (std::memory_order_acquire)) < 0) pause();
                return v;
            }
        }
    }

    void reset()
    {
        for (size_t i = 0; i < items.size(); ++i)
        {
            pending[i].store (items[i].indegree, std::memory_order_relaxed);
            slots[i].store (-1, std::memory_order_relaxed);
        }
        head.store (0, std::memory_order_relaxed);
        tail.store (0, std::memory_order_relaxed);
        remaining.store ((int) items.size(), std::memory_order_relaxed);
        audioWaits.store (false, std::memory_order_relaxed);
        for (int r : roots) push (r);
    }

    // MIDI added only within the room the buffer was made with (layer 5): what doesn't
    // fit is left out and counted, never made room for here, on the audio thread.
    std::atomic<int>* dropped = nullptr;
    template <typename From>
    void addWithin (kf::midi::Buffer& to, int room, const From& from)
    {
        for (const auto m : from)
        {
            if ((int) to.bytes().size() + (int) kf::events::bytesPerMessage ((size_t) m.numBytes) > room)
            {
                if (dropped != nullptr) dropped->fetch_add (1, std::memory_order_relaxed);
                continue;
            }
            to.addEvent (m.data, m.numBytes, m.samplePosition);
        }
    }

    // A node, then the one it makes ready, and so on: a track from its source to its fader
    // on one thread, its sound still in that core's memory (0203). A helper hands the rest to
    // the audio thread when that has nothing to do: it waits awake, so a helper going on
    // alone would keep two cores busy for one's work (0142).
    void runChain (int index, bool helper)
    {
        int played = 0;
        while (index >= 0)
        {
            index = run (index);
            ++played;
            if (index >= 0 && helper && audioWaits.load (std::memory_order_relaxed)) { push (index); break; }
        }
        finished (played);
    }

    // So many parts played, told once for a whole track: every thread counts on the same number,
    // and each telling makes the others wait for it.
    void finished (int parts)
    {
        // The last of the block: every helper asleep wakes, to go back to waiting for the next.
        if (remaining.fetch_sub (parts, std::memory_order_seq_cst) == parts) wake (true);
    }
    std::atomic<bool> audioWaits { false };   // the audio thread found nothing ready

    // One node, its inputs gathered first. Of what it makes ready, the first is given back for
    // the same thread to play next; the rest go in the queue for whoever's free.
    int run (int index)
    {
        auto& it = items[(size_t) index];
        const int n = numSamples;
        if (it.kind == AudioIn)
        {
            for (int ch = 0; ch < it.chans; ++ch)
            {
                if (ch < graphIn->getNumChannels()) kf::audio::vec::copy (it.ptrs[(size_t) ch], graphIn->getReadPointer (ch), n);
                else kf::audio::vec::clear (it.ptrs[(size_t) ch], n);
            }
        }
        else
        {
            // Every point where signals meet sums them at 64 bits (the audio engine's
            // document), so mixing at any one point is neutral: one signal arrives
            // unchanged, and a signal and its inverse cancel exactly however many meet.
            // One that brings only silence is left out (0203): of hundreds of tracks, most
            // are silent at any moment.
            size_t k = 0;
            it.leftOut = 0;
            for (int ch = 0; ch < it.chans; ++ch)
            {
                auto* dest = it.ptrs[(size_t) ch];
                const size_t end = (size_t) it.channelEnd[(size_t) ch];
                // The next that's heard, or null when no more are.
                auto next = [&]() -> const float*
                {
                    while (k < end)
                    {
                        const auto& in = it.audio[k++];
                        const auto& src = items[(size_t) in.src];
                        const bool quiet = src.quiet[(size_t) in.srcChannel] != 0;
                        const float* from = src.buffer.getReadPointer (in.srcChannel);
                        from = in.line >= 0 ? lines[(size_t) in.line].run (from, n, quiet) : quiet ? nullptr : from;
                        if (from != nullptr) return from;
                        ++it.leftOut;
                    }
                    return nullptr;
                };
                const float* a = next();
                if (a == nullptr) { if (it.zeroFor[(size_t) ch] < n) kf::audio::vec::clear (dest, n); continue; }
                const float* b = next();
                if (b == nullptr) { kf::audio::vec::copy (dest, a, n); continue; }
                double* acc = it.sum.data();
                for (int i = 0; i < n; ++i) acc[i] = (double) a[i] + (double) b[i];
                while ((b = next()) != nullptr)
                    for (int i = 0; i < n; ++i) acc[i] += (double) b[i];
                for (int i = 0; i < n; ++i) dest[i] = (float) acc[i];
            }
        }
        it.midi.clear();
        for (int src : it.midiFrom) addWithin (it.midi, it.midiRoom, items[(size_t) src].midi);

        switch (it.kind)
        {
            case MidiIn:  addWithin (it.midi, it.midiRoom, *graphMidi); break;
            case AudioOut:
                for (int ch = kf::smallest (out.getNumChannels(), it.chans); --ch >= 0;)
                    kf::audio::vec::add (out.getWritePointer (ch), it.ptrs[(size_t) ch], n);
                break;
            case Processor:
            {
                auto& p = *it.proc;
                p.setPlayHead (playHead);
                // A MIDI-only plug-in gets a buffer of no channels.
                static float* const none[1] {};
                const int chans = it.ins == 0 && it.outs == 0 ? 0 : it.chans;
                // Kalibre's own device (0199, layer 3; the only kind since layer 7, piece 5c):
                // its buffers handed straight on.
                it.view.setDataToReferTo (chans > 0 ? it.ptrs.data() : none, chans, n);
                if (p.isSuspended()) it.view.clear();
                else
                {
                    const int roomWas = midiRoomHere;
                    midiRoomHere = it.midiRoom;   // what it may add to its MIDI (layer 5)
                    if (it.node->isBypassed() && p.getBypassParameter() == nullptr) p.processBlockBypassed (it.view, it.midi);
                    else p.processBlock (it.view, it.midi);
                    midiRoomHere = roomWas;
                }
                if (! it.producesMidi) it.midi.clear();
                break;
            }
            case AudioIn: case MidiOut: break;
        }
        if (it.kind == AudioIn || it.kind == AudioOut || it.kind == MidiOut) it.midi.clear();

        for (int ch = 0; ch < it.chans; ++ch)
        {
            // Every bit of the channel gathered: none but signs set is silence. Sound shows in the first few.
            const float* x = it.ptrs[(size_t) ch];
            std::uint32_t bits = 0;
            for (int i = 0; i < n && (bits & 0x7fffffffu) == 0;)
                for (const int to = kf::smallest (n, i + 32); i < to; ++i) bits |= std::bit_cast<std::uint32_t> (x[i]);
            it.quiet[(size_t) ch] = (bits & 0x7fffffffu) == 0;
            it.zeroFor[(size_t) ch] = bits == 0 ? n : 0;
        }

        int mine = -1;
        for (int next : it.next)
            if (items[(size_t) next].indegree == 1 || pending[(size_t) next].fetch_sub (1, std::memory_order_acq_rel) == 1)
            {
                if (mine < 0) mine = next;
                else push (next);
            }
        return mine;
    }
};

//==============================================================================
class ParallelGraph::Worker : public kf::Thread
{
public:
    // `started`: the generation when it was made. A worker that begins after
    // a stop has already counted up sees the count moved on, and stops; one
    // that read the count only once it began would wait for ever (run 149).
    Worker (ParallelGraph& g, int i, std::uint32_t started)
        : kf::Thread ("Kalibre audio " + kf::String (i)), owner (g), index (i), seen (started) {}
    ~Worker() override { stopThread (-1); }

    void run() override
    {
        // Very quiet numbers (a reverb's tail dying away) kept from slowing the plug-ins down (0142).
        const kf::audio::ScopedNoDenormals noDenormals;
        Membership membership;
        int joined = -1;
        for (;;)
        {
            if (owner.quitting.load() || threadShouldExit()) break;
            owner.generation.wait (seen);
            seen = owner.generation.load();
            if (owner.quitting.load() || threadShouldExit()) break;
            // The device's workgroup, joined again when it changes (a new device).
            if (const int v = owner.workgroupVersion.load(); v != joined)
            {
                joined = v;
                membership.leave();
                std::lock_guard<std::mutex> l (owner.workgroupLock);
                membership.join (owner.workgroup);
            }
            owner.active.fetch_add (1);
            if (owner.open.load())
                if (auto* p = owner.job.load()) owner.work (*p, p->numSamples, index);
            owner.active.fetch_sub (1);
        }
    }

private:
    ParallelGraph& owner;
    const int index;
    std::uint32_t seen;

    // This thread in the device's audio workgroup (the Mac's os_workgroup): macOS schedules it as audio, on the performance cores.
    struct Membership
    {
        std::shared_ptr<void> group;
       #if KF_MAC
        os_workgroup_join_token_s token {};
       #endif
        void join (const std::shared_ptr<void>& wg)
        {
           #if KF_MAC
            if (wg == nullptr) return;
            if (__builtin_available (macOS 11.0, *))
                if (os_workgroup_join (static_cast<os_workgroup_t> (wg.get()), &token) == 0) group = wg;
           #else
            (void) wg;
           #endif
        }
        void leave()
        {
           #if KF_MAC
            if (group != nullptr)
                if (__builtin_available (macOS 11.0, *)) os_workgroup_leave (static_cast<os_workgroup_t> (group.get()), &token);
           #endif
            group = nullptr;
        }
        ~Membership() { leave(); }
    };
};

//==============================================================================
int ParallelGraph::quietInLastBlock() const
{
    int out = 0;
    if (const auto* p = current.load()) for (auto& it : p->items) out += it.leftOut;
    return out;
}

int ParallelGraph::coresToUse()
{
    int cores = 0;
   #if KF_MAC
    // The performance cores: the efficiency ones are too slow for audio.
    int perf = 0;
    size_t size = sizeof (perf);
    if (sysctlbyname ("hw.perflevel0.physicalcpu", &perf, &size, nullptr, 0) == 0) cores = perf;
   #endif
    if (cores <= 0) cores = kf::system::numPhysicalCpus();
    return kf::limit (1, 12, cores);
}

ParallelGraph::ParallelGraph()
{
    startTimerHz (10);
}

//==============================================================================
// Each node is prepared here, at a set moment: when a
// change asks for an update now (`sync`, on the message thread), when the settings
// change, or when the plan is next made.
ParallelGraph::Node::Ptr ParallelGraph::addNode (std::unique_ptr<DeviceInstance> p, std::optional<NodeID> id, UpdateKind kind)
{
    if (p == nullptr) return {};
    // The next id after the last, unless one is asked for (and free).
    const NodeID next = id.value_or (NodeID { lastId + 1 });
    if (parts.count (next.uid)) return {};
    lastId = kf::largest (lastId, next.uid);
    auto node = std::make_shared<Node> (next, std::move (p));
    parts[node->nodeID.uid] = node;
    topologyChanged (kind);
    return node;
}

ParallelGraph::Node::Ptr ParallelGraph::removeNode (NodeID id, UpdateKind kind)
{
    const auto it = parts.find (id.uid);
    if (it == parts.end()) return {};
    Node::Ptr node = it->second;
    parts.erase (it);
    // Its connections go with it.
    for (auto c = connections.begin(); c != connections.end();)
        c = c->source.nodeID == id || c->destination.nodeID == id ? connections.erase (c) : std::next (c);
    topologyChanged (kind);
    return node;
}

// A part's channels: an end's are the graph's own, any other's its device's.
int ParallelGraph::insOf (const Node& n) const
{
    if (auto* e = n.end()) return e->getType() == IOProc::audioOutputNode ? getTotalNumOutputChannels() : 0;
    return n.getProcessor()->getTotalNumInputChannels();
}

int ParallelGraph::outsOf (const Node& n) const
{
    if (auto* e = n.end()) return e->getType() == IOProc::audioInputNode ? getTotalNumInputChannels() : 0;
    return n.getProcessor()->getTotalNumOutputChannels();
}

// A connection is allowed between two different parts there, on channels each has,
// audio to audio or MIDI to MIDI (a part that makes MIDI to one that takes it).
bool ParallelGraph::legal (const Connection& c) const
{
    const auto* source = getNodeForId (c.source.nodeID);
    const auto* dest = getNodeForId (c.destination.nodeID);
    const int sc = c.source.channelIndex, dc = c.destination.channelIndex;
    const bool sourceMidi = sc == midiChannelIndex, destMidi = dc == midiChannelIndex;
    return sc >= 0 && dc >= 0 && source != dest && sourceMidi == destMidi && source != nullptr && dest != nullptr
        && (sourceMidi ? source->getProcessor()->producesMidi() : sc < outsOf (*source))
        && (destMidi ? dest->getProcessor()->acceptsMidi() : dc < insOf (*dest));
}

bool ParallelGraph::addConnection (const Connection& c, UpdateKind kind)
{
    const bool done = legal (c) && connections.insert (c).second;
    if (done) topologyChanged (kind);
    return done;
}

bool ParallelGraph::removeConnection (const Connection& c, UpdateKind kind)
{
    const bool done = connections.erase (c) == 1;
    if (done) topologyChanged (kind);
    return done;
}

bool ParallelGraph::disconnectNode (NodeID id, UpdateKind kind)
{
    bool done = false;
    for (auto c = connections.begin(); c != connections.end();)
    {
        if (c->source.nodeID == id || c->destination.nodeID == id) { c = connections.erase (c); done = true; }
        else ++c;
    }
    if (done) topologyChanged (kind);
    return done;
}

void ParallelGraph::clear (UpdateKind kind)
{
    parts.clear();
    connections.clear();
    topologyChanged (kind);
}

std::vector<ParallelGraph::Node*> ParallelGraph::getNodes() const
{
    std::vector<Node*> all;
    all.reserve (parts.size());
    for (auto& [uid, n] : parts) all.push_back (n.get());
    return all;
}

std::vector<ParallelGraph::Connection> ParallelGraph::getConnections() const
{
    return { connections.begin(), connections.end() };
}

ParallelGraph::Node* ParallelGraph::getNodeForId (NodeID id) const
{
    const auto it = parts.find (id.uid);
    return it != parts.end() ? it->second.get() : nullptr;
}

bool ParallelGraph::isAnInputTo (NodeID source, NodeID destination) const
{
    // Whether `source` feeds `destination`, directly or through others.
    std::set<uint32> seen;
    std::vector<uint32> look { destination.uid };
    while (! look.empty())
    {
        const auto d = look.back();
        look.pop_back();
        for (auto& c : connections)
        {
            if (c.destination.nodeID.uid != d) continue;
            if (c.source.nodeID == source) return true;
            if (seen.insert (c.source.nodeID.uid).second) look.push_back (c.source.nodeID.uid);
        }
    }
    return false;
}

void ParallelGraph::setNonRealtime (bool off) noexcept
{
    offline = off;
    for (auto& [uid, n] : parts) n->getProcessor()->setNonRealtime (off);
}

void ParallelGraph::suspendProcessing (bool s)
{
    const kf::ScopedLock sl (callbackLock);
    suspended = s;
}

void ParallelGraph::setPlayConfigDetails (int ins, int outs, double r, int block)
{
    inputs = ins;
    outputs = outs;
    rate = r;
    blockSize = block;
}

void ParallelGraph::topologyChanged (UpdateKind kind)
{
    if (kind == UpdateKind::none) return;
    if (kind == UpdateKind::sync && kf::messages::isThisTheMessageThread())
    {
        const std::lock_guard<std::mutex> hold (partsLock);
        prepareNodes();
    }
    else needsPlan = true;   // the timer makes the plan, and prepares them then
}

void ParallelGraph::prepareNodes()
{
    // Nodes taken out are forgotten (not released: whoever took them out has them), and
    // each one not yet prepared is prepared.
    const auto& nodes = getNodes();
    std::set<uint32> there;
    for (auto* n : nodes) there.insert (n->nodeID.uid);
    for (auto it = preparedParts.begin(); it != preparedParts.end();)
        it = there.count (*it) ? std::next (it) : preparedParts.erase (it);
    if (! settings) return;
    const auto [r, block] = *settings;
    for (auto* n : nodes)
    {
        if (! preparedParts.insert (n->nodeID.uid).second) continue;
        auto* p = n->getProcessor();
        p->setRateAndBufferSizeDetails (r, block);
        p->prepareToPlay (r, block);
    }
}

ParallelGraph::~ParallelGraph()
{
    stopTimer();
    stopWorkers();
    install (nullptr);
}

void ParallelGraph::startWorkers()
{
    if (! threads.empty() || ! parallel.load()) return;
    const int count = coresToUse() - 1;   // the audio thread is one
    quitting = false;
    for (int i = 1; i <= count; ++i)
    {
        auto w = std::make_unique<Worker> (*this, i, generation.load());
        if (! w->startRealtimeThread (kf::Thread::RealtimeOptions().withPriority (10)))
            w->startThread (kf::Thread::Priority::highest);
        threads.push_back (std::move (w));
    }
    workerCount = (int) threads.size();
}

void ParallelGraph::stopWorkers()
{
    // The audio thread stops asking for help first, and finishes the block it's in.
    workerCount = 0;
    const auto until = kf::time::msCounter() + 1000;
    while (busy.load() != 0 && kf::time::msCounter() < until) kf::Thread::yield();
    quitting = true;
    generation.fetch_add (1);
    generation.notify_all();
    for (auto& t : threads) t->stopThread (2000);
    threads.clear();
}

void ParallelGraph::setParallel (bool on)
{
    parallel = on;
    if (on) startWorkers();
    else stopWorkers();
}

void ParallelGraph::setWorkgroup (void* retained)
{
    std::shared_ptr<void> wg;
   #if KF_MAC
    if (retained != nullptr) wg = std::shared_ptr<void> (retained, [] (void* w) { os_release (static_cast<os_workgroup_t> (w)); });
   #else
    (void) retained;
   #endif
    {
        std::lock_guard<std::mutex> l (workgroupLock);
        workgroup = std::move (wg);
    }
    workgroupVersion.fetch_add (1);
}

//==============================================================================
void ParallelGraph::rebuild()
{
    if (kf::messages::isThisTheMessageThread()) refresh();
    else needsPlan = true;
}

void ParallelGraph::refresh()
{
    // The version first: a prepare from the device's thread after this makes the plan stale.
    const int version = settingsVersion.load();
    {
        const std::lock_guard<std::mutex> hold (partsLock);
        prepareNodes();
    }
    buildPlan (version);
    if (onRebuilt) onRebuilt();
}

void ParallelGraph::reset()
{
    for (auto& [uid, n] : parts) n->getProcessor()->reset();
    if (auto* p = current.load())
    {
        for (auto& line : p->lines) { std::fill (line.ring.begin(), line.ring.end(), 0.0f); line.pos = 0; line.zeros = line.ring.size(); }
        p->played = true;   // emptied: nothing to take on from before
    }
}

std::map<uint32, int> ParallelGraph::latencyInto() const
{
    // As buildPlan counts it: each node after what feeds it,
    // its input as late as the latest of them.
    const auto& nodes = getNodes();
    std::map<uint32, std::set<uint32>> from, to;
    std::map<uint32, int> waiting, total, into;
    for (auto* n : nodes) { waiting[n->nodeID.uid] = 0; into[n->nodeID.uid] = 0; total[n->nodeID.uid] = 0; }
    for (auto& c : getConnections())
    {
        const auto s = c.source.nodeID.uid, d = c.destination.nodeID.uid;
        if (s == d || ! waiting.count (s) || ! waiting.count (d)) continue;
        if (from[d].insert (s).second) { to[s].insert (d); ++waiting[d]; }
    }
    std::vector<uint32> order;
    for (auto& [uid, w] : waiting) if (w == 0) order.push_back (uid);
    std::map<uint32, int> latencyOf;
    for (auto* n : nodes) latencyOf[n->nodeID.uid] = n->getProcessor()->getLatencySamples();
    for (size_t k = 0; k < order.size(); ++k)
    {
        const auto i = order[k];
        int m = 0;
        for (auto s : from[i]) m = kf::largest (m, total[s]);
        into[i] = m;
        total[i] = m + latencyOf[i];
        for (auto nx : to[i]) if (--waiting[nx] == 0) order.push_back (nx);
    }
    return into;
}

void ParallelGraph::prepareToPlay (double r, int block)
{
    // The plan goes first: the nodes are about to be prepared again.
    if (kf::messages::isThisTheMessageThread()) install (nullptr);
    else
    {
        // From the device's thread, when no block is being played: just stop using it.
        current.store (nullptr);
    }
    settingsVersion.fetch_add (1);
    {
        // New settings release every node, then each is prepared with them.
        rate = r;
        blockSize = block;
        const std::lock_guard<std::mutex> hold (partsLock);
        const std::pair<double, int> next { r, block };
        if (settings != next)
        {
            for (auto* n : getNodes()) n->getProcessor()->releaseResources();
            preparedParts.clear();
        }
        settings = next;
        prepareNodes();
    }
    prepared = true;
    needsPlan = true;
    if (kf::messages::isThisTheMessageThread()) refresh();
}

void ParallelGraph::releaseResources()
{
    settingsVersion.fetch_add (1);
    prepared = false;
    if (kf::messages::isThisTheMessageThread()) install (nullptr);
    else current.store (nullptr);
    const std::lock_guard<std::mutex> hold (partsLock);
    if (settings)
        for (auto* n : getNodes()) n->getProcessor()->releaseResources();
    preparedParts.clear();
    settings.reset();
}

void ParallelGraph::timerCallback()
{
    // Plans whose lines have been taken on are let go of.
    if (! retired.empty() && (owned == nullptr || owned->played.load())) retired.clear();
    if (! prepared.load()) return;
    if (needsPlan.load() || currentSignature() != signature) refresh();
}

std::vector<int64> ParallelGraph::currentSignature()
{
    // Numbers, not text: the timer asks ten times a second, and with thousands of parts the
    // text took 10 ms of the window's thread each time (layer 3).
    std::vector<int64> s;
    const auto& nodes = getNodes();
    s.reserve (nodes.size() * 3 + 4);
    s.push_back ((int64) std::llround (getSampleRate() * 1000.0));
    s.push_back (getBlockSize());
    for (auto* n : nodes)
    {
        s.push_back ((int64) n->nodeID.uid);
        s.push_back ((int64) n->getProcessor()->getLatencySamples() * 2 + (n->isBypassed() ? 1 : 0));
        if (midiRoomOf) s.push_back (midiRoomOf (*n->getProcessor()));   // a song needing more MIDI room: a new plan (layer 5)
    }
    s.push_back ((int64) connections.size());
    return s;
}

void ParallelGraph::install (std::unique_ptr<Plan> next)
{
    Plan* raw = next.get();
    // Kalibre's own graph: the new plan takes on the delay lines of the one playing (or,
    // if that one hasn't played yet, of the one it was to take them from), line by line
    // on the same connection, so a change made while playing isn't heard (rather than
    // starting them empty).
    Plan* source = nullptr;
    if (raw != nullptr && owned != nullptr)
    {
        source = owned->played.load() || owned->previous == nullptr ? owned.get() : owned->previous;
        // By connection: a song with thousands of lines finds each one's at once.
        std::map<std::tuple<uint32, uint32, int, int>, int> had;
        for (size_t j = 0; j < source->lines.size(); ++j)
        {
            const auto& l = source->lines[j];
            had.emplace (std::tuple { l.src, l.dst, l.srcChannel, l.dstChannel }, (int) j);
        }
        for (size_t i = 0; i < raw->lines.size(); ++i)
        {
            const auto& l = raw->lines[i];
            if (auto it = had.find ({ l.src, l.dst, l.srcChannel, l.dstChannel }); it != had.end() && l.same (source->lines[(size_t) it->second]))
                raw->carry.push_back ({ (int) i, it->second });
        }
        raw->previous = source;
    }
    current.store (raw);
    // The old one stays until the audio thread is done with whatever block it's in.
    const auto until = kf::time::msCounter() + 1000;
    while (busy.load() != 0 && kf::time::msCounter() < until) kf::Thread::yield();
    if (busy.load() != 0) { next.release(); return; }   // stuck: better a leak than a crash
    if (raw == nullptr) retired.clear();                         // nothing plays: nothing to take on
    else if (source != nullptr && source == owned.get())
    {
        // Kept until taken on, but only its lines: nothing plays its parts now, so they're
        // let go of at once (a part taken out isn't held for a block).
        for (auto& it : owned->items) { it.node = nullptr; it.proc = nullptr; }
        retired.push_back (std::move (owned));
    }
    owned = std::move (next);
}

void ParallelGraph::buildPlan (int version)
{
    needsPlan = false;
    signature = currentSignature();
    const double rate = getSampleRate();
    const int block = getBlockSize();
    if (! prepared.load() || rate <= 0 || block <= 0) { install (nullptr); return; }

    auto plan = std::make_unique<Plan>();
    plan->rate = rate;
    plan->block = block;
    plan->version = version;
    const auto& nodes = getNodes();
    const auto connections = getConnections();

    // In order: each node after everything that feeds it.
    std::map<uint32, int> indexOf;
    std::vector<Node*> all;
    for (auto* n : nodes) { indexOf[n->nodeID.uid] = (int) all.size(); all.push_back (n); }
    const size_t count = all.size();
    // The shape (an order, what's heard when rendering, how late each path is): Kalibre's
    // own, kf::graph (0193).
    std::vector<int> latency (count, 0), heard;
    std::vector<kf::graph::Connection> links;
    for (size_t i = 0; i < count; ++i)
    {
        latency[i] = all[i]->getProcessor()->getLatencySamples();
        if (auto* io = all[i]->end(); io && io->getType() == IOProc::audioOutputNode) heard.push_back ((int) i);
    }
    for (auto& c : connections)
    {
        auto s = indexOf.find (c.source.nodeID.uid), d = indexOf.find (c.destination.nodeID.uid);
        if (s != indexOf.end() && d != indexOf.end()) links.push_back ({ s->second, d->second });
    }
    const auto shape = kf::graph::shapeOf (latency, links, heard, isNonRealtime());
    if (shape.loop) { install (nullptr); return; }   // a loop: silence
    const auto& order = shape.order;
    const auto& keep = shape.kept;
    const auto& from = shape.fedBy;
    const auto& to = shape.feeds;
    const auto& inLatency = shape.inLatency;
    const auto& total = shape.outLatency;
    std::vector<int> position (count, -1);
    for (size_t k = 0; k < order.size(); ++k) position[(size_t) order[k]] = (int) k;

    plan->items.resize (order.size());
    for (size_t k = 0; k < order.size(); ++k)
    {
        const int i = order[k];
        auto* node = all[(size_t) i];
        auto& it = plan->items[k];
        it.node = node->shared_from_this();
        it.proc = node->getProcessor();
        it.ins = insOf (*node);
        it.outs = outsOf (*node);
        it.chans = kf::largest (it.ins, it.outs);
        it.producesMidi = it.proc->producesMidi();
        if (auto* io = node->end())
        {
            switch (io->getType())
            {
                case IOProc::audioInputNode:  it.kind = Plan::AudioIn; break;
                case IOProc::audioOutputNode: it.kind = Plan::AudioOut; break;
                case IOProc::midiInputNode:   it.kind = Plan::MidiIn; it.producesMidi = true; break;
                case IOProc::midiOutputNode:  it.kind = Plan::MidiOut; break;
                default: break;
            }
        }
        it.buffer.setSize (kf::largest (1, it.chans), block);
        it.quiet.assign ((size_t) it.chans, 0);
        it.zeroFor.assign ((size_t) it.chans, 0);
        it.buffer.clear();
        it.view.setSize (kf::largest (1, it.chans), 1);   // its list of channels made now, not while playing
        for (int ch = 0; ch < it.chans; ++ch) it.ptrs.push_back (it.buffer.getWritePointer (ch));
        for (int nx : to[(size_t) i]) it.next.push_back (position[(size_t) nx]);
        it.indegree = (int) from[(size_t) i].size();
    }
    // Connections: audio summed in, through a delay line where the paths' latencies differ.
    for (auto& c : connections)
    {
        auto s = indexOf.find (c.source.nodeID.uid), d = indexOf.find (c.destination.nodeID.uid);
        if (s == indexOf.end() || d == indexOf.end() || ! keep[(size_t) s->second] || ! keep[(size_t) d->second]) continue;
        auto& dst = plan->items[(size_t) position[(size_t) d->second]];
        const int src = position[(size_t) s->second];
        if (c.destination.isMIDI())
        {
            if (plan->items[(size_t) src].producesMidi || plan->items[(size_t) src].kind == Plan::MidiIn) dst.midiFrom.push_back (src);
            continue;
        }
        if (c.destination.channelIndex >= dst.chans || c.source.channelIndex >= plan->items[(size_t) src].chans) continue;
        Plan::Input in;
        in.src = src;
        in.srcChannel = c.source.channelIndex;
        in.channel = c.destination.channelIndex;
        const int delay = inLatency[(size_t) d->second] - total[(size_t) s->second];
        if (delay > 0)
        {
            Plan::Line line;
            line.ring.assign ((size_t) delay, 0.0f);
            line.zeros = line.ring.size();
            line.out.assign ((size_t) block, 0.0f);
            line.src = c.source.nodeID.uid;
            line.dst = c.destination.nodeID.uid;
            line.srcChannel = c.source.channelIndex;
            line.dstChannel = c.destination.channelIndex;
            in.line = (int) plan->lines.size();
            plan->lines.push_back (std::move (line));
        }
        dst.audio.push_back (in);
    }
    // MIDI room (layer 5): each node's own, or what it's handed from all that feed it,
    // whichever is more, made now so the audio thread never grows a buffer. Passed on
    // until nothing changes (the items are in order, so once is usually enough).
    {
        std::vector<size_t> room (plan->items.size(), kf::events::room (0));
        for (size_t k = 0; k < plan->items.size(); ++k)
            if (midiRoomOf && plan->items[k].proc != nullptr)
                room[k] = std::max (room[k], (size_t) std::max (0, midiRoomOf (*plan->items[k].proc)));
        const auto own = room;
        for (size_t pass = 0; pass < plan->items.size(); ++pass)
        {
            bool changed = false;
            for (size_t k = 0; k < plan->items.size(); ++k)
            {
                size_t handed = 0;
                for (int src : plan->items[k].midiFrom) handed += room[(size_t) src];
                const size_t r = std::max (own[k], handed);
                if (r != room[k]) { room[k] = r; changed = true; }
            }
            if (! changed) break;
        }
        for (size_t k = 0; k < plan->items.size(); ++k)
        {
            plan->items[k].midi.ensureSize ((size_t) room[k]);
            plan->items[k].midiRoom = (int) room[k];
            if (madeMidiRoom && plan->items[k].proc != nullptr) madeMidiRoom (*plan->items[k].proc, (int) room[k]);
        }
    }
    // Each node's inputs by channel, and room to add them at 64 bits where several meet.
    for (auto& it : plan->items)
    {
        std::stable_sort (it.audio.begin(), it.audio.end(), [] (const Plan::Input& a, const Plan::Input& b) { return a.channel < b.channel; });
        it.channelEnd.assign ((size_t) it.chans, 0);
        bool meet = false;
        size_t k = 0;
        for (int ch = 0; ch < it.chans; ++ch)
        {
            const size_t from = k;
            while (k < it.audio.size() && it.audio[k].channel == ch) ++k;
            it.channelEnd[(size_t) ch] = (int) k;
            meet = meet || k - from > 1;
        }
        if (meet) it.sum.assign ((size_t) block, 0.0);
    }
    // Some must take turns: one after another, in order.
    if (runsAlone)
    {
        int last = -1;
        for (size_t k = 0; k < plan->items.size(); ++k)
        {
            auto& it = plan->items[k];
            if (it.kind != Plan::Processor || ! runsAlone (*it.proc)) continue;
            if (last >= 0)
            {
                auto& prev = plan->items[(size_t) last].next;
                if (std::find (prev.begin(), prev.end(), (int) k) == prev.end()) { prev.push_back ((int) k); ++it.indegree; }
            }
            last = (int) k;
        }
    }
    for (size_t k = 0; k < plan->items.size(); ++k) if (plan->items[k].indegree == 0) plan->roots.push_back ((int) k);
    plan->pending = std::make_unique<std::atomic<int>[]> (plan->items.size());
    plan->slots = std::make_unique<std::atomic<int>[]> (plan->items.size() + 1);
    for (size_t k = 0; k < plan->items.size(); ++k)
        if (plan->items[k].kind == Plan::AudioOut) plan->latency = inLatency[(size_t) order[k]];
    plan->out.setSize (kf::largest (1, getTotalNumOutputChannels()), block);
    // It says how late its output is, from its own plan.
    this->latency = kf::largest (0, plan->latency);
    install (std::move (plan));
    if (parallel.load()) startWorkers();
}

int ParallelGraph::outputLatency() const
{
    auto* p = owned.get();
    return p != nullptr && p == current.load() ? p->latency : -1;
}

kf::String ParallelGraph::describePlan() const
{
    kf::String s;
    auto* p = owned.get();
    if (! p) return "no plan";
    for (size_t i = 0; i < p->items.size(); ++i)
    {
        auto& it = p->items[i];
        s << (int) i << " " << it.proc->getName() << " lat " << it.proc->getLatencySamples() << " in" << it.ins << " out" << it.outs << " <-";
        for (auto& in : it.audio) s << " " << in.src << ":" << in.srcChannel << ">" << in.channel << (in.line >= 0 ? "d" + kf::String ((int) p->lines[(size_t) in.line].ring.size()) : kf::String());
        s << " midi";
        for (int m : it.midiFrom) s << " " << m;
        s << "\n";
    }
    return s;
}

//==============================================================================
void ParallelGraph::work (Plan& p, int, int who)
{
    threadMask.fetch_or (1u << (std::uint32_t) kf::smallest (who, 31), std::memory_order_relaxed);
    // A plug-in apart (0192) waits for its helper's answer: meanwhile this thread starts
    // what else is ready, other helpers' calls among them, so they play at once (layer 5).
    struct Lend
    {
        explicit Lend (Plan& plan) { kf::apart::whileWaiting = { [] (void* c)
        {
            auto& q = *static_cast<Plan*> (c);
            const int i = q.pop();
            if (i < 0) return false;
            // One only: the answer waited for may be there by the time it's done.
            if (const int next = q.run (i); next >= 0) q.push (next);
            q.finished (1);
            return true;
        }, &plan }; }
        ~Lend() { kf::apart::whileWaiting = {}; }
    } lend (p);
    // A helper with nothing ready spins only this long, then sleeps until there is (0142):
    // spinning on every core through a block of one long chain kept a fanless Mac hot, and
    // its plug-ins ran slower for it. The audio thread itself never sleeps.
    const auto spinTicks = kf::time::ticksPerSecond() / 20000;   // 50 microseconds
    int64 idleSince = 0;
    while (p.remaining.load (std::memory_order_acquire) > 0)
    {
        const int i = p.pop();
        if (i >= 0)
        {
            if (who == 0) p.audioWaits.store (false, std::memory_order_relaxed);
            idleSince = 0;
            p.runChain (i, who != 0);
            continue;
        }
        if (who == 0) { p.audioWaits.store (true, std::memory_order_relaxed); pause(); continue; }
        const auto now = kf::time::ticks();
        if (idleSince == 0) idleSince = now;
        if (now - idleSince < spinTicks) { pause(); continue; }
        p.park();
        idleSince = 0;
        parks.fetch_add (1, std::memory_order_relaxed);
    }
}

ParallelGraph::Plan* ParallelGraph::planFor (int n)
{
    Plan* p = current.load();
    // The plan plays on one thread too when every core isn't wanted (its mix points 64-bit).
    if (p == nullptr || n > p->block || n <= 0 || p->rate != getSampleRate()
        || p->block != getBlockSize() || p->version != settingsVersion.load())
        return nullptr;   // none for these settings yet: silence
    return p;
}

void ParallelGraph::playOwn (kf::audio::Buffer<float>& buffer, kf::midi::Buffer& midi)
{
    const kf::audio::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    busy.store (1);
    Plan* p = planFor (n);
    if (p == nullptr)
    {
        // No plan for these settings yet: silence.
        busy.store (0);
        buffer.clear();
        midi.clear();
        return;
    }
    playPlan (*p, buffer, midi);
    midi.clear();
}

void ParallelGraph::playPlan (Plan& plan, kf::audio::Buffer<float>& buffer, const kf::midi::Buffer& midi)
{
    auto* p = &plan;
    const int n = buffer.getNumSamples();
    p->graphIn = &buffer;
    p->graphMidi = &midi;
    p->dropped = &midiDropped;
    p->playHead = getPlayHead();
    p->numSamples = n;
    for (int ch = 0; ch < p->out.getNumChannels(); ++ch) kf::audio::vec::clear (p->out.getWritePointer (ch), n);
    p->takeOnLines();
    p->reset();

    const bool helpers = workerCount.load() > 0 && p->items.size() > 2;
    if (helpers)
    {
        job.store (p);
        open.store (true);
        generation.fetch_add (1);
        generation.notify_all();
    }
    work (*p, n, 0);
    if (helpers)
    {
        open.store (false);
        while (active.load() > 0) pause();
    }
    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
    {
        if (ch < p->out.getNumChannels()) buffer.copyFrom (ch, 0, p->out.getReadPointer (ch), n);
        else buffer.clear (ch, 0, n);
    }
    threadsInLastBlock.store (std::popcount ((std::uint32_t) threadMask.exchange (0)));   // std:: for every compiler (0129)
    handedOut.store (p->tail.load (std::memory_order_relaxed), std::memory_order_relaxed);
    playedInLastBlock.store ((int) p->items.size(), std::memory_order_relaxed);
    blocksByPlan.fetch_add (1);
    busy.store (0);
}

} // namespace kal
