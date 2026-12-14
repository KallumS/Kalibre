/*
    kf::audio::Processor - something that plays a block of sound, Kalibre's
    own (stage 6, decision 0199, layer 3). docs/framework/processor.md
    explains it in full.

    What a device answers: its name, its channels in and out, getting ready to
    play (the rate and the longest block), playing a block (Kalibre's own
    buffers: kf::audio::Buffer, kf::midi::Buffer), how late its sound comes
    out (its latency, and saying when that changes), how long it rings on,
    whether it takes or makes MIDI, and its state as bytes. JUCE's
    AudioProcessor's names, so a device moves over by changing what it
    derives from and its buffers' types.

    Until the graph is Kalibre's own, the engine holds each one in a JUCE
    processor (Source/Engine/OwnProcessor.h) that hands it JUCE's samples and
    MIDI as Kalibre's, the very same bytes.

    No JUCE. processBlock runs on the audio thread: it mustn't allocate, lock
    or wait. The rest on the message thread.
*/

#pragma once

#include "AudioBuffer.h"
#include "MidiBuffer.h"
#include "Text.h"

#include <atomic>
#include <cstdint>
#include <functional>
#include <vector>

namespace kf::audio
{

class Processor
{
public:
    // Its channels in and out (0: none). Kalibre's graph connects them by number.
    struct Layout { int inputs = 2, outputs = 2; };

    virtual ~Processor() = default;

    virtual String getName() const = 0;
    virtual Layout layout() const { return {}; }

    virtual void prepareToPlay (double sampleRate, int maximumBlockSize) { (void) sampleRate; (void) maximumBlockSize; }
    virtual void releaseResources() {}
    // A block: its sound in the buffer, played in place; its MIDI in, and out.
    virtual void processBlock (Buffer<float>& audio, midi::Buffer& midi) = 0;

    virtual double getTailLengthSeconds() const { return 0; }
    virtual bool acceptsMidi() const { return false; }
    virtual bool producesMidi() const { return false; }

    // How late its sound comes out, in samples. Changing it tells whoever holds it.
    int getLatencySamples() const noexcept { return latency.load(); }
    void setLatencySamples (int samples)
    {
        if (latency.exchange (samples) != samples && latencyChanged) latencyChanged();
    }
    std::function<void()> latencyChanged;   // set by whoever holds it (the message thread)

    // Its state, to keep with the song and give back.
    virtual std::vector<std::uint8_t> getState() const { return {}; }
    virtual void setState (const std::uint8_t* data, std::size_t size) { (void) data; (void) size; }

private:
    std::atomic<int> latency { 0 };
};

} // namespace kf::audio
