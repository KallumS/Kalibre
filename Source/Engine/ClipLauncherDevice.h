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

#include "AudioBuffer.h"
#include "Processor.h"
#include "Resampler.h"
#include "ClipLauncher.h"
#include "Model.h"
#include "Swap.h"


#include <array>
#include <atomic>
#include <functional>
#include <map>

namespace kal
{

PluginRef clipLauncherRef();

// Kalibre's own processor (stage 6, 0199 layer 3), held by its DeviceInstance.
class ClipLauncherProcessor : public kf::audio::Processor
{
public:
    ClipLauncherProcessor();
    ~ClipLauncherProcessor() override = default;

    static constexpr int slotCount = launcher::maxColumns * launcher::maxRows;

    // Message thread ------------------------------------------------------------
    const launcher::Grid& grid() const { return current; }
    // The grid as given: sounds that changed are read, the rest kept. A clip whose
    // file can't be read stays, silent; `problems` says why.
    void setGrid (launcher::Grid, std::vector<kf::String>* problems = nullptr);
    bool loaded (int column, int row) const;          // its sound is in memory
    // A sound file into a slot, its length in beats from its tempo or the song's. One undo step.
    void dropFile (int column, int row, const kf::String& path);
    // Where the song is now, for the window: playing, and the quarter note.
    bool songPlaying() const { return playingNow.load(); }
    double songPpq() const { return ppqNow.load(); }
    std::function<void()> onGridChanged;              // its window's

    // Set by the app. An edit as one undo step; without it, done at once.
    static std::function<void (ClipLauncherProcessor&, const kf::String& label, std::function<void()> change)> edit;
    // A clip from the arrangement dropped on a slot: rendered to audio and put there.
    static std::function<void (ClipLauncherProcessor&, Id clip, int column, int row)> dropClip;
    // The song's tempo where the cursor is (a dropped sample with no tempo of its own takes it).
    static std::function<double()> songBpm;
    static std::function<void (const kf::String&, bool warning)> say;
    void perform (const kf::String& label, std::function<void()> change);

    //==========================================================================
    kf::String getName() const override { return "Clip Launcher"; }
    Layout layout() const override { return { 0, 2 }; }
    Description describe() const override;
    void prepareToPlay (double, int) override;
    void reset() override;
    void processBlock (kf::audio::Buffer<float>&, kf::midi::Buffer&) override;
    double getTailLengthSeconds() const override { return 0.0; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    std::vector<std::uint8_t> getState() const override;
    void setState (const std::uint8_t*, std::size_t) override;

    // A sound file read whole, at `rate`, stereo; at most `maxSeconds` long.
    static std::shared_ptr<const kf::audio::Buffer<float>> readSound (const kf::String& path, double rate, kf::String& error,
                                                                      double* sourceSeconds = nullptr, double maxSeconds = 180.0);

private:
    // A clip's sound, got ready to be read at any tempo (0228: read in a straight line from one
    // sample to the next, it was rough and dull at any but its own).
    struct Loaded
    {
        explicit Loaded (std::shared_ptr<const kf::audio::Buffer<float>> s) : audio (std::move (s))
        {
            reader.prepare (audio->getArrayOfReadPointers(), 2, audio->getNumSamples());
            if (! meets()) loopFrom = -1.0;
        }
        // Whether its end leads into its start: no bigger a step than those just beside it. If it
        // doesn't, neither end is read into the other: its start is its own from the first sample.
        bool meets() const;
        std::shared_ptr<const kf::audio::Buffer<float>> audio;
        kf::dsp::LiveReader reader;
        double loopFrom = 0.0;
    };
    using Sound = std::shared_ptr<const Loaded>;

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
    bool wasPlaying = false;
    double lastPerSample = 0, carryOn = 0;                              // where the song would be next, for the fade when it stops
    std::array<std::vector<double>, 2> sum;
    double rate = 48000;
    double fadeStep = 1.0 / 240.0;
    std::atomic<bool> playingNow { false };
    std::atomic<double> ppqNow { 0.0 };

    void post();
    void render (const Data&, int from, int n, double ppq, double perSample, bool playing);

    ClipLauncherProcessor (const ClipLauncherProcessor&) = delete;
    ClipLauncherProcessor& operator= (const ClipLauncherProcessor&) = delete;
};

} // namespace kal
