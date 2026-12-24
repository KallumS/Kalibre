/*
    PatternEditors - the drum grid, the step sequencer and the Euclidean
    sequencer, each another way into the same clip's notes (decision 0014).
    Every click writes the notes straight back, as one undo step. Each shows
    and changes only the notes it made, so all of them, and the piano roll,
    add to one clip (decision 0059). While it plays, the step being played
    is lit.
*/

#pragma once

#include "Messages.h"
#include "Controller.h"
#include "Lively.h"
#include "NoteOptions.h"
#include "Patterns.h"
#include "Theme.h"
#include "Uikf.h"

namespace kal
{

// Swing and gate for a pattern (decision 0063): two small sliders, each
// named and showing its value. A drag is one undo step: `began`, `changed`
// as it moves, `ended`.
// Kalibre's own views (kf::ui, 0197, layer 2); their sliders and buttons JUCE's until layer 4.
class FeelControls : public kf::ui::View
{
public:
    FeelControls();
    std::function<void()> began, ended;
    std::function<void (double swing, double gate)> changed;
    void set (const PatternFeel&);
    int idealWidth() const;
    void paint (kf::draw::Canvas&) override;
    void resized() override;

private:
    theme::Slider swing, gate;
    uikf::Children jucePart { *this };
    int labelWidth() const { return theme::px (44); }
    int valueWidth() const { return theme::px (40); }
    int sliderWidth() const { return theme::px (90); }
};

// Drums: a row for each drum, a column for each step (swing, gate and each
// step's repeat, decision 0063). Click a cell to hit it,
// Shift-click for an accent, right-click to clear it, drag up or down on a
// hit to change how hard - or, chosen from the menu at the top left, its
// chance of playing, random velocity range or random timing (decision 0061).
class DrumGrid : public kf::ui::View, private kf::ChangeListener, private kf::Timer
{
public:
    explicit DrumGrid (Controller&);
    ~DrumGrid() override;
    int preferredHeight() const { return (int) grid.lanes.size() * theme::px (24) + 8 + topHeight(); }
    std::function<void()> onTaller;   // preferredHeight changed: the viewport it's in sizes it again
    void resized() override;
    void paint (kf::draw::Canvas&) override;
    void mouseDown (const kf::ui::Mouse&) override;
    void mouseDrag (const kf::ui::Mouse&) override;
    void mouseUp (const kf::ui::Mouse&) override;

protected:
    Controller& c;
    patterns::Grid grid;
    int dragLane = -1, dragStep = -1;
    double dragStartValue = 0;
    noteopt::Kind kind = noteopt::Kind::Velocity;
    theme::HouseButton option { kf::String::fromUTF8 ("Velocity \xe2\x96\xbe"), "What dragging a hit sets: its velocity, its chance of playing, or how far its velocity or timing may wander." };
    theme::HouseButton randomise { "Random", "A new drum groove from Good Idea, every click: replaces this grid's hits (Undo puts them back)." };
    void random();
    FeelControls feel;
    int topHeight() const { return theme::px (34); }
    double valueAt (int lane, int step) const;
    void setValueAt (int lane, int step, double);
    Project before;

