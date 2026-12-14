/*
    OwnPlayer - the sound card's blocks played through Kalibre's graph, on
    Kalibre's own buffers and MIDI (stage 6, decision 0199, layer 3), in place
    of JUCE's AudioProcessorPlayer, which does the same with JUCE's.

    As JUCE's: the graph is given the device's channels (or the nearest layout
    it takes), prepared when the device starts and let go when it stops; each
    block, the device's outputs are the graph's buffer (more channels, if it
    has more, from a buffer of its own), the inputs copied in (one input to
    every channel the graph takes in; none, silence), outputs the graph
    doesn't fill silenced; the MIDI that came since the last block placed in
    it by Kalibre's own collector (kf::midi::Collector, JUCE's sums, no lock);
    nothing played while the graph is suspended. The graph has its own play
    head (the engine), so no other is given it.

    Kalibre's graph uses it; JUCE's (KALIBRE_JUCE_GRAPH=on) JUCE's player.
*/

#pragma once

#include "Locks.h"
#include "AudioBuffer.h"
#include "MidiBuffer.h"
#include "MidiCollector.h"
#include "ParallelGraph.h"

#include <juce_audio_devices/juce_audio_devices.h>

#include <algorithm>
#include <cstring>
#include <vector>

namespace kal
{

class OwnPlayer
{
public:
    static constexpr int midiRoom = 1 << 16;

    explicit OwnPlayer (kf::midi::Collector::Clock clock = &kf::midi::Collector::steadyMs) : collector (clock)
    {
        midi.ensureSize ((size_t) midiRoom);
    }
    ~OwnPlayer() { setGraph (nullptr); }

    kf::midi::Collector& getCollector() { return collector; }

    // Message thread (or the device's, before it starts): the graph to play, prepared if a device is running.
    void setGraph (ParallelGraph* g)
    {
        const kf::ScopedLock sl (lock);
        if (graph == g) return;
        if (g != nullptr && rate > 0 && block > 0)
        {
            processorChannels = suitableFor (*g);
            g->setPlayConfigDetails (processorChannels.ins, processorChannels.outs, rate, block);
            g->prepareToPlay (rate, block);
        }
        auto* old = prepared ? graph : nullptr;
        graph = g;
        prepared = true;
        resize();
        if (old != nullptr) old->releaseResources();
    }

    // As JUCE's player's audioDeviceAboutToStart.
    void aboutToStart (double sampleRate, int blockSize, int inputs, int outputs)
    {
        const kf::ScopedLock sl (lock);
        rate = sampleRate;
        block = blockSize;
        deviceChannels = { inputs, outputs };
        resize();
        collector.reset (rate);
        if (graph != nullptr)
        {
            if (prepared) graph->releaseResources();
            auto* g = graph;
            setGraph (nullptr);
            setGraph (g);
        }
    }

    void stopped()
    {
        const kf::ScopedLock sl (lock);
        if (graph != nullptr && prepared) graph->releaseResources();
        rate = 0;
        block = 0;
        prepared = false;
        temp.setSize (1, 1);
    }

    // The device's thread: one block (JUCE's audioDeviceIOCallbackWithContext).
    void play (const float* const* ins, int numIns, float* const* outs, int numOuts, int n)
    {
        const kf::ScopedLock sl (lock);
        midi.clear();
        collector.take (midi, n, midiRoom);
        const int total = std::max (processorChannels.ins, processorChannels.outs);
        const auto bytes = (size_t) n * sizeof (float);
        int tempIndex = 0;
        for (int i = 0; i < total && i < (int) channels.size(); ++i)
        {
            auto*& c = channels[(size_t) i];
            c = i < numOuts ? outs[i] : temp.getWritePointer (tempIndex++);
            if (numIns == 1 && i < processorChannels.ins) std::memcpy (c, ins[0], bytes);
            else if (i < numIns) std::memcpy (c, ins[i], bytes);
            else std::memset (c, 0, bytes);
        }
        for (int i = total; i < numOuts; ++i) std::memset (outs[i], 0, bytes);
        if (graph != nullptr && total <= (int) channels.size())
        {
            const kf::ScopedLock sl2 (graph->getCallbackLock());
            if (! graph->isSuspended())
            {
                buffer.setDataToReferTo (channels.data(), total, n);
                graph->playOwn (buffer, midi);
                return;
            }
        }
        for (int i = 0; i < numOuts; ++i) std::memset (outs[i], 0, bytes);
    }

private:
    struct Channels { int ins = 0, outs = 0; };

    Channels suitableFor (const juce::AudioProcessor& p) const
    {
        // JUCE's findMostSuitableLayout.
        if (p.isMidiEffect()) return {};
        const Channels standard { p.getMainBusNumInputChannels(), p.getMainBusNumOutputChannels() };
        std::vector<Channels> layouts { deviceChannels };
        if (deviceChannels.ins == 0 || deviceChannels.ins == 1)
        {
            layouts.push_back ({ standard.ins, deviceChannels.outs });
            layouts.push_back ({ deviceChannels.outs, deviceChannels.outs });
        }
        for (const auto& c : layouts)
        {
            juce::AudioProcessor::BusesLayout l;
            l.inputBuses.add (juce::AudioChannelSet::canonicalChannelSet (c.ins));
            l.outputBuses.add (juce::AudioChannelSet::canonicalChannelSet (c.outs));
            if (p.checkBusesLayoutSupported (l)) return c;
        }
        return standard;
    }

    void resize()
    {
        const int most = std::max ({ deviceChannels.ins, deviceChannels.outs, processorChannels.ins, processorChannels.outs });
        channels.assign ((size_t) most, nullptr);
        temp.setSize (std::max (1, most), std::max (1, block));
        buffer.setSize (std::max (1, most), 1);   // its list of channels, made now
    }

    kf::CriticalSection lock;
    ParallelGraph* graph = nullptr;
    bool prepared = false;
    double rate = 0;
    int block = 0;
    Channels deviceChannels, processorChannels;
    std::vector<float*> channels;
    kf::audio::Buffer<float> temp, buffer;
    kf::midi::Buffer midi;
    kf::midi::Collector collector;
};

} // namespace kal
