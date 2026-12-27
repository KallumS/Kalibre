/*
    MorphProcessor - the X/Y pad device (decision 0018).

    Four corners, each a plug-in or a sample. Drag the point between them and
    what you hear morphs: plug-in corners are all fed the same sound and MIDI
    and mixed by the pad's weights (VST-Morpher's arithmetic); sample corners
    are played by the track's notes, pitched from middle C, and mixed the
    same way. X and Y are ordinary parameters, so they can be automated,
    modulated and picked up by "last touched".

    Every corner always runs and is held back to line up with the slowest
    one, so a morph never combs (VST-Morpher's decision 0005).
*/

#pragma once

#include <array>
#include <atomic>

#include "AudioBuffer.h"
#include "MidiBuffer.h"
#include "Locks.h"
#include "DeviceInstance.h"
#include "Maths.h"
#include "Parameter.h"
#include "Processor.h"
#include "Model.h"
#include "Files.h"
#include <array>


namespace kal { class PluginWindow; }

namespace kal
{

class PluginManager;

std::unique_ptr<DeviceInstance> makeBuiltIn (const PluginRef&, PluginManager&);
// How many blocks each of the tests' "test-count:0" to "test-count:7" devices has played.
std::array<std::atomic<int>, 8>& blocksCounted();
PluginRef morphRef();

// X and Y: plain 0-1 parameters a host can automate.
// X or Y: 0 to 1, said as a percentage. Kalibre's own (stage 6, 0199 layer 3).
class MorphParameter : public kf::audio::Parameter
{
public:
    MorphParameter (kf::String i, kf::String n, float v) : Parameter (std::move (i), 0, std::move (n)), value (v), initial (v) {}
    float get() const { return value.load(); }
    void operator= (float v) { value = kf::limit (0.0f, 1.0f, v); }
    float getValue() const override { return value.load(); }
    void setValue (float v) override { value = kf::limit (0.0f, 1.0f, v); }
    float getDefaultValue() const override { return initial; }
    kf::String getText (float v, int) const override { return kf::String (kf::roundToInt (v * 100)) + "%"; }
    float getValueForText (const kf::String& t) const override { return t.getFloatValue() / 100.0f; }

private:
    std::atomic<float> value;
    float initial;
};

// Kalibre's own processor (stage 6, 0199 layer 3), held by its DeviceInstance;
// its corners' plug-ins are JUCE's still (layer 4).
class MorphProcessor : public kf::audio::Processor
{
public:
    explicit MorphProcessor (PluginManager&);
    ~MorphProcessor() override;

    struct Corner
    {
        enum class Kind { Empty, Plugin, Sample };
        Kind kind = Kind::Empty;
        PluginRef ref;
        std::unique_ptr<DeviceInstance> plugin;
        kf::File file;
        kf::audio::Buffer<float> sample;
        double sampleRate = 48000;
        kf::String name() const;
    };

    // Message thread.
    bool loadPlugin (int corner, const PluginRef&, kf::String& error);
    bool loadSample (int corner, const kf::File&, kf::String& error);
    void clearCorner (int corner);
    const Corner& corner (int i) const { return corners[(size_t) i]; }

    MorphParameter* x = nullptr;
    MorphParameter* y = nullptr;

    // Shown by the app: choose a plug-in for a corner (set by the device rack).
    static std::function<void (std::function<void (const PluginRef&)>)> choosePlugin;

    //==========================================================================
    kf::String getName() const override { return "X/Y Morph"; }
    Layout layout() const override { return { 2, 2 }; }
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

    std::function<void()> onCornersChanged;

    // A corner's plug-in in a window of its own (asked for, 0114): opened when it's
    // loaded from the device's window, and by clicking its letter; never inside the
    // device's own window. Message thread.
    void showCornerWindow (int corner);
    void closeCornerWindow (int corner);
    bool cornerWindowOpen (int corner) const { return windows[(size_t) corner] != nullptr; }
    PluginWindow* cornerWindow (int corner) { return windows[(size_t) corner].get(); }   // tests
    std::function<void()> onWindowsChanged;

private:
    PluginManager& plugins;
    std::array<Corner, 4> corners;
    std::array<std::unique_ptr<PluginWindow>, 4> windows;   // Kalibre's own (0197 layer 7)
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);
    kf::CriticalSection cornerLock;   // taken by the audio thread only with tryEnter

    struct Voice { int corner = -1; int note = -1; double pos = 0, step = 1; float gain = 0; bool releasing = false; float fade = 1; };
    std::array<Voice, 32> voices;

    kf::audio::Buffer<float> scratch, sum;
    kf::midi::Buffer scratchMidi;
    std::array<kf::audio::Buffer<float>, 4> delayLines;
    std::array<int, 4> delayWrite {};
    double rate = 48000;
    int block = 512;

    void updateLatency();
    void renderSamples (kf::audio::Buffer<float>&, const kf::midi::Buffer&, const std::array<float, 4>& w);
};

} // namespace kal
