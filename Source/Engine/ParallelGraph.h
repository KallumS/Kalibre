/*
    ParallelGraph - the audio graph played on all the Mac's cores (decision 0078).

    JUCE's AudioProcessorGraph still holds the nodes and connections, prepares
    them and says how late each path is; only its playing is replaced. After
    every rebuild a Plan is made on the message thread: the nodes in an order
    where each comes after what feeds it, each with its own buffers, and a
    delay line on every connection that plug-in delay compensation needs,
    exactly where JUCE's graph would put one (the same sum, the same delays;
    MIDI isn't delayed, as JUCE doesn't). Then each block the audio thread and
    a few worker threads take nodes as soon as everything feeding them is
    done: two tracks' plug-ins play at the same time on two cores.

    The workers are real-time threads in the audio device's workgroup, so
    macOS schedules them as audio, on the performance cores. Nothing on the
    audio thread or the workers allocates or locks: the plan's buffers are
    made beforehand, nodes are handed out with atomics, and a worker waits for
    the next block on an atomic. A plan is swapped in with an atomic pointer,
    and the old one is kept until the audio thread is done with it.

    Nodes that share something outside themselves (the hardware insert's bus)
    are put one after another, never at the same time (`runsAlone`).

    After each new plan, one block is played by JUCE's own graph, so it lets
    go of the nodes it no longer needs (not when rendering offline: what the
    delay lines hold would be lost). Like JUCE's own new graph after a change,
    the new plan's delay lines start empty.

    Kalibre's own graph (stage 2, layer 2, decision 0193; the default since 0199
    layer 2, `KALIBRE_JUCE_GRAPH=on` for JUCE's):
    JUCE's graph only holds the nodes and connections. It's never prepared,
    so it prepares nothing and plays nothing; Kalibre prepares each node when
    JUCE's graph would have (as it's added, or at the next change that asks
    for it), as JUCE does, and no block is ever handed to JUCE's graph. With
    no plan, a block is silence.
*/

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "Messages.h"
#include "AudioBuffer.h"
#include "MidiBuffer.h"

#include <atomic>
#include <functional>
#include <optional>
#include <set>
#include <map>
#include <memory>
#include <mutex>
#include <vector>

namespace kal
{

// While a node of Kalibre's own plan plays: the bytes its MIDI buffer was made
// with, which nothing on the audio thread may add past (stage 2, layer 5). 0 when
// not played by a plan (a render through JUCE's graph): then no limit is known.
inline thread_local int midiRoomHere = 0;

// Whether a message of `size` bytes still fits in `midi`, played by a plan.
inline bool midiFits (const juce::MidiBuffer& midi, int size)
{
    return midiRoomHere <= 0 || midi.data.size() + 6 + size <= midiRoomHere;
}
// The same for Kalibre's own (stage 6): the holder hands it on in the same room.
inline bool midiFits (const kf::midi::Buffer& midi, int size)
{
    return midiRoomHere <= 0 || (int) midi.bytes().size() + 6 + size <= midiRoomHere;
}

// A part of the graph: a processor, its id, whether it's bypassed (layer 2 of 0193).
// With JUCE's graph holding the parts, it stands for JUCE's node; with Kalibre's own,
// it is the node, and owns its processor.
class GraphNode : public juce::ReferenceCountedObject
{
public:
    using Ptr = juce::ReferenceCountedObjectPtr<GraphNode>;
    using NodeID = juce::AudioProcessorGraph::NodeID;
    using JuceNode = juce::AudioProcessorGraph::Node;

    const NodeID nodeID;
    juce::AudioProcessor* getProcessor() const noexcept { return processor; }
    bool isBypassed() const noexcept { return juceNode != nullptr ? juceNode->isBypassed() : bypassed.load(); }
    void setBypassed (bool b) noexcept { if (juceNode != nullptr) juceNode->setBypassed (b); else bypassed = b; }
    // Something besides the one holder asking holds it still: the graph, a plan, or JUCE's
    // graph's last render (which keeps JUCE's node until its next block).
    bool stillHeld() const noexcept { return getReferenceCount() > 1 || (juceNode != nullptr && juceNode->getReferenceCount() > 1); }

