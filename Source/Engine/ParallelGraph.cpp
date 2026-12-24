#include "Threads.h"
#include "Denormals.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "Locks.h"
#include "System.h"
#include "Clock.h"
#include "Maths.h"
#include "ParallelGraph.h"
#include "GraphParts.h"
#include "AheadTrack.h"
#include "TrackProcessors.h"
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
    using Item = graph::Part;
    using Input = graph::Input;
    using Line = graph::Line;
    static constexpr auto Processor = Item::Processor, AudioIn = Item::AudioIn, AudioOut = Item::AudioOut,
                          MidiIn = Item::MidiIn, MidiOut = Item::MidiOut, Ahead = Item::Ahead;

    // A track that was played ahead and isn't now (it's the one being played, or watched): what
    // was made for it is played out first, then its parts go on from there (0204). Decided by
    // its source, which plays before the rest of them.
    struct Leaving
    {
        std::shared_ptr<AheadTrack> from;
        int source = -1;                              // its source, an item
        std::vector<std::pair<int, int>> sounds;      // where what's in the ring is heard from: (item, channel)
        kf::audio::Buffer<float> out;
        std::vector<float*> ptrs;
        kf::midi::Buffer held;                        // MIDI that came in meanwhile, for its first block
        bool now = false, done = false;
    };
    std::vector<Leaving> leaving;

    double rate = 0;
    int block = 0, version = 0, latency = -1;
    std::vector<Item> items;
    std::vector<Line> lines;
    std::vector<int> roots;
    std::unique_ptr<std::atomic<int>[]> pending, slots;   // slots: twice the items, as one may be put back once a block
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
    struct CarryAhead { int part, mine, theirs; };
    std::vector<CarryAhead> carryAhead;                  // the same, into a track's played ahead
    const Clock* clock = nullptr;                        // where the song is (0204)
    std::atomic<bool> played { false };

    // The audio thread, at this plan's first block: what the lines before held, carried on.
    void takeOnLines()
    {
        if (played.load (std::memory_order_acquire)) return;
        if (previous != nullptr)
            for (auto [mine, theirs] : carry) lines[(size_t) mine].takeOn (previous->lines[(size_t) theirs]);
        // A track's own lines, now that it's played ahead (0204).
        if (previous != nullptr)
            for (auto [part, mine, theirs] : carryAhead)
                items[(size_t) part].ahead->lines[(size_t) mine].takeOn (previous->lines[(size_t) theirs]);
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
            items[i].putBack = false;
        }
        for (size_t i = 0; i < items.size() * 2; ++i) slots[i].store (-1, std::memory_order_relaxed);
        head.store (0, std::memory_order_relaxed);
        tail.store (0, std::memory_order_relaxed);
        remaining.store ((int) items.size(), std::memory_order_relaxed);
        audioWaits.store (false, std::memory_order_relaxed);
        for (int r : roots) push (r);
    }

    std::atomic<int>* dropped = nullptr;
    void addWithin (kf::midi::Buffer& to, int room, const kf::midi::Buffer& from) { graph::addWithin (to, room, from, dropped); }

    // A node, then the one it makes ready, and so on: a track from its source to its fader
    // on one thread, its sound still in that core's memory (0203). A helper hands the rest to
    // the audio thread when that has nothing to do: it waits awake, so a helper going on
    // alone would keep two cores busy for one's work (0142).
    void runChain (int index, bool helper)
    {
        int played = 0;
        while (index >= 0)
        {
            // A thread ahead is at this track, which has nothing in hand: others first, once (0204).
            if (auto& it = items[(size_t) index]; it.kind == Ahead && ! it.putBack && it.ahead->wouldWait (numSamples)
                && head.load (std::memory_order_relaxed) < tail.load (std::memory_order_relaxed))
            {
                it.putBack = true;
                push (index);
                break;
            }
            index = run (index);
            ++played;
            if (index >= 0 && helper && audioWaits.load (std::memory_order_relaxed)) { push (index); break; }
        }
        if (played > 0) finished (played);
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
        else if (it.kind != Ahead) graph::gather (it, items, lines, n);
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
                if (it.leaving >= 0 && playedOut (index)) break;
                graph::playDevice (it, n, playHead);
                break;
            case Ahead: it.ahead->play (*clock, playHead, n, it.ptrs.data()); break;
            case AudioIn: case MidiOut: break;
        }
        if (it.kind == AudioIn || it.kind == AudioOut || it.kind == MidiOut) it.midi.clear();

        graph::listen (it, n);

        int mine = -1;
        for (int next : it.next)
            if (items[(size_t) next].indegree == 1 || pending[(size_t) next].fetch_sub (1, std::memory_order_acq_rel) == 1)
            {
                if (mine < 0) mine = next;
                else push (next);
            }
        return mine;
    }

    // A part of a track that was played ahead, while what was made then is played out: its
    // sound from there, its plug-in not played (it's done this already). False once it's over.
    bool playedOut (int index)
    {
        auto& it = items[(size_t) index];
        auto& l = leaving[(size_t) it.leaving];
        const int n = numSamples;
        if (index == l.source && ! l.done)
        {
            auto* was = AheadTrack::lastPlayed (l.from.get());
            l.now = was != nullptr && was->leave (*clock, n, l.ptrs.data(), (int) l.ptrs.size());
            if (l.now)
            {
                // Its fader's and sends' lanes, which its source would have played.
                if (clock->playing) l.from->trackSource().playMix (*clock, n);
                for (const auto m : it.midi)
                    if ((int) l.held.bytes().size() + (int) kf::events::bytesPerMessage ((size_t) m.numBytes) <= midiHeld) l.held.addEvent (m.data, m.numBytes, 0);
            }
            else
            {
                l.done = true;
                if (was != nullptr)
                    for (auto& mine : lines) for (const auto& theirs : was->lines) if (mine.same (theirs)) mine.takeOn (theirs);
                // What was played meanwhile, now: then what's come in this block.
                if (! l.held.isEmpty())
                {
                    for (const auto m : it.midi) if ((int) l.held.bytes().size() + (int) kf::events::bytesPerMessage ((size_t) m.numBytes) <= midiHeld) l.held.addEvent (m.data, m.numBytes, m.samplePosition);
                    it.midi.clear();
                    addWithin (it.midi, it.midiRoom, l.held);
                    l.held.clear();
                }
            }
        }
        if (! l.now) return false;
        for (int ch = 0; ch < it.chans; ++ch) kf::audio::vec::clear (it.ptrs[(size_t) ch], n);
        for (size_t s = 0; s < l.sounds.size(); ++s)
            if (l.sounds[s].first == index) kf::audio::vec::copy (it.ptrs[(size_t) l.sounds[s].second], l.ptrs[s], n);
        it.midi.clear();
        return true;
    }
    static constexpr int midiHeld = 8192;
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
// The threads that play tracks ahead of the block (0204), as many as help with it. Real-time
// ones, but with a piece's length to do each piece in: macOS runs whoever's due first, so the
// block's own threads, due in a millisecond or two, always go before them.
class ParallelGraph::Ahead
{
public:
    explicit Ahead (const std::atomic<int>& block) : blockPlaying (block) {}
    ~Ahead() { stop(); delete list.load(); }

