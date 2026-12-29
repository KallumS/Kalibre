/*
    Instant Virtual Instrument's processor, Kalibre's own copy (stage 6,
    decision 0199, layer 4): the original's Plugin/PluginProcessor and
    Parameters (KallumS/Instant-Virtual-Instrument), on Kalibre's own
    processor, knobs, messages and files. The same 29 knobs, with their
    words; the same settings saved, to the byte (the knobs as the
    original's settings store writes them, and the sample in them as
    FLAC); the same messages; a sample analysed in the background, then
    built into an instrument the engine swaps in at the next block.

    Held by its DeviceInstance; its window is IviPanel.
    Change it as the original changes; Tests/App/TestIvi.cpp checks it.
*/
#pragma once

#include "MultisampleExporter.h"
#include "Messages.h"
#include "Processor.h"
#include "SpectralAnalyzer.h"
#include "SynthEngine.h"
#include "Threads.h"
#include "XmlElement.h"

#include <array>
#include <atomic>
#include <deque>
#include <mutex>
#include <optional>

namespace kal::ivi
{
namespace params
{
    inline constexpr const char* articulation  = "articulation";
    inline constexpr const char* layers        = "layers";
    inline constexpr const char* roundRobins   = "roundRobins";
    inline constexpr const char* lowKey        = "lowKey";
    inline constexpr const char* highKey       = "highKey";
    inline constexpr const char* variation     = "variation";
    inline constexpr const char* seed          = "seed";
    inline constexpr const char* rootNote      = "rootNote";
    inline constexpr const char* formant       = "formant";
    inline constexpr const char* brightness    = "brightness";
    inline constexpr const char* sourceDynamic = "sourceDynamic";
    inline constexpr const char* noise         = "noise";
    inline constexpr const char* partials      = "partials";
    inline constexpr const char* dynRange      = "dynRange";
    inline constexpr const char* velocityBlend = "velocityBlend";
    inline constexpr const char* dynSource     = "dynSource";
    inline constexpr const char* rrMode        = "rrMode";
    inline constexpr const char* attack        = "attack";
    inline constexpr const char* release       = "release";
    inline constexpr const char* glide         = "glide";
    inline constexpr const char* tremoloRate   = "tremoloRate";
    inline constexpr const char* pitchDrift    = "pitchDrift";
    inline constexpr const char* sustainMode   = "sustainMode";
    inline constexpr const char* gain          = "gain";
    inline constexpr const char* width         = "width";
    inline constexpr const char* polyphony     = "polyphony";
    inline constexpr const char* bendRange     = "bendRange";
    inline constexpr const char* ksBase        = "ksBase";
    inline constexpr const char* keyswitches   = "keyswitches";