    GraphNode (NodeID id, std::unique_ptr<juce::AudioProcessor> p) : nodeID (id), owned (std::move (p)), processor (owned.get()) {}
    explicit GraphNode (JuceNode::Ptr n) : nodeID (n->nodeID), processor (n->getProcessor()), juceNode (std::move (n)) {}

private:
    std::unique_ptr<juce::AudioProcessor> owned;
    juce::AudioProcessor* processor = nullptr;
    JuceNode::Ptr juceNode;
    std::atomic<bool> bypassed { false };
};

class ParallelGraph : public juce::AudioProcessorGraph, private kf::Timer
{
public:
    explicit ParallelGraph (bool ownGraph = ownGraphWanted());
    ~ParallelGraph() override;

    // Kalibre's own graph (layer 2 of stage 2), always: the switches back to JUCE's
    // (`KALIBRE_JUCE_GRAPH`, `KALIBRE_OWN_GRAPH`) are gone (0199 layer 7, piece 5c).
    // A test may still have JUCE's graph hold and play the nodes, as a reference,
    // until the graph is rewritten without JUCE's.
    static bool ownGraphWanted();
    static std::optional<bool>& ownGraphForTests();   // tests: set false for JUCE's
    bool isOwn() const { return own; }

    // Its parts are Kalibre's nodes (standing for JUCE's when JUCE's graph holds them).
    using Node = GraphNode;
    // The parts and connections, in id order (as JUCE's graph lists them).
    std::vector<Node*> getNodes() const;
    std::vector<Connection> getConnections() const;
    Node* getNodeForId (NodeID) const;
    bool isAnInputTo (NodeID source, NodeID destination) const;
    void setNonRealtime (bool) noexcept override;

    // As JUCE's graph's, and with Kalibre's own graph the nodes prepared as JUCE's would be.
    Node::Ptr addNode (std::unique_ptr<juce::AudioProcessor>, std::optional<NodeID> = std::nullopt, UpdateKind = UpdateKind::sync);
    Node::Ptr removeNode (NodeID, UpdateKind = UpdateKind::sync);
    bool addConnection (const Connection&, UpdateKind = UpdateKind::sync);
    bool removeConnection (const Connection&, UpdateKind = UpdateKind::sync);
    bool disconnectNode (NodeID, UpdateKind = UpdateKind::sync);
    void clear (UpdateKind = UpdateKind::sync);

    // Rebuilds JUCE's graph (message thread) and makes a plan for it.
    void rebuild();

    void prepareToPlay (double rate, int block) override;
    void releaseResources() override;
    // Every node reset, and the plan's delay lines emptied: what last played is gone
    // (an export starts clean, 0097). Message thread, while nothing plays.
    void reset() override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessorGraph::processBlock;
    // Kalibre's own player and renders (0199, layer 3): a block on Kalibre's own
    // buffers, played as processBlock plays it (JUCE's graph, when it plays, on its
    // views of the same samples and a copy of the same MIDI bytes). Its MIDI is
    // taken and the block's left empty, as JUCE's graph leaves it.
    void playOwn (kf::audio::Buffer<float>&, kf::midi::Buffer&);

    // Off: the plan plays everything on the audio thread alone (still summing at
    // 64 bits, which JUCE's graph doesn't).
    void setParallel (bool);
    // Tests only: JUCE's own graph plays every block, the reference the plan is held to.
    std::atomic<bool> juceGraphOnly { false };
    bool isParallel() const { return parallel.load(); }
    // The threads besides the audio thread (0 when off or on one core).
    int workers() const { return workerCount.load(); }
    static int coresToUse();
    // How late the output is in the current plan (what reaches it), or -1 with no plan.
    int outputLatency() const;
    // How late the sound reaching each node is (by node uid), as delay compensation
    // counts it: the latest of its inputs (message thread).
    std::map<juce::uint32, int> latencyInto() const;
    // Called on the message thread after every rebuild (the engine lines automation up, 0096).
    std::function<void()> onRebuilt;

