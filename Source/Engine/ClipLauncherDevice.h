/*
    ClipLauncherDevice - the Clip Launcher (decision 0152): a grid of sound
    files that play over and over in time with the song while it plays, the
    instrument of a Clip Launcher track (Track > Add Clip Launcher Track),
    which can't be changed.

    Each clip is read into memory at the device's rate when it's put in a
    slot, and played stretched like tape to its length in the song's beats,
    locked to the song's position: at quarter note q a clip `beats` long is
    at launcher::placeIn (q, beats) of its way through. So one switched on
    while the song plays comes in where it would have been, the loop range
    and a jump keep it in step, and a stopped song is silent. A clip switched
    on or off fades in or out over 5 ms, so it never clicks.

    The audio thread is handed the grid whole through `Swap`: it never locks
    or allocates. The clips are added at 64 bits and rounded once (0081).

    A sample dropped on a slot is read for its tempo (its name's, else its
    hits'), which sets how many beats it is; a clip from the arrangement is
    rendered to audio first by the app (`dropClip`), a MIDI clip through its
    track's plug-ins.
*/

#pragma once

#include "ClipLauncher.h"
#include "Model.h"
#include "Swap.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <functional>
#include <map>

namespace kal
{

PluginRef clipLauncherRef();

class ClipLauncherProcessor : public juce::AudioPluginInstance
{
public:
    ClipLauncherProcessor();
    ~ClipLauncherProcessor() override = default;

    static constexpr int slotCount = launcher::maxColumns * launcher::maxRows;

    // Message thread ------------------------------------------------------------
    const launcher::Grid& grid() const { return current; }
    // The grid as given: sounds that changed are read, the rest kept. A clip whose
    // file can't be read stays, silent; `problems` says why.
    void setGrid (launcher::Grid, juce::StringArray* problems = nullptr);
    bool loaded (int column, int row) const;          // its sound is in memory
    // A sound file into a slot, its length in beats from its tempo or the song's. One undo step.
    void dropFile (int column, int row, const juce::String& path);
    // Where the song is now, for the window: playing, and the quarter note.
    bool songPlaying() const { return playingNow.load(); }
    double songPpq() const { return ppqNow.load(); }
    std::function<void()> onGridChanged;              // its window's

    // Set by the app. An edit as one undo step; without it, done at once.
    static std::function<void (ClipLauncherProcessor&, const juce::String& label, std::function<void()> change)> edit;
    // A clip from the arrangement dropped on a slot: rendered to audio and put there.
    static std::function<void (ClipLauncherProcessor&, Id clip, int column, int row)> dropClip;
    // The song's tempo where the cursor is (a dropped sample with no tempo of its own takes it).
    static std::function<double()> songBpm;
    static std::function<void (const juce::String&, bool warning)> say;
    void perform (const juce::String& label, std::function<void()> change);

    //==========================================================================
    const juce::String getName() const override { return "Clip Launcher"; }
    void fillInPluginDescription (juce::PluginDescription&) const override;
    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    void reset() override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    double getTailLengthSeconds() const override { return 0.0; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override;
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // A sound file read whole, at `rate`, stereo; at most `maxSeconds` long.
    static std::shared_ptr<const juce::AudioBuffer<float>> readSound (const juce::String& path, double rate, juce::String& error,
                                                                      double* sourceSeconds = nullptr, double maxSeconds = 180.0);

private:
    using Sound = std::shared_ptr<const juce::AudioBuffer<float>>;

    // What the audio thread plays, made whole on the message thread.
    struct Data
    {
        std::array<Sound, slotCount> sounds;         // null: nothing to play
        std::array<double, slotCount> beats {};
        std::array<double, slotCount> gain {};       // 0 when off
    };

    launcher::Grid current;
    std::array<Sound, slotCount> sounds;
    std::array<std::string, slotCount> soundFiles;
    std::map<std::string, Sound> cache;
    Swap<Data> data;

    // The audio thread's own.
    std::array<double, slotCount> level {};          // each clip's fade, 0..1
    std::array<const void*, slotCount> playingSound {};
    std::array<std::vector<double>, 2> sum;
    double rate = 48000;
    double fadeStep = 1.0 / 240.0;
    std::atomic<bool> playingNow { false };
    std::atomic<double> ppqNow { 0.0 };

    void post();
    void render (const Data&, juce::AudioBuffer<float>&, int from, int n, double ppq, double perSample, bool playing);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ClipLauncherProcessor)
};

} // namespace kal
