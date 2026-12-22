/*
    Lively - what a lively panel (kf::ui::View::setLively, 0207) is made of beyond
    its buttons and lists: tabs on a strip with the accent sliding to the one that's
    on, and a page that comes in. The panel owns them, says where they are as it's
    laid out, and has them drawn: grounds in its paint, the rest in its paintOver.
*/

#pragma once

#include "Image.h"
#include "Theme.h"

#include <vector>

namespace kal::theme
{

// Some of a panel's buttons as tabs. Theirs is still which is on, what a click does and what a
// screen reader's told; this is where they are and how they're drawn. In a panel that isn't lively
// they're buttons side by side, drawn as buttons are.
class Tabs
{
public:
    Tabs (kf::ui::View& panel, std::vector<HouseButton*> all);
    void add (HouseButton&);   // one more
    // How wide a tab wants to be, and some of them.
    static int width (const HouseButton&);
    static int width (const std::vector<HouseButton*>&);
    static int height() { return px (28); }
    // As the panel's laid out: start again, then each row on a strip, what's over shared out, then
    // which is on (nullptr: none). Another than before, and the accent slides to it from where it
    // was; the same one, and it's simply where the tab is now.
    void start() { grounds.clear(); }
    void row (const std::vector<HouseButton*>&, kf::draw::IntRect strip);
    void settle (HouseButton* on);
    void paintGround (Pen&, bool onSunken = false) const;   // onSunken: the panel's own ground is theme::sunken
    void paintPill (Pen&) const;
    bool isMoving() const { return slide.isMoving(); }
    // Which side one tab's page is of another's: 1, to the right; -1, to the left.
    float side (const HouseButton* from, const HouseButton* to) const;

private:
    kf::ui::View& panel;
    std::vector<HouseButton*> tabs;
    std::vector<kf::draw::Rect> grounds;
    HouseButton* shown = nullptr;
    kf::draw::Rect from, to;
    kf::draw::Rect now() const;
    kf::ui::Motion slide;
};

// A page fading in, out of its panel's ground. For one that comes in from a side too, `placed` is
// told how far it still is from its place, in points.
class Page
{
public:
    explicit Page (kf::ui::View& panel, std::function<void (float)> placed = {});
    void arrive (float fromSide);
    void paintVeil (Pen&, kf::draw::IntRect area) const;
    bool isMoving() const { return come.isMoving(); }

private:
    kf::ui::View& panel;
    std::function<void (float)> placed;
    float side = 1.0f;
    kf::ui::Motion come;
};

// From the picture a view had to the one it has now (0207): for one that draws everything itself
// in its paint, such as a script's window, which gives no word of what it changed. Only in a
// lively view; elsewhere, and with no movement, none of it does anything.
//
//     mouseDown: passing.take();  ...what the click does...  passing.go();
//     paint:     ...all of it...  passing.paint (canvas);
class Passing
{
public:
    // `ground`: what's behind a view that doesn't fill itself, so what stays the same doesn't change on the way.
    explicit Passing (kf::ui::View& v, const Colour* ground = nullptr) : view (v), behind (ground), left (v) {}
    void take();            // what's shown now is kept, to pass from
    void go();              // the view has what it's to show; nothing when nothing's been taken
    void drop();            // there at once: a drag has begun, and follows the hand
    void paint (kf::draw::Canvas&);
    bool isTaken() const { return taken; }
    // A script's window: a press, the drag after it and the release, each heard before it's handed
    // on; and each new frame of the script's.
    void pressed (kf::draw::Point);
    void dragged (kf::draw::Point);
    void released();
    void newFrame() { if (taken) go(); }

private:
    kf::ui::View& view;
    const Colour* behind;
    kf::draw::Image was;
    kf::ui::Motion left;    // how much of it still shows
    kf::draw::Point from;
    bool taken = false, dragging = false;
};

} // namespace kal::theme
