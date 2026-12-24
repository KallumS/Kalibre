/*
    DrumMachine - Kalibre Drums (decision 0105): a kit of pads, each a sample
    or a plug-in (a drum synth), each played by its note; and a step pattern
    it plays with the song.

    Notes played to it (a clip's, a keyboard's) play the pads on those notes.
    Its own pattern plays while the song plays, from the song's start, round
    the loop on the very sample, swung as the drum grid swings; it's the drum
    grid's pattern (patterns::Grid), so dragged out to the timeline it's a
    clip the drum grid opens.

    Each pad's sample is read into memory at the device's rate when chosen; a
    pad's plug-in is hosted inside, as the Container hosts its plug-ins, sent
    the pad's plug-in note for each hit and its note-off after the step. Pads
    in a choke group stop each other (the closed hat stops the open one).

    The kit and pattern, and each plug-in's settings, are the device's saved
    state. Edits in its window go through `edit`, which the app makes one
    undo step each.
*/

#pragma once

#include "AudioBuffer.h"
#include "MidiBuffer.h"
#include "Locks.h"
#include "DeviceInstance.h"
#include "Processor.h"
#include "DrumKit.h"


#include <array>
#include <functional>
#include <map>

namespace kal
{

class PluginManager;

PluginRef drumsRef();

// A drum's sound read whole into memory at `rate` (30 seconds at most), so playing it
// is a copy; null, and `error` says why, when it can't be read. Drum Pads reads with it too.
std::shared_ptr<const kf::audio::Buffer<float>> readDrumSound (const std::string& path, double rate, kf::String& error);

// Kalibre's own processor (stage 6, 0199 layer 3), held by its DeviceInstance;
// its pads' plug-ins are JUCE's still (layer 4).
class DrumMachine : public kf::audio::Processor
{
public:
    explicit DrumMachine (PluginManager&);
    ~DrumMachine() override;

    // Message thread ------------------------------------------------------------
    const drumkit::Kit& kit() const { return current; }
    // The kit as given: samples and plug-ins that changed are loaded, the rest kept.
    // A pad whose sample or plug-in can't be loaded keeps it, silent; `problems` says why.
    // `changed` false: the same kit again (its samples read at a new rate), so the song isn't told it changed (UAT 22 December).
    void setKit (drumkit::Kit, std::vector<kf::String>* problems = nullptr, bool changed = true);
    DeviceInstance* padPlugin (int pad) const;
    bool padSounds (int pad) const;           // its sample or plug-in is loaded
    void audition (int pad, int velocity = 110);
    PluginManager& pluginManager() { return plugins; }

    std::atomic<int> playingStep { -1 };      // the pattern's step now, for the window; -1 stopped
    std::function<void()> onKitChanged;      // its window's

    // Set by the app. An edit in its window as one undo step; without it, done at once.
    static std::function<void (DrumMachine&, const kf::String& label, std::function<void()> change)> edit;
    // The musician's scanned sounds, for Random Samples.
    static std::function<const library::Index*()> sounds;
    // Says something in the message line.
    static std::function<void (const kf::String&, bool warning)> say;
    void perform (const kf::String& label, std::function<void()> change);

    //==========================================================================
    kf::String getName() const override { return "Kalibre Drums"; }
    Layout layout() const override { return { 0, 2 }; }
    Description describe() const override;
    void prepareToPlay (double, int) override;
    void releaseResources() override;
    void reset() override;
    void processBlock (kf::audio::Buffer<float>&, kf::midi::Buffer&) override;
    double getTailLengthSeconds() const override { return 2.0; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    std::vector<std::uint8_t> getState() const override;
    void setState (const std::uint8_t*, std::size_t) override;

private:
    using Sample = std::shared_ptr<const kf::audio::Buffer<float>>;
    struct Pad
    {
        Sample sample;                                     // at the device's rate
        std::string samplePath;                            // what `sample` was read from
        std::unique_ptr<DeviceInstance> plugin;
        PluginRef pluginRef;
        // The audio thread's.
        double pos = -1;                                   // the sample voice; < 0 silent
        float gain = 0;
        int offIn = -1;                                    // samples until the plug-in's note-off
        int heldNote = -1;
        kf::midi::Buffer midi;
    };
    struct Trigger { int at = 0, pad = 0, velocity = 0, gate = 0; bool off = false; };

    PluginManager& plugins;
    drumkit::Kit current;                                  // read by the audio thread under `lock`
    std::array<Pad, drumkit::maxPads> pads;
    kf::CriticalSection lock;                            // the audio thread only tries it
    std::map<std::string, Sample> sampleCache;             // message thread
    std::array<Trigger, 1024> triggers;
    int triggerCount = 0;
    kf::audio::Buffer<float> scratch;
    std::atomic<int> auditionPad { -1 }, auditionVelocity { 0 };
    double rate = 48000;
    int block = 512;

    Sample loadSample (const std::string& path, kf::String& error);
    void addTrigger (const Trigger&);
    void schedulePattern (int numSamples);
    void renderSamples (kf::audio::Buffer<float>&, int from, int to);
};

} // namespace kal