    void start (int count, double pieceMs)
    {
        if ((int) threads.size() == count && pieceMs == startedFor) return;
        stop();
        startedFor = pieceMs;
        quitting = false;
        for (int i = 0; i < count; ++i)
        {
            auto t = std::make_unique<Thread> (*this, i);
            if (! t->startRealtimeThread (kf::Thread::RealtimeOptions().withPriority (4).withPeriodMs (pieceMs)
                                              .withProcessingTimeMs (kf::smallest (50.0, pieceMs * 0.5)).withMaximumProcessingTimeMs (pieceMs)))
                t->startThread (kf::Thread::Priority::high);
            threads.push_back (std::move (t));
        }
        count_ = count;
    }
    void stop()
    {
        quitting = true;
        wake();
        for (auto& t : threads) t->stopThread (4000);
        threads.clear();
        count_ = 0;
    }
    int count() const { return count_.load(); }

    // `going`: those that aren't any more, and are played out by the block.
    void set (std::vector<std::shared_ptr<AheadTrack>> next, std::vector<std::weak_ptr<AheadTrack>> going)
    {
        {
            const std::lock_guard<std::mutex> l (lock);
            leaving.swap (going);
            swapIn (std::move (next));
        }
        wake();
    }
    int size() { const std::lock_guard<std::mutex> l (lock); return (int) list.load()->size(); }
    int waits() { const std::lock_guard<std::mutex> l (lock); int n = 0; for (auto& t : *list.load()) n += t->waits.load(); return n; }
    int blocks() { const std::lock_guard<std::mutex> l (lock); int n = 0; for (auto& t : *list.load()) n += t->fromRing.load(); return n; }

