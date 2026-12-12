/*
    kf::graph - the shape of Kalibre's audio graph, worked out by Kalibre's own
    code (decision 0193, layer 1 of stage 2). docs/framework/graph.md explains
    it in full, with what to do when it goes wrong.

    Given the nodes (by number), how they're connected and how late each one's
    output is (its plug-in's latency), `shapeOf` works out:

    - an order to play them in, each after everything that feeds it;
    - when rendering, which nodes can be heard at all (the rest aren't played);
    - how late the sound arriving at each node is (the latest of its inputs),
      and so the delay each connection needs so that every path meeting at a
      node lines up: plug-in delay compensation;
    - whether there's a loop (then there's no order, and the caller must not
      play it this way).

    Pure: no JUCE, no allocation after it returns, no threads. Called on the
    message thread when the graph is rebuilt; the audio thread only reads what
    the caller built from it. The same answer JUCE's graph gives (proved by the
    app's cancellation tests, Tests/App/TestNeutral.cpp, with it in use).
*/

#pragma once

#include <cstddef>
#include <vector>

namespace kf::graph
{

// Sound or MIDI from one node into another (several between the same two count once).
struct Connection
{
    int from = 0, to = 0;
};

struct Shape
{
    bool loop = false;               // a loop: no order (nothing else below is filled)
    std::vector<int> order;          // the nodes kept, each after all that feed it
    std::vector<bool> kept;          // by node: played (false: can't be heard, when rendering)
    std::vector<std::vector<int>> feeds, fedBy;   // by node, among those kept, smallest first
    std::vector<int> inLatency;      // by node: how late its inputs arrive (the latest of them)
    std::vector<int> outLatency;     // by node: how late its output is (inLatency + its own)

    // The delay a connection needs so its path lines up with the latest into the same node.
    int delayOn (const Connection& c) const { return inLatency[(std::size_t) c.to] - outLatency[(std::size_t) c.from]; }
};

// `latency`: each node's own (one per node; its size is the number of nodes). `heard`: the
// nodes whose output is heard (the graph's output); when `onlyHeard` (rendering), nodes that
// can't reach one aren't kept. Connections naming a node that isn't there, or a node to
// itself, are passed over.
Shape shapeOf (const std::vector<int>& latency, const std::vector<Connection>& connections,
               const std::vector<int>& heard, bool onlyHeard);

} // namespace kf::graph