    kf::String noteName (int note);
    kf::String dynamicMarking (float x);
}

// The keys held, for the window's keyboard, and the notes it plays, for the
// next block, as the original's keyboard keeps them. A key clicked is held at
// once; its note goes into the next block, placed by when it was clicked. The audio thread neither waits nor
// allocates: the clicks come through a ring.
class KeyboardState
{
public:
    // From the window (channels 1 to 16).
    void noteOn (int channel, int note, float velocity);
    void noteOff (int channel, int note, float velocity);
    void allNotesOff (int channel);   // 0 or less: every channel
    bool isNoteOn (int channel, int note) const noexcept;
    bool isNoteOnForChannels (int channelMask, int note) const noexcept;
    // From the audio thread: what was played noted, the clicks added.
    void processNextMidiBuffer (kf::midi::Buffer&, int startSample, int numSamples, bool injectIndirectEvents) noexcept;

private:
    struct Click { std::uint8_t bytes[3]; std::uint32_t time; };
    void noted (const std::uint8_t* data, int size) noexcept;
    void push (std::uint8_t status, int note, std::uint8_t velocity);
    std::array<std::atomic<std::uint16_t>, 128> held {};   // a bit for each channel
    std::array<Click, 512> clicks {};
    std::atomic<std::uint32_t> clicksIn { 0 }, clicksOut { 0 };
    std::mutex windowSide;   // only between the window's own calls
};

class IviDevice : public kf::audio::Processor,
                  public kf::ChangeBroadcaster,
                  private kf::AsyncUpdater,
                  private kf::Timer,
                  private kf::audio::Parameter::Listener
{
public:
    IviDevice();
    ~IviDevice() override;

    kf::String getName() const override { return "Instant Virtual Instrument"; }
    Layout layout() const override { return { 0, 2, "In", "Output" }; }
    Description describe() const override;
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void processBlock (kf::audio::Buffer<float>&, kf::midi::Buffer&) override;
    bool acceptsMidi() const override { return true; }
    double getTailLengthSeconds() const override { return 5.0; }
    kf::String getProgramName (int) const override { return "Default"; }
    std::vector<std::uint8_t> getState() const override;
    void setState (const std::uint8_t* data, std::size_t size) override;

    // ---- the window's (message thread) ------------------------------------
    // The line at the top of the window: what happened, and what to do next.
    struct Message
    {
        kf::String text;
        bool warning = false;
        bool canUndo = false;
    };
    void loadSampleFile (const kf::File& file);
    void loadDemo();
    void makeNewTakes();
    void undo();
    void dismissMessage();
    Message getMessage() const;
    void requestArticulation (int index);
    // Plays one cell of the library, that layer whatever the mod wheel says, until stopAudition.
    void audition (int key, int layer);
    void stopAudition (int key);
    std::shared_ptr<const SpectralModel> getModel() const;
    kf::String getSampleName() const;
    bool isAnalysing() const noexcept { return analysing.load(); }
    float getAnalysisProgress() const noexcept { return analysisProgress.load(); }
    // False, having said why, when the chosen articulation can't be exported.
    bool canExport (bool allArticulations);
    void startExport (const kf::File& folder, bool allArticulations);
    void cancelExport() { exportCancel = true; }
    bool isExporting() const noexcept { return exporting.load(); }
    float getExportProgress() const noexcept { return exportProgress.load(); }
    BuildSettings currentBuildSettings() const;
    EngineSettings currentEngineSettings() const;
    const SynthEngine& getEngine() const noexcept { return engine; }

    // A knob by its id (the original's apvts.getParameter), and its value as
    // the knob shows it (the original's getRawParameterValue).
    kf::audio::RangedParameter* parameter (const char* id) const;
    float rawValue (const char* id) const;

    KeyboardState keyboardState;
    static const std::vector<const char*>& structuralParams();

private:
    void parameterValueChanged (int index, float) override;
    void parameterGestureChanged (int, bool) override {}
    void handleAsyncUpdate() override;
    void timerCallback() override;
    void setSourceAudio (kf::audio::Buffer<float> mono, double sampleRate, const kf::String& name, bool keepForUndo);
    void startAnalysis();
    void rebuildInstrument();
    void say (const kf::String& text, bool warning = false, bool canUndo = false);
    void addJob (std::function<void()>);

    SynthEngine engine;

    // The knobs, kept as the original's AudioProcessorValueTreeState keeps them:
    // the value the processor reads (set when a knob changes, unless it hardly
    // did), and each knob's place in the tree of settings, which is saved. The
    // tree is the one last loaded, extra details and all, with a PARAM added for
    // a knob it lacked; a new one has a PARAM for each knob, in order of id.
    struct Knob
    {
        kf::audio::RangedParameter* parameter = nullptr;
        bool structural = false;
        std::atomic<float> raw { 0.0f };
        std::atomic<bool> needsUpdate { true }, listenersNeedCalling { true };
        kf::XmlElement* place = nullptr;   // its PARAM in the tree
    };
    std::vector<std::unique_ptr<Knob>> knobs;   // in the original's order
    std::vector<Knob*> knobsById;               // in order of id
    mutable std::recursive_mutex treeLock;
    std::unique_ptr<kf::XmlElement> tree;
    Knob* knob (const char* id) const;
    void connectKnobsToTree();
    void flushKnobsToTree() const;
    static void setDenormalisedValue (Knob&, float value);

    mutable std::mutex modelMutex;
    kf::audio::Buffer<float> sourceAudio;
    double sourceRate = 44100.0;
    kf::String sampleName;
    // A sample being tried: it becomes the source only once it has been analysed.
    struct Candidate
    {
        kf::audio::Buffer<float> audio;
        double rate = 44100.0;
        kf::String name;
        bool keepForUndo = false;
    };
    std::optional<Candidate> candidate;
    std::shared_ptr<const SpectralModel> model;

    // One job at a time, in turn, off the message thread (the original's ThreadPool of one).
    struct Worker;
    std::unique_ptr<Worker> worker;
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);
    std::atomic<int> analysisGeneration { 0 };
    std::atomic<bool> analysing { false };
    std::atomic<float> analysisProgress { 0.0f };
    std::atomic<bool> needsReanalysis { false }, needsRebuild { false };
    std::atomic<bool> exporting { false }, exportCancel { false };
    std::atomic<float> exportProgress { 0.0f };

    mutable std::mutex statusMutex;
    Message message;

    enum class UndoKind { none, sample, seed };
    UndoKind undoKind = UndoKind::none;
    kf::audio::Buffer<float> undoAudio;
    double undoRate = 44100.0;
    kf::String undoName;
    int undoSeed = 1;

    std::atomic<int> pendingArticulation { -1 };
    int lastArticulationParam = -1;
};

} // namespace kal::ivi