    // Held off, and what they were at finished; `resume` as many times as `pause`.
    void pause()
    {
        paused.fetch_add (1);
        while (playing.load() > 0) kf::Thread::yield();
    }
    void resume() { paused.fetch_sub (1); wake(); }
    // Every track's ring dropped for good: their parts are about to be made ready again.
    void retireAll()
    {
        const std::lock_guard<std::mutex> l (lock);
        for (auto& t : *list.load()) t->retire();
        for (auto& w : leaving) if (auto t = w.lock()) t->retire();
        leaving.clear();
        swapIn ({});
    }
    void forgetAll() { const std::lock_guard<std::mutex> l (lock); for (auto& t : *list.load()) t->forget (true); }

    // The audio thread: something's to be done (told once a block at most).
    std::atomic<bool> wanted { false };
    void wakeIfWanted() { if (wanted.load (std::memory_order_relaxed) && wanted.exchange (false)) wake(); }
    std::atomic<std::int64_t> busyTicks { 0 };

private:
    class Thread : public kf::Thread
    {
    public:
        Thread (Ahead& a, int i) : kf::Thread ("Kalibre ahead " + kf::String (i + 1)), owner (a), index (i) {}
        ~Thread() override { stopThread (-1); }
        void run() override
        {
            const kf::audio::ScopedNoDenormals noDenormals;
            for (;;)
            {
                // Read before asking whether to stop, so a stop said between the two is heard.
                const int seen = owner.signal.load();
                if (owner.quitting.load() || threadShouldExit()) return;
                if (! owner.playOne (index)) owner.signal.wait (seen);
            }
        }
    private:
        Ahead& owner;
        const int index;
    };

    // One piece of the track that's least ahead. False when there's none to play.
    //
    // One with nothing in hand is begun only between blocks: during one, the block is about to
    // play it itself, and would have to wait. During one they add only to those it won't come to
    // the end of. So with no time between blocks nothing goes ahead, and it's as if there were
    // no such threads; with some, each block that finds a track ready leaves more.
    bool playOne (int who)
    {
        playing.fetch_add (1);
        AheadTrack* next = nullptr;
        bool taken = false;
        if (paused.load() == 0)
        {
            // No lock: the list is let go of once nobody's looking through it, and a track in it
            // once nobody has claimed it (its destructor waits).
            looking.fetch_add (1);
            const auto& tracks = *list.load();
            const int count = (int) tracks.size(), first = count * who / kf::largest (1, count_.load (std::memory_order_relaxed));
            int least = std::numeric_limits<int>::max();
            for (int i = 0; i < count; ++i)
            {
                auto& t = *tracks[(size_t) ((first + i) % count)];
                const int ready = t.ready();
                if (ready >= least || t.isBusy() || t.nextPiece() <= 0) continue;
                if (ready < 2 * t.blockLength() && blockPlaying.load (std::memory_order_relaxed) != 0) continue;
                least = ready;
                next = &t;
            }
            if (next != nullptr && ! next->claim()) { next = nullptr; taken = true; }   // someone was quicker: look again
            looking.fetch_sub (1);
        }
        if (next != nullptr)
        {
            const auto began = kf::time::ticks();
            next->workAhead();
            busyTicks.fetch_add (kf::time::ticks() - began, std::memory_order_relaxed);
        }
        playing.fetch_sub (1);
        return next != nullptr || taken;
    }
    void wake() { signal.fetch_add (1); signal.notify_all(); }

