/*
    PluginApart - a plug-in played in a helper process of its own, and the
    stand-in that takes its place in Kalibre (decision 0192, layer 2;
    docs/framework/plugins-apart.md).

    To the rest of Kalibre (the graph, TimedPlugin, the mixer, automation,
    the rack, states) the stand-in is a juce::AudioPluginInstance like any
    other. Behind it, the real plug-in runs in a helper: Kalibre's own program
    started again with helperFlag. They meet through two kf::apart lines
    (PluginApartWire.h): the sound, once a call, and control.

    - Sound: processBlock writes the block, its MIDI and the transport, calls,
      and reads the answer back in place. Past the deadline (a block's time,
      or for as long as it takes while offline) the call's sound is silence,
      counted in lateBlocks(). If the helper has gone, every call is silence
      from then on: hasGone(), and onGone on the message thread.
    - Parameters: a stand-in each (ApartParameter), whose value is mirrored
      in the shared memory. Setting one is seen by the helper on its next
      call; the plug-in's own changes and gestures reach Kalibre's listeners
      after the call they happened in, on the audio thread, as an in-process
      plug-in's often do.
    - Everything else (states, programs, preparing, texts) is a control call,
      on the thread that asked; never the audio thread.

    Not yet (layer 3): its window. hasEditor() is false, so the rack shows
    Kalibre's own panel of its controls.
*/

#pragma once

#include "Apart.h"
#include "Model.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>

namespace kal
{

class PluginApart : public juce::AudioPluginInstance,
                    private juce::AsyncUpdater
{
public:
    // The helper: Kalibre's program run as `program --kalibre-plugin …`. Every
    // main() that can be a stand-in's program hands over to runHelper first.
    static constexpr const char* helperFlag = "--kalibre-plugin";
    static int runHelper (int argc, char* argv[]);
    static bool inHelper();   // true inside a helper: nothing there goes apart again

    // Starts a helper and opens the plug-in in it. Null, with `error`, if it couldn't.
    static std::unique_ptr<PluginApart> create (const PluginRef&, double sampleRate, int blockSize, juce::String& error);

    // Which plug-ins go apart: KALIBRE_PLUGINS_APART is "all" (every plug-in from
    // a file: VST3, AU, CLAP, LV2, LADSPA; never ARA ones yet) or "none" (the default).
    // Tests set their own rule.
    static std::function<bool (const PluginRef&)>& rule();

    // How long the audio thread waits for an answer, in microseconds; 0 (the
    // default): the block's own length, or 60 s while offline. Tests that
    // compare sound bit for bit set it long, so a busy CI machine is never late.
    static std::atomic<int64_t> deadlineMicros;

    // Called on the message thread when a helper has gone (layer 4 shows it).
    static std::function<void (PluginApart&)> onGone;

    ~PluginApart() override;

    bool hasGone() const { return gone.load(); }
    int lateBlocks() const { return late.load(); }
    kf::apart::Helper& helperProcess() { return helper; }   // tests: to end it

    //==========================================================================
    const juce::String getName() const override { return description.name; }
    void fillInPluginDescription (juce::PluginDescription& d) const override { d = description; }
    void prepareToPlay (double rate, int block) override;
    void releaseResources() override;
    void reset() override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    // Several parameter changes at their samples, all in one call (TimedPlugin's
    // automation, decision 0089): the helper cuts the block where they fall.
    void processBlockWithChanges (juce::AudioBuffer<float>&, juce::MidiBuffer&, const int* samples,
                                  const int* parameters, const float* values, int count);
    void setNonRealtime (bool offline) noexcept override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;   // the plug-in's own answer
    void processorLayoutsChanged() override;                           // and the plug-in's layout changed with it
    double getTailLengthSeconds() const override { return tail; }
    bool acceptsMidi() const override { return midiIn; }
    bool producesMidi() const override { return midiOut; }
    bool isMidiEffect() const override { return midiEffect; }
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
    int getNumPrograms() override { return programNames.size(); }
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int) override;
    const juce::String getProgramName (int i) override { return programNames[i]; }
    void changeProgramName (int, const juce::String&) override;
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // A control call: `op` with `in`, its answer in `out`. False, with the reason in `out`, if it failed.
    bool control (uint32_t op, const juce::MemoryBlock& in, juce::MemoryBlock& out, int64_t timeoutMicros = 30'000'000);

    struct Lines;   // the two lines and their doorbells (PluginApart.cpp)
    class Parameter;

private:
    PluginApart (std::unique_ptr<Lines>, kf::apart::Helper, const juce::MemoryBlock& info, const BusesProperties&);
    void handleAsyncUpdate() override;
    void playPart (juce::AudioBuffer<float>&, juce::MidiBuffer& midi, int start, int length,
                   const int* samples, const int* parameters, const float* values, int count);
    void noticeThePluginsChanges();

    std::unique_ptr<Lines> lines;
    kf::apart::Helper helper;
    std::mutex controlLock;   // one control call at a time (never taken on the audio thread)

    juce::PluginDescription description;
    double tail = 0;
    bool midiIn = false, midiOut = false, midiEffect = false;
    juce::StringArray programNames;
    int currentProgram = 0;
    double rate = 48000;

    bool made = false;   // its buses are the plug-in's (a layout changed before then isn't sent)
    std::atomic<bool> gone { false }, offline { false };
    std::atomic<int> late { 0 }, latencyHeard { 0 };
    uint32_t pluginChangesSeen = 0;
    std::vector<uint32_t> fromPluginSeen, gesturesSeen;
    juce::MidiBuffer midiAnswer;
};

} // namespace kal
