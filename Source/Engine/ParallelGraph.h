/*
    ParallelGraph - the audio graph played on all the Mac's cores (decision 0078).

    It holds the song's parts and their connections, prepares them and works
    out how late each path is (kf::graph). After every rebuild a Plan is made
    on the message thread: the nodes in an order where each comes after what
    feeds it, each with its own buffers, and a delay line on every connection
    that plug-in delay compensation needs: each path into a node is held back
    until the latest one into it arrives (MIDI isn't delayed).
    Then each block the audio thread and a few worker threads take nodes as
    soon as everything feeding them is done: two tracks' plug-ins play at the
    same time on two cores.

    The workers are real-time threads in the audio device's workgroup, so
    macOS schedules them as audio, on the performance cores. Nothing on the
    audio thread or the workers allocates or locks: the plan's buffers are
    made beforehand, nodes are handed out with atomics, and a worker waits for
    the next block on an atomic. A plan is swapped in with an atomic pointer,
    and the old one is kept until the audio thread is done with it; a new
    plan takes on the old one's delay lines, so a change isn't heard.

    Nodes that share something outside themselves (the hardware insert's bus)
    are put one after another, never at the same time (`runsAlone`).

    Kalibre's own graph (stage 2, layer 2, decision 0193; the only one since
    0199 layer 7, piece 5c, step 4, part 4): it holds the parts and connections
    itself, by rules of its own (ids, what may connect), each part a device
    of Kalibre's own (`DeviceInstance`), and its in and out ends its own
    (`GraphEnd`). Each part is prepared as it's added, or at the next change
    that asks for it. With no plan, a block is silence. What the graph has
    always played and said is kept in Tests/App/References/graph/, for the
    tests to compare with.
*/

#pragma once

#include "Messages.h"
#include "AudioBuffer.h"
#include "MidiBuffer.h"
#include "Locks.h"
#include "DeviceInstance.h"

#include <atomic>
#include <cstdint>
#include <functional>
#include <optional>
#include <set>
#include <map>
#include <memory>
#include <mutex>
#include <tuple>
#include <vector>

namespace kal
{

// While a node of Kalibre's own plan plays: the bytes its MIDI buffer was made
// with, which nothing on the audio thread may add past (stage 2, layer 5). 0 when
// not played by a plan: then no limit is known.
inline thread_local int midiRoomHere = 0;

// Whether a message of `size` bytes still fits in `midi`, played by a plan.
inline bool midiFits (const kf::midi::Buffer& midi, int size)
{
    return midiRoomHere <= 0 || (int) midi.bytes().size() + 6 + size <= midiRoomHere;
}

// The graph's parts, ids and connections (0199 layer 7, piece 5c, part 4), by the names
// Kalibre's code has always used for them.
namespace graph
{
struct NodeID
{
    constexpr NodeID() = default;
    explicit constexpr NodeID (std::uint32_t i) : uid (i) {}
    std::uint32_t uid = 0;
    constexpr bool operator== (const NodeID& o) const noexcept { return uid == o.uid; }
    constexpr bool operator!= (const NodeID& o) const noexcept { return uid != o.uid; }
    constexpr bool operator<  (const NodeID& o) const noexcept { return uid <  o.uid; }
};

enum { midiChannelIndex = 0x1000 };

struct NodeAndChannel
{
    NodeID nodeID;
    int channelIndex = 0;
    constexpr bool isMIDI() const noexcept { return channelIndex == midiChannelIndex; }
    constexpr auto tie() const { return std::tie (nodeID, channelIndex); }
    constexpr bool operator== (const NodeAndChannel& o) const noexcept { return tie() == o.tie(); }
    constexpr bool operator!= (const NodeAndChannel& o) const noexcept { return tie() != o.tie(); }
    constexpr bool operator<  (const NodeAndChannel& o) const noexcept { return tie() <  o.tie(); }
};

struct Connection
{
    constexpr Connection() = default;
    constexpr Connection (NodeAndChannel s, NodeAndChannel d) noexcept : source (s), destination (d) {}
    NodeAndChannel source { {}, 0 }, destination { {}, 0 };
    constexpr bool operator== (const Connection& o) const noexcept { return source == o.source && destination == o.destination; }
    constexpr bool operator!= (const Connection& o) const noexcept { return ! operator== (o); }
    // In order of source node, destination node, then their channels.
    constexpr bool operator< (const Connection& o) const noexcept
    {
        const auto tie = [] (auto& x) { return std::tie (x.source.nodeID, x.destination.nodeID, x.source.channelIndex, x.destination.channelIndex); };
        return tie (*this) < tie (o);
    }
};

// When the graph makes its plan again after a change: now, soon, or not until asked.
enum class UpdateKind { sync, async, none };
} // namespace graph

class ParallelGraph;
class AheadTrack;
class TrackSource;
struct AheadSong;

// The graph's own ends: where the block's sound and MIDI
// come in and go out. Their channels are the graph's own, asked of it as it plays.
class GraphEnd final : public kf::audio::Processor
{
public:
    enum IODeviceType { audioInputNode, audioOutputNode, midiInputNode, midiOutputNode };
    explicit GraphEnd (IODeviceType t) : type (t) {}
    IODeviceType getType() const noexcept { return type; }
    bool isInput() const noexcept { return type == audioInputNode || type == midiInputNode; }
    bool isOutput() const noexcept { return ! isInput(); }
    kf::String getName() const override;
    Layout layout() const override { Layout l; l.inputs = 0; l.outputs = 0; return l; }   // the graph's channels, not sets of its own
    bool acceptsMidi() const override { return type == midiOutputNode; }
    bool producesMidi() const override { return type == midiInputNode; }
    void processBlock (kf::audio::Buffer<float>&, kf::midi::Buffer&) override {}
private:
    const IODeviceType type;
};

// A part of the graph: a device, its id, whether it's bypassed (layer 2 of 0193).
class GraphNode : public std::enable_shared_from_this<GraphNode>
{
public:
    using Ptr = std::shared_ptr<GraphNode>;
    using NodeID = graph::NodeID;