    using List = std::vector<std::shared_ptr<AheadTrack>>;
    void swapIn (List next)   // with the lock
    {
        const std::unique_ptr<const List> was (list.exchange (new List (std::move (next))));
        while (looking.load() > 0) kf::Thread::yield();
    }
    const std::atomic<int>& blockPlaying;
    std::mutex lock;                               // between those that change the list: never the threads
    std::atomic<const List*> list { new List };
    std::atomic<int> looking { 0 };
    std::vector<std::weak_ptr<AheadTrack>> leaving;
    std::vector<std::unique_ptr<Thread>> threads;
    std::atomic<int> signal { 0 }, paused { 0 }, playing { 0 }, count_ { 0 };
    std::atomic<bool> quitting { false };
    double startedFor = 0;
};

void ParallelGraph::setSong (const AheadSong& a) { song = std::make_unique<AheadSong> (a); }
int ParallelGraph::aheadTracks() const { return ahead->size(); }
int ParallelGraph::aheadThreads() const { return ahead->count(); }
int ParallelGraph::aheadWaits() const { return ahead->waits(); }
int ParallelGraph::aheadBlocks() const { return ahead->blocks(); }
double ParallelGraph::aheadBusySeconds() const { return kf::time::ticksToSeconds (ahead->busyTicks.load()); }
int ParallelGraph::preparedBlockFor (int block)
{
    return AheadTrack::allowed.load() ? kf::largest (block, AheadTrack::pieceFor (block)) : block;
}
bool ParallelGraph::playsAhead() const
{
    return AheadTrack::allowed.load() && song != nullptr && aheadSource && mayPlayAhead && parallel.load() && ! isNonRealtime()
        && AheadTrack::pieceFor (getBlockSize()) > 0 && coresToUse() > 1;
}
void ParallelGraph::stopAhead()
{
    ahead->pause();
    ahead->retireAll();
    ahead->resume();
}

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

ParallelGraph::ParallelGraph() : ahead (std::make_unique<Ahead> (busy))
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
    if (off != offline.load())
    {
        stopAhead();          // rendering plays every part in its turn (0204)
        needsPlan = true;
    }
    offline = off;
    for (auto& [uid, n] : parts) n->getProcessor()->setNonRealtime (off);
}

