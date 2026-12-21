/*
    ToolBox - Control-right-click over the arrangement or the piano roll
    (decision 0092): the tools for that area, at the pointer. Click one to
    use it; click the lit one again (or right-click any with ▾) for its
    modes. It closes once a tool is picked, or with Escape or a click
    elsewhere.

    It's a small window of its own, like a menu, so it shows above plug-ins'
    windows on the Mac (ARCHITECTURE: anything drawn over them must be).
    The box is Kalibre's own view (0197 layer 2), in JUCE's small window
    until layer 7.

    Also each tool's icon, and the pointer it gives the area.
*/

#pragma once

#include "Ui.h"

#include "Controller.h"
#include "Theme.h"
#include "Toolbox.h"

namespace kal
{

class Pen;

namespace toolicons
{
// Drawn in a 24-point square, in `colour`.
void draw (Pen&, tools::Tool, kf::draw::Rect, kf::draw::Colour);
// The pointer for a tool; Select keeps the area's own.
kf::ui::Cursor cursor (tools::Tool);
// A tool's pointer drawn 48 pixels square on any canvas (the cursor's picture; a test's JUCE one).
void drawCursor (kf::draw::Canvas&, tools::Tool);   // Kalibre's own (0197); uikf::toJuce for a JUCE view
} // namespace toolicons

class ToolBox : public kf::ui::View
{
public:
    ToolBox (Controller&, tools::Area);
    ~ToolBox() override;

    // Opens it at a point on the screen, in a pop-up window of Kalibre's own (0197 layer 7).
    static void show (Controller&, tools::Area, kf::draw::IntPoint screen);
    // The one open now, if one is.
    static ToolBox* open();

    void paint (kf::draw::Canvas&) override;
    void mouseMove (const kf::ui::Mouse&) override;
    void mouseExit (const kf::ui::Mouse&) override;
    void mouseUp (const kf::ui::Mouse&) override;
    bool keyPressed (const kf::ui::Key&) override;
    // What closes the window it's in (set by show); none: nothing to close.
    std::function<void()> closeWindow;

    std::vector<tools::Tool> shown;   // this area's tools, in order
    int hovered = -1;
    kf::draw::IntRect cellBounds (int index) const;
    int columns() const { return 4; }

private:
    Controller& c;
    tools::Area area;
    void pick (tools::Tool, std::optional<int> mode = std::nullopt);
    void modesMenu (tools::Tool);
    void close();
    int cellAt (kf::draw::IntPoint) const;
    int helpHeight() const { return theme::px (44); }
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);   // gone with the box: its modes menu's answer checks it
};

} // namespace kal