    const NodeID nodeID;
    DeviceInstance* getProcessor() const noexcept { return processor.get(); }
    // A graph end, if it's one.
    GraphEnd* end() const noexcept { return dynamic_cast<GraphEnd*> (&processor->get()); }

    // Bypassed: a part with no bypass control of its own plays bypassed (its delay kept).
    bool isBypassed() const noexcept { return bypassed.load(); }
    void setBypassed (bool b) noexcept { bypassed = b; }

    // Whether anything besides the graph holds it still (a plan, a caller).
    bool stillHeld() const noexcept { return weak_from_this().use_count() > 1; }

    GraphNode (NodeID id, std::unique_ptr<DeviceInstance> p) : nodeID (id), processor (std::move (p)) {}

private:
    std::unique_ptr<DeviceInstance> processor;
    std::atomic<bool> bypassed { false };
};

// Kalibre's audio graph: the nodes, played in parallel by a plan.
class ParallelGraph : private kf::Timer
{
public:
    using NodeID = graph::NodeID;
    using NodeAndChannel = graph::NodeAndChannel;
    using Connection = graph::Connection;
    using UpdateKind = graph::UpdateKind;
    static constexpr int midiChannelIndex = graph::midiChannelIndex;
    using Node = GraphNode;

    ParallelGraph();
    ~ParallelGraph() override;

    // The parts and connections, in id order.
    std::vector<Node*> getNodes() const;
    std::vector<Connection> getConnections() const;
    Node* getNodeForId (NodeID) const;
    bool isAnInputTo (NodeID source, NodeID destination) const;

    // Added, and prepared as `kind` says (now, soon, or not until asked).
    Node::Ptr addNode (std::unique_ptr<DeviceInstance>, std::optional<NodeID> = std::nullopt, UpdateKind = UpdateKind::sync);
    // A device of Kalibre's own made a part (a fader, a send, an end).
    Node::Ptr addNode (std::unique_ptr<kf::audio::Processor> p, std::optional<NodeID> id = std::nullopt, UpdateKind kind = UpdateKind::sync)
    {
        return p != nullptr ? addNode (std::make_unique<DeviceInstance> (std::move (p)), id, kind) : Node::Ptr();
    }
    Node::Ptr removeNode (NodeID, UpdateKind = UpdateKind::sync);
    bool addConnection (const Connection&, UpdateKind = UpdateKind::sync);
    bool removeConnection (const Connection&, UpdateKind = UpdateKind::sync);
    bool disconnectNode (NodeID, UpdateKind = UpdateKind::sync);
    void clear (UpdateKind = UpdateKind::sync);

