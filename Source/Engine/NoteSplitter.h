/*
    NoteSplitter - the Note Splitter, a Kalibre MIDI effect (decision 0083):
    a chord's notes, top to bottom, each to another track's MIDI input. With
    four outputs, a four-note chord's top note goes to the track on output 1,
    the next down to output 2, the bottom to output 4 (Core/NoteSplit's rule).

    Which track each output goes to is the song's (Device::midiTo), set in the
    device's panel; the engine gives each output a node of its own
    (NoteSplitOutput) between the splitter and that track's Source, which
    takes what arrives as MIDI played in: heard, and recorded if the track is
    armed for MIDI. Everything the splitter hears goes on unchanged to its own
    track's instruments too.

    An output's node reads the messages the splitter routed this block; the
    graph plays it after the splitter (it hangs off the splitter's MIDI), so
    nothing is shared while both play (0078).
*/

#pragma once

#include "Model.h"
#include "NoteSplit.h"
#include "Processor.h"
#include <array>
#include <atomic>
#include <cstdint>

namespace kal
{

PluginRef noteSplitterRef();

// Kalibre's own processor (stage 6, 0199 layer 3), held as a JUCE plug-in by
// OwnProcessor; its panel is given by the app (DeviceInstance::setPanel).
class NoteSplitterProcessor : public kf::audio::Processor
{
public:
    NoteSplitterProcessor();

    std::atomic<int> outputCount { 4 };   // the engine keeps it to the song's
    std::atomic<Id> deviceId { 0 };       // which device it is, for its panel

    // What it routed in the last block it played, and which block that was.
    std::vector<NoteSplit::Message> routed;
    std::atomic<std::uint32_t> played { 0 };

    kf::String getName() const override { return "Note Splitter"; }
    Layout layout() const override { return { 0, 0 }; }
    Description describe() const override { return { "Kalibre", "note-splitter", "MIDI Effect", false }; }
    void prepareToPlay (double rate, int block) override;
    void processBlock (kf::audio::Buffer<float>&, kf::midi::Buffer&) override;
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return true; }

private:
    NoteSplit split;
    double rate = 48000;
    std::int64_t samples = 0;   // a clock that keeps going, for what counts as one chord
    bool wasPlaying = false;
};

// One output of a Note Splitter: the messages for it, into a track's MIDI input.
class NoteSplitOutput : public kf::audio::Processor
{
public:
    void set (NoteSplitterProcessor* from, int output) { source.store (from); index.store (output); }

    kf::String getName() const override { return "Note Splitter Output"; }
    Layout layout() const override { return { 0, 0 }; }
    void processBlock (kf::audio::Buffer<float>&, kf::midi::Buffer&) override;
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return true; }

private:
    std::atomic<NoteSplitterProcessor*> source { nullptr };
    std::atomic<int> index { 0 };
    std::uint32_t seen = 0;
    std::array<bool, 16 * 128> sounding {};
};

} // namespace kal
