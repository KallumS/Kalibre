/*
    LowerZone - under the tracks: the chosen track's devices, the chosen
    clip's editor (piano roll, drums, steps, Euclidean, notation), or the
    mixer. One at a time, chosen along its top; the divider above it sets its
    height, and with it the size of every plug-in window shown (decision 0002).
*/

#pragma once

#include "Messages.h"
#include "Controller.h"
#include "DeviceRack.h"
#include "MetersView.h"
#include "Uikf.h"
#include "Mixer.h"
#include "VideoView.h"
#include "OfflineFxView.h"
#include "NotationView.h"
#include "PatternEditors.h"
#include "PianoRoll.h"
#include "SampleEditor.h"
#include "Lively.h"
#include "Theme.h"

namespace kal
{

// Kalibre's own view (kf::ui, 0197, layer 2); its buttons JUCE's until layer 4.
class LowerZone : public kf::ui::View, private kf::ChangeListener
{
public:
    explicit LowerZone (Controller&);
    ~LowerZone() override;
    void paint (kf::draw::Canvas&) override;
    void paintOver (kf::draw::Canvas&) override;
    void resized() override;

    PianoRoll& pianoRoll() { return roll; }

private:
    Controller& c;
    theme::HouseButton devicesTab { "Devices", "The chosen track's plug-ins. (D)" };
    theme::HouseButton editorTab { "Editor", "The chosen clip's notes. (E)" };
    theme::HouseButton mixerTab { "Mixer", "Every track's volume, pan and sends. (X)" };
    theme::HouseButton metersTab { "Meters", "Spectrum, oscilloscope, phase and a tuner. (Y)" };
    theme::HouseButton videoTab { "Video", "The song's video, following the playhead." };
    theme::HouseButton rollTab { "Piano Roll", "Notes on a piano roll." };
    theme::HouseButton drumsTab { "Drums", "A grid of drum hits." };
    theme::HouseButton stepsTab { "Steps", "A step sequencer: one note a step." };
    theme::HouseButton euclidTab { "Euclidean", "Rhythms spread evenly over a number of steps." };
    theme::HouseButton notationTab { "Notation", "The notes on a staff." };
    theme::HouseButton gridButton { "1/16", "The grid: what notes and clips snap to, and how long a new note is." };
    theme::HouseButton snapButton { "Snap", "Snap to the grid. Hold " + kf::String (ui::words().command) + " while dragging to move freely.", true };
    // Right-click: Quantise or Context Quantise (0180).
    struct MenuButton : public theme::HouseButton
    {
        using theme::HouseButton::HouseButton;
        std::function<void()> onRightClick;
        void mouseDown (const kf::ui::Mouse& e) override { if (e.mods.isPopupMenu()) { if (onRightClick) onRightClick(); return; } HouseButton::mouseDown (e); }
        void mouseUp (const kf::ui::Mouse& e) override { if (! e.mods.isPopupMenu()) HouseButton::mouseUp (e); }
    };
    MenuButton quantise { "Quantise", "Move the chosen notes (or all of them) onto the grid. (Q) Right-click for Context Quantise: each beat to the grid it was played to, straight, triplet or dotted. (Shift-Q)" };
    theme::HouseButton legato { "Legato", "Lengthen the chosen notes up to the next one." };
    // Articulations by length (0179): the focused track's notes without their own get one by how long they sound.
    theme::HouseButton byLength { "By Length", "Each note with no articulation of its own plays one by how long it sounds: very short spiccato, short staccato, middling marcato or tenuto, long sustain, running into the next legato. Needs an articulation map on the track.", true };
    theme::HouseButton stepButton { "Step Input", "Hold keys on a MIDI keyboard, press 1 to 8 for the length (9 dotted, 0 triplet), let go: they're written at the cursor.", true };
    theme::HouseButton selectButton { kf::String::fromUTF8 ("Select \xe2\x96\xbe"), "Choose notes by what they are: the chords' roots, thirds or fifths, the notes on the beat, the top line." };
    theme::HouseButton ccLanes { ui::u8 ("CC Lanes\xe2\x80\xa6"), "Choose the controller lanes shown under the notes: modulation, expression, volume, any CC." };
    theme::HouseButton autoCc { "Auto", "Draw the CC lanes as AutoCC would play these notes." };
    void updateAuto();

    DeviceRack devices;
    PianoRoll roll;
    DrumGrid drums;
    StepSequencer steps;
    EuclidEditor euclid;
    theme::Viewport drumsView, euclidView;   // Kalibre's own (0197 layer 4): they scroll when taller than the zone
    NotationView notation;
    Mixer mixer;
    std::unique_ptr<SampleEditor> samplePtr;   // the biggest of them: apart, so a main view stays small enough for a stack
    SampleEditor& sample;
    OfflineFxView offline;
    MetersView meters;
    VideoView videoView;
    bool shownAudio = false;
    int barHeight = 36;   // one row of tabs and tools, or two when they don't fit (0133)
    bool audioChosen() const;

    ZoneTab shownTab = ZoneTab::Devices;
    EditorKind shownEditor = EditorKind::PianoRoll;
    // Its tabs, and an editor's, each on a strip with the accent sliding to the one shown, and the
    // page fading in (0207).
    theme::Tabs zoneTabs { *this, { &devicesTab, &editorTab, &mixerTab, &metersTab, &videoTab } };
    theme::Tabs editorTabs { *this, { &rollTab, &drumsTab, &stepsTab, &euclidTab, &notationTab } };
    theme::Page page { *this };
    theme::HouseButton* shownTabButton();
    theme::HouseButton* shownEditorButton();
    void show();
    void gridMenu();
    void selectMenu();
    void changeListenerCallback (kf::ChangeBroadcaster*) override;
    uikf::Children jucePart { *this };
};

} // namespace kal
