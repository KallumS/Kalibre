/*
    OwnProcessor - a processor of Kalibre's own (kf::audio::Processor) held as
    JUCE's, so JUCE's graph and every caller of JUCE's processors can play it
    (stage 6, decision 0199, layer 3). Devices move to Kalibre's own one at a
    time behind it; it goes when the graph and the hosts are Kalibre's own.

    A block goes over as the very same samples and MIDI bytes: Kalibre's
    buffer points at JUCE's channels (nothing copied), the MIDI's bytes are
    JUCE's MidiBuffer's own layout, and JUCE's "cleared" mark is carried in
    and back, so silence stays marked silence for whatever plays next.
    Its latency is told to JUCE's graph whenever it changes.

    kfOf<T> finds the device of Kalibre's own a JUCE processor holds.
*/

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "OwnTypes.h"
#include "Processor.h"

#include <algorithm>
#include <memory>

namespace kal
{

class OwnProcessor : public juce::AudioProcessor
{
public:
    explicit OwnProcessor (std::unique_ptr<kf::audio::Processor> p)
        : AudioProcessor (busesFor (p->layout())), own (std::move (p))
    {
        setLatencySamples (own->getLatencySamples());
        own->latencyChanged = [this] { setLatencySamples (own->getLatencySamples()); };
    }
    ~OwnProcessor() override { own->latencyChanged = nullptr; }

    kf::audio::Processor& get() noexcept { return *own; }
    const kf::audio::Processor& get() const noexcept { return *own; }

    const juce::String getName() const override { return toJuce (own->getName()); }

    void prepareToPlay (double rate, int block) override
    {
        const auto l = own->layout();
        const int channels = std::max ({ l.inputs, l.outputs, getTotalNumInputChannels(), getTotalNumOutputChannels(), 1 });
        // Room for its pointers and MIDI now, so a block never asks for memory.
        audio.setSize (channels, std::max (1, block));
        midi.ensureSize (1 << 16);
        own->prepareToPlay (rate, block);
    }
    void releaseResources() override { own->releaseResources(); }

    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer& m) override
    {
        // JUCE's samples, not copied; read without unmarking them cleared.
        const bool wasClear = b.hasBeenCleared();
        audio.setDataToReferTo (const_cast<float* const*> (b.getArrayOfReadPointers()), b.getNumChannels(), b.getNumSamples());
        if (wasClear) audio.clear();
        midi.setBytes (m.data.begin(), (std::size_t) m.data.size());
        own->processBlock (audio, midi);
        if (! audio.hasBeenCleared()) b.setNotClear();
        else if (! wasClear) b.clear();
        m.data.clearQuick();
        m.data.addArray (midi.bytes().data(), (int) midi.bytes().size());
    }

    double getTailLengthSeconds() const override { return own->getTailLengthSeconds(); }
    bool acceptsMidi() const override { return own->acceptsMidi(); }
    bool producesMidi() const override { return own->producesMidi(); }
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock& out) override
    {
        const auto state = own->getState();
        out.replaceAll (state.data(), state.size());
    }
    void setStateInformation (const void* data, int size) override
    {
        own->setState (static_cast<const std::uint8_t*> (data), (std::size_t) std::max (0, size));
    }

private:
    std::unique_ptr<kf::audio::Processor> own;
    kf::audio::Buffer<float> audio;
    kf::midi::Buffer midi;

    static juce::AudioChannelSet setOf (int n)
    {
        return n == 1 ? juce::AudioChannelSet::mono() : n == 2 ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::discreteChannels (n);
    }
    static BusesProperties busesFor (kf::audio::Processor::Layout l)
    {
        BusesProperties p;
        if (l.inputs > 0) p = p.withInput ("In", setOf (l.inputs));
        if (l.outputs > 0) p = p.withOutput ("Out", setOf (l.outputs));
        return p;
    }
};

// The device of Kalibre's own a JUCE processor holds, if it's one and of this kind.
template <typename T>
T* kfOf (juce::AudioProcessor* p) noexcept
{
    if (auto* o = dynamic_cast<OwnProcessor*> (p)) return dynamic_cast<T*> (&o->get());
    return nullptr;
}

} // namespace kal