    // Makes a plan for the parts now (message thread), each prepared first.
    void rebuild();

    // Its channels in and out, its rate and block.
    void setPlayConfigDetails (int inputs, int outputs, double rate, int block);
    int getTotalNumInputChannels() const noexcept { return inputs.load(); }
    int getTotalNumOutputChannels() const noexcept { return outputs.load(); }
    double getSampleRate() const noexcept { return rate.load(); }
    int getBlockSize() const noexcept { return blockSize.load(); }
    void prepareToPlay (double rate, int block);
    void releaseResources();
    // Every node reset, and the plan's delay lines emptied: what last played is gone
    // (an export starts clean, 0097). Message thread, while nothing plays.
    void reset();
    // Rendering, not playing live: every part told.
    void setNonRealtime (bool) noexcept;
    bool isNonRealtime() const noexcept { return offline.load(); }
    // How late its output is, as the plan says.
    int getLatencySamples() const noexcept { return latency.load(); }
    // Who knows where the song is (the engine): every part asks it during a block.
    void setPlayHead (const kf::audio::PlayHead* p) noexcept { playHead = p; }
    const kf::audio::PlayHead* getPlayHead() const noexcept { return playHead; }
    // Held still while a song changes: the player plays silence.
    void suspendProcessing (bool s);
    bool isSuspended() const noexcept { return suspended.load(); }
    const kf::CriticalSection& getCallbackLock() const noexcept { return callbackLock; }

    // A block on Kalibre's own buffers. Its MIDI is taken and the block's left empty.
    void playOwn (kf::audio::Buffer<float>&, kf::midi::Buffer&);

    // Off: the plan plays everything on the audio thread alone (still summing at 64 bits).
    void setParallel (bool);
    bool isParallel() const { return parallel.load(); }
    // The threads besides the audio thread (0 when off or on one core).
    int workers() const { return workerCount.load(); }
    static int coresToUse();
    // How late the output is in the current plan (what reaches it), or -1 with no plan.
    int outputLatency() const;
    // How late the sound reaching each node is (by node uid), as delay compensation
    // counts it: the latest of its inputs (message thread).
    std::map<std::uint32_t, int> latencyInto() const;
    // Called on the message thread after every rebuild (the engine lines automation up, 0096).
    std::function<void()> onRebuilt;
    // The audio device's workgroup, for the workers to join (device thread): an
    // os_workgroup_t retained (the graph releases it), or null.
    void setWorkgroup (void* retainedWorkgroup);
    // Nodes that must not run beside each other (the hardware insert's bus).
    std::function<bool (DeviceInstance&)> runsAlone;
    // The MIDI room a node needs in a block, in bytes, when more than every node
    // is given (stage 2, layer 5): a track's source, from the busiest stretch of
    // its song. What a node is handed from several is the sum of theirs. Asked
    // on the message thread; a node's growing makes a new plan.
    std::function<int (DeviceInstance&)> midiRoomOf;
    // Told each node's room once a plan is made (message thread), for a node that keeps
    // MIDI buffers of its own: a plug-in played in pieces (TimedPlugin).
    std::function<void (DeviceInstance&, int)> madeMidiRoom;
    // Tests and the window: MIDI messages left out of a block for want of room,
    // never made room for on the audio thread (layer 5).
    std::atomic<int> midiDropped { 0 };
    // Tests: blocks played by the plan, and how many threads took part in the last one.
    std::atomic<int> blocksByPlan { 0 }, threadsInLastBlock { 0 };
    std::atomic<int> handedOut { 0 }, playedInLastBlock { 0 };   // of the last block's parts, how many went through the queue, and how many there were (0203; tests, the benchmark)
    //==========================================================================
    // Tracks played ahead of the block (decision 0204, AheadTrack), by threads of their own,
    // when the block is short, every core is used and it's playing live. The song they read,
    // set once by the engine; whether a part is a track's source that may be (its source given),
    // and whether a device after it may be with it: asked on the message thread, ten times a
    // second, and a new plan made when an answer changes.
    void setSong (const AheadSong&);
    std::function<TrackSource* (DeviceInstance&)> aheadSource;
    std::function<bool (DeviceInstance&)> mayPlayAhead;
    int aheadTracks() const;              // how many are (tests, the window)
    double aheadBusySeconds() const;      // the time those threads have spent playing, all told
    int aheadThreads() const;
    int aheadBlocks() const;              // blocks of a track taken from what was played ahead (tests)
    int aheadWaits() const;               // blocks that waited for one of them (tests, the benchmark)
    // The longest block a part is made ready for: the device's, or a piece played ahead.
    int preparedBlock() const { return preparedBlockFor (getBlockSize()); }