    // The audio device's workgroup, for the workers to join (device thread).
    void setWorkgroup (juce::AudioWorkgroup);

    // Nodes that must not run beside each other (the hardware insert's bus).
    std::function<bool (juce::AudioProcessor&)> runsAlone;

    // The MIDI room a node needs in a block, in bytes, when more than every node
    // is given (stage 2, layer 5): a track's source, from the busiest stretch of
    // its song. What a node is handed from several is the sum of theirs. Asked
    // on the message thread; a node's growing makes a new plan.
    std::function<int (juce::AudioProcessor&)> midiRoomOf;
    // Told each node's room once a plan is made (message thread), for a node that keeps
    // MIDI buffers of its own: a plug-in played in pieces (TimedPlugin).
    std::function<void (juce::AudioProcessor&, int)> madeMidiRoom;

    // Tests and the window: MIDI messages left out of a block for want of room,
    // never made room for on the audio thread (layer 5).
    std::atomic<int> midiDropped { 0 };

    // Tests: blocks played by the plan, and how many threads took part in the last one.
    std::atomic<int> blocksByPlan { 0 }, threadsInLastBlock { 0 };
    std::atomic<int> blocksByJuce { 0 };   // tests: blocks JUCE's graph played (none with Kalibre's own)
    std::atomic<int> parks { 0 };   // how often a helper went to sleep for want of work (0142; tests)

    struct Plan;
    kf::String describePlan() const;   // tests: each node, its latency and delayed inputs

private:
    const bool own;
    // Every part, by id: the graph's own with Kalibre's (message thread), else standing for JUCE's.
    std::map<juce::uint32, Node::Ptr> parts;
    std::set<Connection> ownConnections;   // Kalibre's own graph's connections
    juce::uint32 lastId = 0;
    bool legal (const Connection&) const;
    // Kalibre's own graph: the settings its nodes are prepared with, and which are.
    std::mutex ownLock;
    std::optional<std::pair<double, int>> ownSettings;
    std::set<juce::uint32> ownPrepared;
    void prepareOwnNodes();            // as JUCE's graph does on a rebuild (ownLock held)
    void topologyChanged (UpdateKind);

    std::atomic<bool> parallel { true };
    std::atomic<Plan*> current { nullptr };
    // The plan to play a block of n samples with, or nullptr for JUCE's graph (audio thread).
    Plan* planFor (int n);
    void playPlan (Plan&, kf::audio::Buffer<float>&, const kf::midi::Buffer&);
    // A block from JUCE's player seen as Kalibre's, and from Kalibre's as JUCE's,
    // made big enough when the graph is (never grown while playing).
    kf::audio::Buffer<float> ownView;
    kf::midi::Buffer ownMidi;
    juce::MidiBuffer juceMidi;
    static constexpr int midiInRoom = 1 << 16;
    std::atomic<int> busy { 0 };
    std::unique_ptr<Plan> owned;                 // the plan `current` points to (message thread)
    // Kalibre's own graph: plans whose delay lines a newer plan takes on at its first
    // block (a change isn't heard), kept until it has (message thread).
    std::vector<std::unique_ptr<Plan>> retired;
    std::atomic<bool> needsPlan { false }, prepared { false };
    // Counts every prepare and release: a plan is used only with the settings it was made for.
    std::atomic<int> settingsVersion { 0 };
    std::vector<juce::int64> signature;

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
    juce::AudioWorkgroup workgroup;
    std::atomic<int> workgroupVersion { 0 };

    void refresh();            // JUCE's graph rebuilt (its nodes prepared), then a plan made
    void buildPlan (int version);
    void install (std::unique_ptr<Plan>);
    void startWorkers();
    void stopWorkers();
    std::vector<juce::int64> currentSignature();
    void timerCallback() override;
    void work (Plan&, int numSamples, int who);
    friend class Worker;
};

} // namespace kal
