/*
    CcLanes - the chosen clip's controller lanes, one under another, under
    the piano roll's notes and under the notation (decision 0060).

    A lane for each CC the track shows (CC1 and CC11 to start with), and for
    any other the clip already uses. Drag in a lane to draw its values, as a
    line that holds until the next point; right-drag to clear. Click a lane's
    name for another controller, Clear Lane or Remove Lane. Each drawing is
    one undo step.

    Where a tick is across the view is the view's to say (the piano roll's
    time is even; notation's follows its notes), so it's handed in.
*/

#pragma once

#include "Controller.h"
#include "Menu.h"
#include "Theme.h"
#include "Lively.h"
#include "Ui.h"

namespace kal
{

// Kalibre's own view (kf::ui, 0197, layer 2): a child of the notation editor's,
// and in the piano roll (still JUCE's) carried by a uikf::Carried<CcLanes>.
class CcLanes : public kf::ui::View
{
public:
    explicit CcLanes (Controller&);

    // A clip tick (as its notes and events count) to x, and back.
    std::function<float (Tick)> xOf;
    std::function<Tick (float)> tickAt;
    int gutter = 56;    // the width on the left for the lanes' names

    // The CCs shown: the track's lanes, then any other the clip uses.
    std::vector<int> shown() const;
    // How tall the lanes want to be, given at most `room`.
    int heightFor (int room) const;
    // Told of a change by the editor it's in: a lane added opens, one removed shuts (0207), and
    // `onHeight` is called as heightFor changes.
    void follow();
    std::function<void()> onHeight;

    void paint (kf::draw::Canvas&) override;
    void mouseDown (const kf::ui::Mouse&) override;
    void mouseDrag (const kf::ui::Mouse&) override;
    void mouseUp (const kf::ui::Mouse&) override;

    // The menu of lanes to show or hide on the chosen clip's track.
    static void lanesMenu (Controller&, const kf::ui::View* target);
    static kf::ui::Menu lanesOf (Controller&);

private:
    Controller& c;
    int drawing = -1;          // the CC being drawn, or -1
    Tick lastTick = -1;
    Project before;

    // The lanes drawn: those shown, then any still shutting; each with how much of it there is.
    std::vector<std::pair<int, float>> drawn() const;
    theme::Comings<int, char> come { *this, [this] { if (onHeight) onHeight(); repaint(); } };
    Id followed = 0;           // the clip whose lanes they are
    kf::draw::IntRect laneArea (int index) const;
    int laneAt (int y) const;
    void drawAt (const kf::ui::Mouse&);
    void laneMenu (int cc);
};

} // namespace kal