    void read();
    void write (const kf::String& label);
    std::vector<patterns::Lane> kitLanes (int steps) const;
    int stepsFor (const Clip&) const;
    kf::draw::IntRect cellArea() const;
    int nameWidth() const { return theme::px (96); }
    int lit = -1;   // the step being played, or -1
    // Hits coming and going (0207): by row and step; and what they're the hits of, as another is there at once.
    theme::Cells hits { *this };
    theme::Playing light { *this };   // the hits under the playhead, lighter
    std::vector<std::int64_t> hitsOf_;
    void settle();
    void changeListenerCallback (kf::ChangeBroadcaster*) override;
    void timerCallback() override;
    uikf::Children jucePart { *this };
};

// Steps: one note a step. Click to switch a step on or off, drag up or down
// to change its note (in the scale when the scale is shaded), Option-drag for
// its velocity, double-click to tie it into the next. The menu at the top
// left chooses what Option-drag sets: velocity, chance of playing, random
// velocity range or random timing; with any but velocity, a plain drag sets
// it too (decision 0061).
class StepSequencer : public kf::ui::View, private kf::ChangeListener, private kf::Timer
{
public:
    explicit StepSequencer (Controller&);
    ~StepSequencer() override;
    void paint (kf::draw::Canvas&) override;
    void mouseDown (const kf::ui::Mouse&) override;
    void mouseDrag (const kf::ui::Mouse&) override;
    void mouseUp (const kf::ui::Mouse&) override;
    void mouseDoubleClick (const kf::ui::Mouse&) override;

private:
    Controller& c;
    patterns::StepSequence seq;
    int dragStep = -1, dragPitch = 60, dragVelocity = 100;
    double dragValue = 0;
    noteopt::Kind kind = noteopt::Kind::Velocity;
    theme::HouseButton option { kf::String::fromUTF8 ("Velocity \xe2\x96\xbe"), "What " + ui::optionClick ("drag") + " sets on a step: its velocity, its chance of playing, or how far its velocity or timing may wander." };
    kf::draw::IntRect cellsArea() const;
    void resized() override;
    theme::HouseButton randomise { "Random", "A new tune from Good Idea in the song's key, every click: replaces these steps (Undo puts them back)." };
    void random();
    FeelControls feel;
    double gateSetting = 0.5;     // the gate every step takes (decision 0063)
    bool changed = false;
    Project before;
    size_t historyAtClick = 0;   // a double-click's first click undone, so it is one step (the UAT)
    void read();
    void write (const kf::String&);
    int stepAt (int x) const;
    int lit = -1;
    theme::Cells bars { *this };   // steps coming and going (0207), each with its note
    theme::Playing light { *this };
    std::vector<std::int64_t> barsOf;
    void settle();
    void changeListenerCallback (kf::ChangeBroadcaster*) override;
    void timerCallback() override;
    uikf::Children jucePart { *this };
};

// Euclidean: for each drum, how many steps, how many hits spread as evenly as
// they go, and where the pattern starts. Shown as a circle and written to the
// clip as you turn the dials. Random rolls them all (decision 0062).
class EuclidEditor : public kf::ui::View, private kf::ChangeListener, private kf::Timer
{
public:
    explicit EuclidEditor (Controller&);
    ~EuclidEditor() override;
    // The top line, its gaps and the margins (60), then a row each: the last row whole (0133).
    int preferredHeight() const { return theme::px (60) + (int) rows.size() * theme::px (90); }
    std::function<void()> onTaller;   // preferredHeight changed: the viewport it's in sizes it again
    std::function<void()> onAdded;    // a drum was added, at the foot: to be scrolled to
    void paint (kf::draw::Canvas&) override;
    void resized() override;

private:
    Controller& c;
    struct Row
    {
        int pitch = 36;
        kf::String name;
        int steps = 16, pulses = 4, rotation = 0, velocity = 100;
        std::unique_ptr<theme::Slider> stepsKnob, pulsesKnob, rotationKnob;
        std::unique_ptr<theme::HouseButton> drum;
        // How many steps are round the circle, on the way to `steps`; and the shape of its hits
        // passing from the last to this (0207).
        std::unique_ptr<kf::ui::Motion> count, shape;
        std::vector<bool> hits, hitsBefore;
    };
    std::vector<std::unique_ptr<Row>> rows;
    theme::HouseButton addRow { "Add Drum", "Add another Euclidean rhythm on another drum." };
    theme::HouseButton randomise { "Random", "New steps, hits and rotation for every drum, every click: written into the clip (Undo puts back what was there)." };
    void random();
    void applyAll (const kf::String& label);   // empty: no undo step (a drag in progress)
    FeelControls feel;
    Project before;
    patterns::Grid gridFor (const Row&, const PatternFeel&) const;
    void build();
    void apply (Row&);
    std::vector<int> lit;   // each row's step being played
    theme::Cells dots { *this };              // every row's hits, coming and going
    theme::Playing light { *this };
    kf::ui::Motion rowComes { *this, 1.0f };  // the last row, just added
    void settle();
    void paintOver (kf::draw::Canvas&) override;
    std::vector<int> litSteps() const;
    void changeListenerCallback (kf::ChangeBroadcaster*) override;
    void timerCallback() override;
    uikf::Children jucePart { *this };
};

} // namespace kal
