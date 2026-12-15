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
      from then on: hasGone(), and onGone on the message thread (layer 4:
      the message line says which and why, whyGone(), from the report its
      helper wrote, crashReport(); Load Again makes it afresh with the
      settings last kept, plus the knobs turned since, changedSinceKept()).
    - States: the last one Kalibre kept or set is kept here too, so a stand-in
      whose helper has gone still gives it (a save after a crash keeps them).
    - Parameters: a stand-in each (ApartParameter), whose value is mirrored
      in the shared memory. Setting one is seen by the helper on its next
      call; the plug-in's own changes and gestures reach Kalibre's listeners
      after the call they happened in, on the audio thread, as an in-process
      plug-in's often do.
    - Everything else (states, programs, preparing, texts) is a control call,
      on the thread that asked; never the audio thread.

    - Its window (layer 3, PluginApartWindow.h): the stand-in's editor is
      the plug-in's size, and the helper shows the plug-in's own window over
      wherever Kalibre shows that editor.
*/

#pragma once

#include "Apart.h"
#include "Messages.h"
#include "Model.h"
#include "OwnTypes.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>

namespace kal
{
namespace wire { struct Window; }
class AraSession;

// The stand-in's editor (layer 3). The rack says where in it the plug-in is
// shown, cut to `area` and shrunk to fit (0058); elsewhere (a window of its
// own) it's shown where the editor is, as it is.
class PluginApartEditor : public juce::AudioProcessorEditor
{
public:
    using juce::AudioProcessorEditor::AudioProcessorEditor;
    virtual void showIn (juce::Component* area, juce::Point<int> offset, float scale) = 0;
    // A picture of the plug-in's window as its helper shows it (Kalibre can't read another
    // program's window from the screen): for the browser's pictures (0138). Null if it can't.
    virtual juce::Image picture() = 0;
    // A file handed to the plug-in's own view, in its helper, as if dropped on it (Kontakt's
    // .nki, 0190): where it's shown, not Kalibre's window. `said` is what it did.
    virtual bool dropFile (const juce::File&, juce::Point<float> where, juce::String& said) = 0;
};

class PluginApart : public juce::AudioPluginInstance,
                    private kf::AsyncUpdater
{
public:
    // The helper: Kalibre's program run as `program --kalibre-plugin …`. Every
    // main() that can be a stand-in's program hands over to runHelper first.
    static constexpr const char* helperFlag = "--kalibre-plugin";
    static int runHelper (int argc, char* argv[]);
    static bool inHelper();   // true inside a helper: nothing there goes apart again

    // Starts a helper and opens the plug-in in it. Null, with `error`, if it couldn't.
    static std::unique_ptr<PluginApart> create (const PluginRef&, double sampleRate, int blockSize, kf::String& error);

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

    // Layer 4: why its helper went, in words ("a bad memory access"; "it was
    // ended"), from its report or how it ended. Waits up to a second for it to end.
    kf::String whyGone();
    const kf::File& crashReport() const { return report; }   // where its helper writes one, if it crashes
    const PluginRef& pluginRef() const { return ref; }
    // Since its settings were last kept (getStateInformation), the parameters
    // that moved, as they were when it went: all but those moved in its last
    // second, which may be what crashed it. Empty if nothing was kept since a state was set.
    std::vector<std::pair<int, float>> changedSinceKept() const;

    ~PluginApart() override;

    bool hasGone() const { return gone.load(); }
    int lateBlocks() const { return late.load(); }
    uint32_t soundCalls() const;   // calls made on the sound line so far (tests)
    bool inWorkgroup() const;      // its helper's playing thread is in Kalibre's audio workgroup, as of the last block (Mac; tests)
    bool hostedByKalibre() const { return ownHosting; }   // opened in its helper by Kalibre's own hosting, not JUCE's (layer 6)
    kf::apart::Helper& helperProcess() { return helper; }   // tests: to end it
    wire::Window& windowShared();                           // tests: where the helper shows its window

    // Its ARA session (layer 7), in its helper beside it: null if it doesn't offer ARA.
    // What startAra (AraHost.h) gives a plug-in apart.
    std::unique_ptr<AraSession> startAra (const std::string& archive, std::function<void()> onReady);

    //==========================================================================
    const juce::String getName() const override { return description.name; }
    void fillInPluginDescription (juce::PluginDescription& d) const override { d = description; }
    void prepareToPlay (double rate, int block) override;
    void releaseResources() override;
    void reset() override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    // Several parameter changes at their samples, all in one call (TimedPlugin's
    // automation, decision 0089): the helper cuts the block where they fall.
    // A parameter of -1 only cuts the block there (TimedPlugin's pieces, kept the same apart).
    void processBlockWithChanges (juce::AudioBuffer<float>&, juce::MidiBuffer&, const int* samples,
                                  const int* parameters, const float* values, int count);
    static constexpr int maxChangesPerCall = 4096;   // wire::maxChanges
    void setNonRealtime (bool offline) noexcept override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;   // the plug-in's own answer
    void processorLayoutsChanged() override;                           // and the plug-in's layout changed with it
    double getTailLengthSeconds() const override { return tail; }
    bool acceptsMidi() const override { return midiIn; }
    bool producesMidi() const override { return midiOut; }
    bool isMidiEffect() const override { return midiEffect; }
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return hasWindow; }
    int getNumPrograms() override { return (int) programNames.size(); }
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int) override;
    const juce::String getProgramName (int i) override { return i >= 0 && i < (int) programNames.size() ? toJuce (programNames[(size_t) i]) : juce::String(); }
    void changeProgramName (int, const juce::String&) override;
    void getStateInformation (juce::MemoryBlock&) override;   // JUCE's block, where JUCE asks
    void setStateInformation (const void*, int) override;

    // A control call: `op` with `in`, its answer in `out`. False, with the reason in `out`, if it failed.
    bool control (uint32_t op, const std::string& in, std::string& out, int64_t timeoutMicros = 30'000'000);

    struct Lines;   // the two lines and their doorbells (PluginApart.cpp)
    class Parameter;

private:
    PluginApart (std::unique_ptr<Lines>, kf::apart::Helper, const std::string& info, const BusesProperties&);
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
    std::vector<kf::String> programNames;
    int currentProgram = 0;
    double rate = 48000;

    void wentAway();     // gone: noted once, its time kept, told on the message thread

    PluginRef ref;
    kf::File report;
    std::string kept;                     // the settings last kept or set (on the message thread)
    std::vector<float> keptValues;        // its parameters when they were kept; empty after a set
    std::atomic<uint32_t> goneAt { 0 };   // kf::time::msCounter() when it went

    bool made = false;   // its buses are the plug-in's (a layout changed before then isn't sent)
    bool hasWindow = false;
    bool ownHosting = false;
    std::atomic<bool> gone { false }, offline { false };
    std::atomic<int> late { 0 }, latencyHeard { 0 };
    uint32_t pluginChangesSeen = 0;
    std::vector<uint32_t> fromPluginSeen, gesturesSeen;
    juce::MidiBuffer midiAnswer;
};

} // namespace kal
