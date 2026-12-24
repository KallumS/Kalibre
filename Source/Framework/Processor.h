/*
    kf::audio::Processor - something that plays a block of sound, Kalibre's
    own (stage 6, decision 0199, layer 3). docs/framework/processor.md
    explains it in full.

    What a device answers: its name, its channels in and out, getting ready to
    play (the rate and the longest block), playing a block (Kalibre's own
    buffers: kf::audio::Buffer, kf::midi::Buffer), how late its sound comes
    out (its latency, and saying when that changes), how long it rings on,
    whether it takes or makes MIDI (or is a MIDI effect), how the plug-in
    list knows it, where the song is during a block (its play head), its parameters (Parameter.h) and its
    state as bytes. JUCE's
    AudioProcessor's names, so a device moves over by changing what it
    derives from and its buffers' types.

    The engine holds each one in a kal::DeviceInstance, which Kalibre's own graph
    plays on Kalibre's own buffers (0199 layer 7, piece 5c).

    No JUCE. processBlock runs on the audio thread: it mustn't allocate, lock
    or wait. The rest on the message thread.
*/

#pragma once

#include "AudioBuffer.h"
#include "MidiBuffer.h"
#include "Parameter.h"
#include "Text.h"

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace kf::audio
{

// Where the song is, as the transport says, for a block (JUCE's PositionInfo):
// what isn't known is left out.
struct Position
{
    bool playing = false, recording = false, looping = false;
    std::optional<double> bpm, ppq, seconds;
    std::optional<std::int64_t> samples;
    struct Metre { int numerator = 4, denominator = 4; };
    std::optional<Metre> metre;
    struct Loop { double ppqStart = 0, ppqEnd = 0; };
    std::optional<Loop> loop;
    std::optional<double> barStartPpq;            // where the bar it's in began
    std::optional<std::int64_t> barCount;         // which bar that is, from 0
    std::optional<std::uint64_t> hostTimeNs;      // the system's clock, for the block's start
};

// Who knows where the song is: asked during a block, on the audio thread.
class PlayHead
{
public:
    virtual ~PlayHead() = default;
    virtual std::optional<Position> getPosition() const = 0;
};

class Processor
{
public:
    // How the plug-in list knows it, beyond its name.
    struct Description
    {
        String manufacturer, identifier, category;
        bool instrument = false;
        String descriptiveName;   // a longer name, if it has one
    };
    // A further set of channels (an instrument's second output, a sidechain input),
    // off until whoever plays it turns it on.
    struct Bus { String name; int channels = 2; bool onAtFirst = false; };
    // Its channels in and out (0: none), and any further sets. Kalibre's graph
    // connects them by number.
    struct Layout
    {
        int inputs = 2, outputs = 2;
        String inputName = "In", outputName = "Out";      // the main sets' names (a plug-in's own)
        bool inputOnAtFirst = true, outputOnAtFirst = true;
        std::vector<Bus> moreInputs, moreOutputs;
    };

    virtual ~Processor() = default;

    virtual String getName() const = 0;
    virtual Layout layout() const { return {}; }
    // Whether it can play with these channels in each set, its main one first (0: a
    // set turned off). Any, unless it says otherwise (as JUCE's).
    virtual bool supportsBuses (const std::vector<int>& inputs, const std::vector<int>& outputs) const
    {
        (void) inputs; (void) outputs;
        return true;
    }
    // Whether they can be set now, asked as they're set (a plug-in may try them on itself):
    // as supportsBuses unless it says otherwise (as JUCE's canApplyBusesLayout).
    virtual bool canApplyBuses (const std::vector<int>& inputs, const std::vector<int>& outputs) const
    {
        return supportsBuses (inputs, outputs);
    }
    // The channels in each set as they are now, main first, set by whoever plays it
    // before prepareToPlay. In a block's buffer each direction's sets follow one
    // another from channel 0, in this order.
    const std::vector<int>& inputBuses() const noexcept { return inBuses; }
    const std::vector<int>& outputBuses() const noexcept { return outBuses; }
    void setBuses (std::vector<int> inputs, std::vector<int> outputs)
    {
        const bool changed = inputs != inBuses || outputs != outBuses;
        inBuses = std::move (inputs);
        outBuses = std::move (outputs);
        if (changed) busesChanged();
    }
    // A set's first channel in the block's buffer.
    int busChannel (bool input, int bus) const noexcept
    {
        const auto& b = input ? inBuses : outBuses;
        int at = 0;
        for (int i = 0; i < bus && i < (int) b.size(); ++i) at += b[(size_t) i];
        return at;
    }
    int busChannels (bool input, int bus) const noexcept
    {
        const auto& b = input ? inBuses : outBuses;
        return bus >= 0 && bus < (int) b.size() ? b[(size_t) bus] : 0;
    }

    virtual void prepareToPlay (double sampleRate, int maximumBlockSize) { (void) sampleRate; (void) maximumBlockSize; }
    virtual void releaseResources() {}
    // Fall silent: what's ringing stopped, what's held let go (the transport jumped).
    virtual void reset() {}
    // A block: its sound in the buffer, played in place; its MIDI in, and out.
    virtual void processBlock (Buffer<float>& audio, midi::Buffer& midi) = 0;

    virtual double getTailLengthSeconds() const { return 0; }
    virtual bool tailNeverEnds() const { return false; }
    // Left out of blocks while it has nothing to play (decision 0202): whether whoever plays it
    // may, on its word about its tail; whether its last block said it has nothing more (a CLAP's
    // sleep); and how often something's been asked of it (a knob, settings, a preset, its own
    // word), counted, so it's played again. Any thread.
    virtual bool mayRest() const { return false; }
    virtual bool saysItSleeps() const { return false; }
    void wake() noexcept { woken.fetch_add (1, std::memory_order_release); }
    std::uint32_t timesWoken() const noexcept { return woken.load (std::memory_order_acquire); }
    virtual bool acceptsMidi() const { return false; }
    virtual bool producesMidi() const { return false; }
    virtual bool isMidiEffect() const { return false; }   // MIDI in and out, no sound
    virtual Description describe() const { return {}; }
    // A block while bypassed: false if it has no way of its own, and whoever plays it
    // passes the sound through (JUCE's processBlockBypassed): a plug-in's own bypass, a
    // wrapper keeping its plug-in's delay (TimedPlugin).
    virtual bool processBlockBypassed (Buffer<float>& audio, midi::Buffer& midi) { (void) audio; (void) midi; return false; }
    // Rendering faster than real time (a bounce): set by whoever plays it, before prepareToPlay.
    virtual void setNonRealtime (bool offline) noexcept { nonRealtime = offline; }
    bool isNonRealtime() const noexcept { return nonRealtime.load(); }

    // Its track gives every note a channel of its own (MPE, 0042): a plug-in that can be told of
    // each note by itself is (0208; kf::midi::PerNote). Any thread; heard from the next block.
    virtual void setPerNote (bool on) noexcept { perNote.store (on, std::memory_order_relaxed); }
    bool isPerNote() const noexcept { return perNote.load (std::memory_order_relaxed); }

    // The transport, during a block; null when nothing says (set by whoever plays it).
    const PlayHead* getPlayHead() const noexcept { return playHead.load(); }
    void setPlayHead (const PlayHead* p) noexcept { playHead.store (p); }

    // How late its sound comes out, in samples. Changing it tells whoever holds it.
    int getLatencySamples() const noexcept { return latency.load(); }
    void setLatencySamples (int samples)
    {
        if (latency.exchange (samples) != samples && latencyChanged) latencyChanged();
    }
    std::function<void()> latencyChanged;   // set by whoever holds it (the message thread)
    // It asks for this many channels in its main sets, the others off, and this rate (as
    // JUCE's setPlayConfigDetails, called from inside a plug-in's hosting): set by whoever
    // holds it, which sets its buses as asked.
    std::function<void (int inputs, int outputs, double sampleRate, int blockSize)> channelsAsked;

    // Its knobs, switches and choices, in order: each told its place (its index).
    void addParameter (std::unique_ptr<Parameter> p)
    {
        p->setParameterIndex ((int) parameters.size());
        pointers.push_back (p.get());
        parameters.push_back (std::move (p));
    }
    const std::vector<Parameter*>& getParameters() const noexcept { return pointers; }

    // Its settings changed: its own (not a parameter's: a drum kit edited), or all at
    // once (a song's given back). Whoever holds it is told (the engine saves the first).
    // parameterInfo: its programs, or its parameters' names and values, changed (a plug-in's own);
    // parameterNames: only its parameters' names and units.
    enum class Changed { settings, all, parameterInfo, parameterNames };
    std::function<void (Changed)> stateChanged;   // set by whoever holds it
    void tellStateChanged (Changed c) { if (stateChanged) stateChanged (c); }

    // Its presets (a factory's sounds), chosen by number: one with no name when it has none.
    virtual int getNumPrograms() const { return 1; }
    virtual int getCurrentProgram() const { return 0; }
    virtual void setCurrentProgram (int index) { (void) index; }
    virtual String getProgramName (int index) const { (void) index; return {}; }

    // Its state, to keep with the song and give back.
    virtual std::vector<std::uint8_t> getState() const { return {}; }
    virtual void setState (const std::uint8_t* data, std::size_t size) { (void) data; (void) size; }

protected:
    // Its sets' channels were set differently (JUCE's processorLayoutsChanged): a plug-in
    // played elsewhere passes them on (PluginApart). The message thread.
    virtual void busesChanged() {}
    // All its parameters let go, to be given again (a plug-in's own list made anew).
    void clearParameters() { pointers.clear(); parameters.clear(); }

private:
    std::atomic<int> latency { 0 };
    std::atomic<std::uint32_t> woken { 0 };
    std::atomic<bool> nonRealtime { false }, perNote { false };
    std::atomic<const PlayHead*> playHead { nullptr };
    std::vector<std::unique_ptr<Parameter>> parameters;
    std::vector<Parameter*> pointers;
    std::vector<int> inBuses, outBuses;
};

} // namespace kf::audio
