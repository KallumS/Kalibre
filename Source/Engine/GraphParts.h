/*
    GraphParts - a node of the audio graph as it's played: its buffers, what feeds it, the delay
    lines between, and the three steps of playing one (gather, play, listen).

    Used by the graph's plan (ParallelGraph) and by a track played ahead of the block
    (AheadTrack, decision 0204), so a node sounds the same whichever plays it.
*/

#pragma once

#include "AudioBuffer.h"
#include "Events.h"
#include "Maths.h"
#include "ParallelGraph.h"

#include <algorithm>
#include <atomic>
#include <bit>
#include <cstdint>
#include <memory>
#include <vector>

namespace kal
{
class AheadTrack;

namespace graph
{

struct Input { int src = 0, srcChannel = 0, channel = 0, line = -1; };

struct Part
{
    enum Kind { Processor, AudioIn, AudioOut, MidiIn, MidiOut, Ahead };
    GraphNode::Ptr node;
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
    std::shared_ptr<AheadTrack> ahead;      // a track's plug-ins, played ahead of the block (0204)
    bool putBack = false;                   // this block: left for later, a thread ahead being at it
    int leaving = -1;                       // one of a track's that was, and has to catch up first

    // Its channels' buffers, `most` samples long; or none, when they're given to it (AheadTrack).
    void makeBuffers (int most)
    {
        buffer.setSize (kf::largest (1, chans), kf::largest (1, most));
        quiet.assign ((size_t) chans, 0);
        zeroFor.assign ((size_t) chans, 0);
        buffer.clear();
        view.setSize (kf::largest (1, chans), 1);   // its list of channels made now, not while playing
        ptrs.clear();
        for (int ch = 0; ch < chans; ++ch) ptrs.push_back (buffer.getWritePointer (ch));
    }

    // Its inputs by channel, and room to add them at 64 bits where several meet.
    void sortInputs (int most)
    {
        std::stable_sort (audio.begin(), audio.end(), [] (const Input& a, const Input& b) { return a.channel < b.channel; });
        channelEnd.assign ((size_t) chans, 0);
        bool meet = false;
        size_t k = 0;
        for (int ch = 0; ch < chans; ++ch)
        {
            const size_t from = k;
            while (k < audio.size() && audio[k].channel == ch) ++k;
            channelEnd[(size_t) ch] = (int) k;
            meet = meet || k - from > 1;
        }
        if (meet) sum.assign ((size_t) most, 0.0);
    }
};

// A connection made later by plug-in delay compensation: a ring as long as the delay.
struct Line
{
    std::vector<float> ring, out;
    size_t pos = 0;
    size_t zeros = 0;                       // how many samples of silence went in last, to the ring's length
    // The connection it's on: a newer plan takes on what a line on the same one holds.
    std::uint32_t src = 0, dst = 0;
    int srcChannel = 0, dstChannel = 0;
    bool same (const Line& o) const { return src == o.src && dst == o.dst && srcChannel == o.srcChannel && dstChannel == o.dstChannel && ring.size() == o.ring.size(); }
    void takeOn (const Line& o)
    {
        std::copy (o.ring.begin(), o.ring.end(), ring.begin());
        pos = o.pos;
        zeros = o.zeros;
    }
    void empty() { std::fill (ring.begin(), ring.end(), 0.0f); pos = 0; zeros = ring.size(); }
    // `quiet`: what comes in is only silence. Null when what goes out is too: the ring
    // holds nothing else, so there's nothing to move (0203).
    const float* run (const float* in, int n, bool isQuiet)
    {
        const size_t d = ring.size();
        if (isQuiet && zeros >= d) return nullptr;
        zeros = isQuiet ? kf::smallest (d, zeros + (size_t) n) : 0;
        for (int i = 0; i < n; ++i)
        {
            out[(size_t) i] = ring[pos];
            ring[pos] = in[i];
            if (++pos == d) pos = 0;
        }
        return out.data();
    }
};

// What feeds it, gathered into its own channels. Every point where signals meet sums them at
// 64 bits (the audio engine's document), so mixing at any one point is neutral: one signal
// arrives unchanged, and a signal and its inverse cancel exactly however many meet. One that
// brings only silence is left out (0203): of hundreds of tracks, most are silent at any moment.
inline void gather (Part& it, const std::vector<Part>& items, std::vector<Line>& lines, int n)
{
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
                const float* from = src.ptrs[(size_t) in.srcChannel];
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

// MIDI added only within the room the buffer was made with (0193, layer 5): what doesn't
// fit is left out and counted, never made room for here, on the audio thread.
inline void addWithin (kf::midi::Buffer& to, int room, const kf::midi::Buffer& from, std::atomic<int>* dropped)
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

// The device itself, on what was gathered.
inline void playDevice (Part& it, int n, const kf::audio::PlayHead* playHead)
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
}

// What it left on each channel. Every bit of the channel gathered: none but signs set is
// silence. Sound shows in the first few.
inline void listen (Part& it, int n)
{
    for (int ch = 0; ch < it.chans; ++ch)
    {
        const float* x = it.ptrs[(size_t) ch];
        std::uint32_t bits = 0;
        for (int i = 0; i < n && (bits & 0x7fffffffu) == 0;)
            for (const int to = kf::smallest (n, i + 32); i < to; ++i) bits |= std::bit_cast<std::uint32_t> (x[i]);
        it.quiet[(size_t) ch] = (bits & 0x7fffffffu) == 0;
        it.zeroFor[(size_t) ch] = bits == 0 ? n : 0;
    }
}

} // namespace graph
} // namespace kal