    std::atomic<int> parks { 0 };   // how often a helper went to sleep for want of work (0142; tests)

    int quietInLastBlock() const;   // the connections left out of the last block for bringing only silence (0203; tests, between blocks)

    struct Plan;
    kf::String describePlan() const;   // tests: each node, its latency and delayed inputs

private:
    std::map<std::uint32_t, Node::Ptr> parts;
    std::set<Connection> connections;
    std::uint32_t lastId = 0;
    bool legal (const Connection&) const;
    int insOf (const Node&) const;    // a part's channels in and out (an end's, the graph's)
    int outsOf (const Node&) const;
    std::mutex partsLock;
    std::optional<std::pair<double, int>> settings;
    std::set<std::uint32_t> preparedParts;
    void prepareNodes();              // each not yet prepared, on a rebuild (partsLock held)
    void topologyChanged (UpdateKind);

    std::atomic<int> inputs { 0 }, outputs { 0 }, blockSize { 0 }, latency { 0 };
    std::atomic<double> rate { 0.0 };
    std::atomic<bool> offline { false }, suspended { false };
    const kf::audio::PlayHead* playHead = nullptr;
    kf::CriticalSection callbackLock;

    std::atomic<bool> parallel { true };
    std::atomic<Plan*> current { nullptr };
    Plan* planFor (int n);
    void playPlan (Plan&, kf::audio::Buffer<float>&, const kf::midi::Buffer&);
    static constexpr int midiInRoom = 1 << 16;
    std::atomic<int> busy { 0 };
    std::unique_ptr<Plan> owned;                 // the plan `current` points to (message thread)
    std::vector<std::unique_ptr<Plan>> retired;
    std::atomic<bool> needsPlan { false }, prepared { false };
    std::atomic<int> settingsVersion { 0 };
    std::vector<std::int64_t> signature;

    class Worker;
    std::vector<std::unique_ptr<Worker>> threads;
    std::atomic<int> workerCount { 0 };
    std::atomic<std::uint32_t> generation { 0 };
    std::atomic<bool> open { false }, quitting { false };
    std::atomic<int> active { 0 };
    std::atomic<Plan*> job { nullptr };
    std::atomic<int> jobSamples { 0 };
    std::atomic<std::uint32_t> threadMask { 0 };
    std::mutex workgroupLock;
    std::shared_ptr<void> workgroup;             // the os_workgroup_t, released when let go of
    std::atomic<int> workgroupVersion { 0 };

    class Ahead;                                 // the threads ahead, and their tracks
    std::unique_ptr<Ahead> ahead;
    std::unique_ptr<AheadSong> song;
    std::map<std::uint32_t, std::shared_ptr<AheadTrack>> newestAhead;   // each source's last (message thread)
    static int preparedBlockFor (int block);
    bool playsAhead() const;                     // whether any track may be now
    void stopAhead();                            // what they hold dropped, none of them at it (any thread but the audio thread's)

    void refresh();            // every node prepared, then a plan made
    void buildPlan (int version);
    void install (std::unique_ptr<Plan>);
    void startWorkers();
    void stopWorkers();
    std::vector<std::int64_t> currentSignature();
    void timerCallback() override;
    void work (Plan&, int numSamples, int who);
    friend class Worker;
};

} // namespace kal
