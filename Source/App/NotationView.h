/*
    NotationView - one MIDI clip on a staff (decision 0020): read it, and
    write into it. Choose a note value along the top, click a line or space
    to put a note there (spelled from the scale; Option-click sharpens it,
    Shift-click flattens it), right-click a note to remove it. Notes go in at
    the cursor, which then moves on by the value. Under the staff, the
    track's CC lanes, each value under the note it goes with (decision 0060).
*/

#pragma once

#include "Messages.h"
#include "OwnedArray.h"
#include "CcLanes.h"
#include "Controller.h"
#include "Notation.h"
#include "Lively.h"
#include "Theme.h"
#include "Ui.h"
#include "Uikf.h"

namespace kal
{

// Kalibre's own view (kf::ui, 0197, layer 2), on screen in a uikf::JuceView
// (LowerZone's Carried<NotationView>); its buttons and CC lanes still JUCE's.
class NotationView : public kf::ui::View, private kf::ChangeListener, private kf::Timer
{
public:
    explicit NotationView (Controller&);
    ~NotationView() override;
    void paint (kf::draw::Canvas&) override;
    void paintOver (kf::draw::Canvas&) override;
    void resized() override;
    void mouseDown (const kf::ui::Mouse&) override;

private:
    Controller& c;
    kf::OwnedArray<theme::HouseButton> values;
    theme::Tabs valueTabs { *this, {} };
    theme::HouseButton dotted { ".", "Dotted: half as long again.", true };
    theme::HouseButton triplet { "3", "Triplet: two-thirds as long.", true };
    theme::HouseButton rest { "Rest", "Move the cursor on by the value, leaving a rest." };
    notation::Value value = notation::Value::Quarter;
    std::vector<notation::Bar> bars;
    notation::Clef clef = notation::Clef::Treble;
    Id barsOf = 0;                        // the clip they're of
    theme::Passing passing { *this };     // from the staff as it was to as it is, a note added or gone (0207)

    struct Placed { Tick start; int pitch; kf::draw::Rect r; };
    std::vector<Placed> placed;
    std::vector<std::pair<Tick, float>> tickX;   // where each glyph went, for clicking

    float lineGap() const { return (float) theme::px (8); }
    kf::draw::IntRect staffArea() const;
    float yOfStep (int step) const;
    int stepAt (float y) const;
    Tick tickAtX (float x) const;
    CcLanes lanes;
    uikf::Children jucePart { *this };   // the JUCE ones above (after them: it goes first)
    int lanesHeight() const;
    float xOfClipTick (Tick) const;       // where a clip tick falls, between the glyphs either side
    Tick clipTickAt (float x) const;
    void changeListenerCallback (kf::ChangeBroadcaster*) override;
    void timerCallback() override;
public:
    // Where the playhead is drawn, or below zero when it isn't (stopped, or outside the clip).
    float playheadX() const;
    float shownPlayheadX = -1;
    float xOfTick (Tick clipTick) const { return xOfClipTick (clipTick); }   // tests   // where it was last drawn (tests)
};

} // namespace kal
