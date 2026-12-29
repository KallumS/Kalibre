/*
    ScaleView, built in (decision 0093): the scale, with the chord being played
    named under it. Kalibre's own copy (stage 6, decision 0199, layer 4, the
    musician's choice): its processor and window were the family's JUCE plug-in
    (KallumS/ScaleView) compiled in, which can't be once JUCE is gone, so they
    are written again here on Kalibre's own processor and view, checked against
    the original (Tests/App/TestFamilyDevices.cpp: the same settings saved, to
    the byte; the same sound and MIDI passed on; the same picture). A change in
    ScaleView's own repository is made here by hand, as Trombolese's are
    (docs/UPDATING-ENGINES.md). Its chord reader, Core/ScaleModel.h, is shared
    with the rest of Kalibre still.

    It passes sound and MIDI through untouched, and notes what's sounding: the
    keys held, and those the sustain pedal is holding (Core/HeldNotes.h, the
    original's own file, 0249).
*/

#pragma once

#include "Model.h"
#include "DeviceInstance.h"
#include "Processor.h"
#include "HeldNotes.h"
#include "ScaleModel.h"

#include <atomic>
#include <cstdint>
#include <random>
#include <utility>
#include <vector>


namespace kal
{

PluginRef scaleViewRef();
std::unique_ptr<DeviceInstance> makeScaleView();
// A ScaleView with nothing chosen yet set to the song's scale (Kalibre's root
// and scale are numbered as ScaleView's, 0133).
void startScaleViewOn (DeviceInstance&, int root, int scale);

class ScaleViewDevice : public kf::audio::Processor
{
public:
    ScaleViewDevice();

    kf::String getName() const override { return "ScaleView"; }
    Description describe() const override;
    void prepareToPlay (double, int) override { held.clear(); wasPlaying = false; }   // what was held isn't sounding now
    void processBlock (kf::audio::Buffer<float>&, kf::midi::Buffer&) override;
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }   // the notes it reads go on to the instrument
    kf::String getProgramName (int) const override { return "Default"; }
    std::vector<std::uint8_t> getState() const override;
    void setState (const std::uint8_t* data, std::size_t size) override;

    // The selection: -1 for both when none is chosen (every circle the same colour).
    int getRootIndex() const noexcept { return rootIndex; }
    int getScaleIndex() const noexcept { return scaleIndex; }
    int getHighlightIndex() const noexcept { return highlightIndex; }
    bool getShowNoteNames() const noexcept { return showNoteNames; }
    bool getSimpleNames() const noexcept { return simpleNames; }
    // The lit circles and their names for the selection.
    scaleview::Key getKey() const;

    // The notes sounding, held by keys or the pedal, as two 64-bit masks the audio thread
    // writes and the window reads.
    using HeldMask = std::pair<std::uint64_t, std::uint64_t>;
    HeldMask getHeldMask() const noexcept { return held.sounding(); }
    // A mask's notes, lowest first. For the window, not the audio thread.
    static std::vector<int> notesIn (const HeldMask&);
    std::vector<int> getHeldNotes() const { return notesIn (getHeldMask()); }

    void setScale (int root, int scale);
    void clearScale() { setScale (-1, -1); }
    void setRandomScale();   // never the one showing
    void setHighlightIndex (int);
    void setShowNoteNames (bool);
    void setSimpleNames (bool);

    // The window's last size, so it opens again at it.
    std::pair<int, int> getEditorSize() const noexcept { return { editorWidth, editorHeight }; }
    void setEditorSize (int w, int h) noexcept { editorWidth = w; editorHeight = h; }

    // Counts each change of the selection or options, for the window to see.
    int changes() const noexcept { return changeCount.load(); }

private:
    void trackHeldNotes (const kf::midi::Buffer&) noexcept;
    void changed() { ++changeCount; }

    scaleview::HeldNotes held;
    bool wasPlaying = false;   // the audio thread's own
    int rootIndex = -1, scaleIndex = -1, highlightIndex = 0;
    bool showNoteNames = true, simpleNames = false;
    int editorWidth = 400, editorHeight = 200;
    std::atomic<int> changeCount { 0 };
    std::mt19937 random;
};

} // namespace kal