void ParallelGraph::suspendProcessing (bool s)
{
    // The threads ahead stop too (0204): what's held still isn't to be played anywhere.
    if (s && ! suspended.load()) ahead->pause();
    const bool was = suspended.load();
    {
        const kf::ScopedLock sl (callbackLock);
        suspended = s;
    }
    if (! s && was) ahead->resume();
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
    const auto [r, given] = *settings;
    const int block = preparedBlockFor (given);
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
    stopAhead();
    ahead->stop();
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
    needsPlan = true;   // tracks are played ahead only with other cores to do it (0204)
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
    ahead->pause();
    ahead->forgetAll();
    for (auto& [uid, n] : parts) n->getProcessor()->reset();
    ahead->resume();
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
    stopAhead();   // their parts are about to be prepared again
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
    stopAhead();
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
    for (auto it = newestAhead.begin(); it != newestAhead.end();)
    {
        it->second->trim();
        it = it->second->isFinished() && ! it->second->isBusy() ? newestAhead.erase (it) : std::next (it);
    }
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
    const bool any = playsAhead();
    s.push_back (any ? 1 : 0);
    for (auto* n : nodes)
    {
        s.push_back ((int64) n->nodeID.uid);
        s.push_back ((int64) n->getProcessor()->getLatencySamples() * 2 + (n->isBypassed() ? 1 : 0));
        // Whether it may be played ahead now (0204): its window opened, and it isn't.
        if (any) s.push_back (aheadSource (*n->getProcessor()) != nullptr || mayPlayAhead (*n->getProcessor()) ? 1 : 0);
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
        for (size_t k = 0; k < raw->items.size(); ++k)
            if (auto& track = raw->items[k].ahead; track != nullptr && ! track->hasStarted())
                for (size_t i = 0; i < track->lines.size(); ++i)
                {
                    const auto& l = track->lines[i];
                    if (auto it = had.find ({ l.src, l.dst, l.srcChannel, l.dstChannel }); it != had.end() && l.same (source->lines[(size_t) it->second]))
                        raw->carryAhead.push_back ({ (int) k, (int) i, it->second });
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
        owned->leaving.clear();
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
    // Tracks played ahead (0204): a source, and every device after it fed by nothing else. Of
    // the rest, those that were till now play out what's been made first.
    struct Together
    {
        TrackSource* source = nullptr;
        std::vector<int> members;                    // in order, the source first
        std::vector<std::pair<int, int>> sounds;     // what's heard outside: (node, channel)
        bool midiOut = false, plays = false;         // its MIDI goes elsewhere; has a device at all
        std::shared_ptr<AheadTrack> track, before;   // played ahead by; and the one played out first
    };
    std::vector<Together> togethers;
    std::vector<int> memberOf (count, -1);
    if (const bool any = playsAhead(); any || ! newestAhead.empty())
    {
        std::vector<int> place (count, -1);
        for (size_t k = 0; k < order.size(); ++k) place[(size_t) order[k]] = (int) k;
        for (const int i : order)
        {
            auto* source = kfOf<TrackSource> (all[(size_t) i]->getProcessor());
            if (source == nullptr || memberOf[(size_t) i] >= 0) continue;
            const auto last = newestAhead.find (all[(size_t) i]->nodeID.uid);
            auto was = last != newestAhead.end() && ! last->second->isFinished() ? last->second : nullptr;
            bool goes = any && from[(size_t) i].empty() && aheadSource (*all[(size_t) i]->getProcessor()) != nullptr;
            if (! goes && was == nullptr) continue;
            const auto gatherUp = [&] (bool strict)
            {
                Together t;
                t.source = source;
                t.members.push_back (i);
                std::set<int> in { i };
                for (size_t m = 0; m < t.members.size(); ++m)
                    for (int nx : to[(size_t) t.members[m]])
                    {
                        if (in.count (nx) || memberOf[(size_t) nx] >= 0) continue;
                        auto& p = *all[(size_t) nx]->getProcessor();
                        if (all[(size_t) nx]->end() != nullptr || (strict ? ! mayPlayAhead (p) : kfOf<TimedPlugin> (&p) == nullptr && kfOf<HeldDelay> (&p) == nullptr)) continue;
                        bool whole = true;
                        for (int f : from[(size_t) nx]) whole = whole && in.count (f) > 0;
                        // Fed by another of them not looked at yet: that one comes back to it.
                        if (whole) { t.members.push_back (nx); in.insert (nx); t.plays = true; }
                    }
                std::sort (t.members.begin(), t.members.end(), [&] (int a, int b) { return place[(size_t) a] < place[(size_t) b]; });
                return t;
            };
            auto t = gatherUp (goes);
            if (goes && ! t.plays) { if (was == nullptr) continue; goes = false; }
            t.before = was;
            const int g = (int) togethers.size();
            for (int m : t.members) memberOf[(size_t) m] = g;
            if (! goes) t.plays = false;
            togethers.push_back (std::move (t));
        }
        for (auto& c : connections)
        {
            const auto s = indexOf.find (c.source.nodeID.uid), d = indexOf.find (c.destination.nodeID.uid);
            if (s == indexOf.end() || d == indexOf.end() || memberOf[(size_t) s->second] < 0) continue;
            if (memberOf[(size_t) d->second] == memberOf[(size_t) s->second]) continue;
            auto& t = togethers[(size_t) memberOf[(size_t) s->second]];
            if (c.source.isMIDI()) { t.midiOut = true; continue; }
            const std::pair<int, int> sound { s->second, c.source.channelIndex };
            if (std::find (t.sounds.begin(), t.sounds.end(), sound) == t.sounds.end()) t.sounds.push_back (sound);
        }
        for (size_t g = 0; g < togethers.size(); ++g)
        {
            auto& t = togethers[g];
            std::sort (t.sounds.begin(), t.sounds.end(), [&] (auto& a, auto& b) { return std::pair (place[(size_t) a.first], a.second) < std::pair (place[(size_t) b.first], b.second); });
            // Its notes go to another track, or no sound of it goes anywhere: played in the block.
            if (t.midiOut || t.sounds.empty()) t.plays = false;
            if (! t.plays && t.before == nullptr) for (int m : t.members) memberOf[(size_t) m] = -1;
        }
    }
    const auto playedAhead = [&] (int i) { const int g = memberOf[(size_t) i]; return g >= 0 && togethers[(size_t) g].plays ? g : -1; };

    // Each node's item: its own, or its track's.
    std::vector<int> position (count, -1);
    std::vector<int> itemOf;                         // each item's node (a track's: its source)
    for (const int i : order)
        if (const int g = playedAhead (i); g < 0 || togethers[(size_t) g].members.front() == i)
        {
            position[(size_t) i] = (int) itemOf.size();
            itemOf.push_back (i);
        }
    for (const int i : order) if (const int g = playedAhead (i); g >= 0) position[(size_t) i] = position[(size_t) togethers[(size_t) g].members.front()];

    plan->items.resize (itemOf.size());
    const auto describe = [&] (Plan::Item& it, int i, int most)
    {
        auto* node = all[(size_t) i];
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
        it.makeBuffers (most);
    };
    const auto lineFor = [&] (const Connection& c, int delay, int most)
    {
        Plan::Line line;
        line.ring.assign ((size_t) delay, 0.0f);
        line.zeros = line.ring.size();
        line.out.assign ((size_t) most, 0.0f);
        line.src = c.source.nodeID.uid;
        line.dst = c.destination.nodeID.uid;
        line.srcChannel = c.source.channelIndex;
        line.dstChannel = c.destination.channelIndex;
        return line;
    };
    for (auto& t : togethers)
    {
        if (! t.plays) continue;
        const int most = AheadTrack::pieceFor (block);
        const auto uid = all[(size_t) t.members.front()]->nodeID.uid;
        auto track = std::make_shared<AheadTrack> (*t.source, *song, rate, block, ahead->wanted);
        track->midiDropped = &midiDropped;
        std::map<int, int> partOf;
        for (int m : t.members)
        {
            partOf[m] = (int) track->parts.size();
            track->parts.emplace_back();
            describe (track->parts.back(), m, 0);   // its buffers are its track's (madeReady)
            track->signature.push_back (all[(size_t) m]->nodeID.uid);
        }
        for (auto& c : connections)
        {
            const auto s = indexOf.find (c.source.nodeID.uid), d = indexOf.find (c.destination.nodeID.uid);
            if (s == indexOf.end() || d == indexOf.end() || ! partOf.count (s->second) || ! partOf.count (d->second)) continue;
            auto& dst = track->parts[(size_t) partOf[d->second]];
            const int src = partOf[s->second];
            const int delay = inLatency[(size_t) d->second] - total[(size_t) s->second];
            track->signature.insert (track->signature.end(), { -1, src, partOf[d->second], c.source.channelIndex, c.destination.channelIndex, delay });
            if (c.destination.isMIDI()) { if (track->parts[(size_t) src].producesMidi) dst.midiFrom.push_back (src); continue; }
            if (c.destination.channelIndex >= dst.chans || c.source.channelIndex >= track->parts[(size_t) src].chans) continue;
            Plan::Input in;
            in.src = src;
            in.srcChannel = c.source.channelIndex;
            in.channel = c.destination.channelIndex;
            if (delay > 0) { in.line = (int) track->lines.size(); track->lines.push_back (lineFor (c, delay, most)); }
            dst.audio.push_back (in);
        }
        for (auto& part : track->parts) part.sortInputs (most);
        for (auto& [node, channel] : t.sounds)
        {
            track->sounds.push_back ({ partOf[node], channel });
            track->signature.insert (track->signature.end(), { -2, partOf[node], channel });
        }
        // Room for its MIDI, as the plan's own nodes are given (below).
        for (auto& part : track->parts)
        {
            size_t room = kf::events::room (0), handed = 0;
            if (midiRoomOf) room = std::max (room, (size_t) std::max (0, midiRoomOf (*part.proc)));
            for (int src : part.midiFrom) handed += (size_t) track->parts[(size_t) src].midiRoom;
            part.midiRoom = (int) std::max (room, handed);
            part.midi.ensureSize ((size_t) part.midiRoom);
            track->signature.insert (track->signature.end(), { -3, part.midiRoom });
        }
        // The same as before: that one goes on, what it's made with it.
        if (t.before != nullptr && ! t.before->isLeaving() && ! t.before->isFinished() && t.before->signature == track->signature)
            track = t.before;
        else
        {
            for (auto& part : track->parts) if (madeMidiRoom) madeMidiRoom (*part.proc, part.midiRoom);
            track->previous = t.before;
            track->madeReady();
        }
        newestAhead[uid] = t.track = track;
    }
    for (size_t k = 0; k < itemOf.size(); ++k)
    {
        const int i = itemOf[k];
        auto& it = plan->items[k];
        std::set<int> after, before;
        if (const int g = playedAhead (i); g >= 0)
        {
            const auto& t = togethers[(size_t) g];
            it.kind = Plan::Ahead;
            it.node = all[(size_t) i]->shared_from_this();
            it.proc = it.node->getProcessor();
            it.ahead = t.track;
            it.outs = it.chans = (int) t.sounds.size();
            it.makeBuffers (block);
            for (int m : t.members) for (int nx : to[(size_t) m]) after.insert (position[(size_t) nx]);
        }
        else
        {
            describe (it, i, block);
            for (int nx : to[(size_t) i]) after.insert (position[(size_t) nx]);
            for (int f : from[(size_t) i]) before.insert (position[(size_t) f]);
        }
        after.erase ((int) k);
        it.next.assign (after.begin(), after.end());
        it.indegree = (int) before.size();
    }
    // Tracks that were played ahead and aren't now: played out first.
    for (auto& t : togethers)
    {
        if (t.plays || t.before == nullptr || t.sounds.empty()) continue;
        Plan::Leaving l;
        l.from = t.before;
        l.source = position[(size_t) t.members.front()];
        for (auto& [node, channel] : t.sounds) l.sounds.push_back ({ position[(size_t) node], channel });
        l.out.setSize ((int) l.sounds.size(), block);
        for (int s = 0; s < (int) l.sounds.size(); ++s) l.ptrs.push_back (l.out.getWritePointer (s));
        l.held.ensureSize ((size_t) Plan::midiHeld);
        for (int m : t.members) plan->items[(size_t) position[(size_t) m]].leaving = (int) plan->leaving.size();
        plan->leaving.push_back (std::move (l));
    }
    // Connections: audio summed in, through a delay line where the paths' latencies differ.
    for (auto& c : connections)
    {
        auto s = indexOf.find (c.source.nodeID.uid), d = indexOf.find (c.destination.nodeID.uid);
        if (s == indexOf.end() || d == indexOf.end() || ! keep[(size_t) s->second] || ! keep[(size_t) d->second]) continue;
        if (playedAhead (d->second) >= 0) continue;   // its track's own
        auto& dst = plan->items[(size_t) position[(size_t) d->second]];
        const int src = position[(size_t) s->second];
        const int g = playedAhead (s->second);
        if (c.destination.isMIDI())
        {
            if (g < 0 && (plan->items[(size_t) src].producesMidi || plan->items[(size_t) src].kind == Plan::MidiIn)) dst.midiFrom.push_back (src);
            continue;
        }
        Plan::Input in;
        in.src = src;
        in.srcChannel = c.source.channelIndex;
        if (g >= 0)   // a track's: which of the sounds in its ring
        {
            const auto& sounds = togethers[(size_t) g].sounds;
            in.srcChannel = (int) (std::find (sounds.begin(), sounds.end(), std::pair<int, int> { s->second, c.source.channelIndex }) - sounds.begin());
        }
        if (c.destination.channelIndex >= dst.chans || in.srcChannel >= plan->items[(size_t) src].chans) continue;
        in.channel = c.destination.channelIndex;
        const int delay = inLatency[(size_t) d->second] - total[(size_t) s->second];
        if (delay > 0)
        {
            in.line = (int) plan->lines.size();
            plan->lines.push_back (lineFor (c, delay, block));
        }
        dst.audio.push_back (in);
    }
    // MIDI room (layer 5): each node's own, or what it's handed from all that feed it,
    // whichever is more, made now so the audio thread never grows a buffer. Passed on
    // until nothing changes (the items are in order, so once is usually enough).
    {
        std::vector<size_t> room (plan->items.size(), kf::events::room (0));
        for (size_t k = 0; k < plan->items.size(); ++k)
            if (midiRoomOf && plan->items[k].proc != nullptr && plan->items[k].kind != Plan::Ahead)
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
            if (madeMidiRoom && plan->items[k].proc != nullptr && plan->items[k].kind != Plan::Ahead) madeMidiRoom (*plan->items[k].proc, (int) room[k]);
        }
    }
    // Each node's inputs by channel, and room to add them at 64 bits where several meet.
    for (auto& it : plan->items) it.sortInputs (block);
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
    plan->slots = std::make_unique<std::atomic<int>[]> (plan->items.size() * 2 + 1);
    for (size_t k = 0; k < plan->items.size(); ++k)
        if (plan->items[k].kind == Plan::AudioOut) plan->latency = inLatency[(size_t) itemOf[k]];
    plan->out.setSize (kf::largest (1, getTotalNumOutputChannels()), block);
    // It says how late its output is, from its own plan.
    this->latency = kf::largest (0, plan->latency);
    std::vector<std::shared_ptr<AheadTrack>> tracks;
    for (auto& t : togethers) if (t.track != nullptr) tracks.push_back (t.track);
    install (std::move (plan));
    if (parallel.load()) startWorkers();
    if (! tracks.empty()) ahead->start (coresToUse() - 1, 1000.0 * AheadTrack::pieceFor (block) / rate);
    std::vector<std::weak_ptr<AheadTrack>> going;
    for (auto& t : togethers) if (t.before != nullptr && t.before != t.track) going.push_back (t.before);
    ahead->set (std::move (tracks), std::move (going));
    // A track that's gone, or heard nowhere now: what was made for it isn't wanted.
    for (auto& [uid, track] : newestAhead)
        if (std::none_of (togethers.begin(), togethers.end(), [&, id = uid] (auto& t) { return all[(size_t) t.members.front()]->nodeID.uid == id && (t.plays || ! t.sounds.empty()); }))
            track->retire();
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
    p->clock = song != nullptr ? song->live : nullptr;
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
    ahead->wakeIfWanted();
}

} // namespace kal
