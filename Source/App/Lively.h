/*
    Lively - what a lively panel (kf::ui::View::setLively, 0207) is made of beyond
    its buttons and lists: tabs on a strip with the accent sliding to the one that's
    on, and a page that comes in. The panel owns them, says where they are as it's
    laid out, and has them drawn: grounds in its paint, the rest in its paintOver.
*/

#pragma once

#include "Image.h"
#include "TempoMap.h"
#include "Theme.h"

#include <algorithm>
#include <functional>
#include <map>
#include <set>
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

// Things that come and go, each known by a key (its id, its place): one that's come has more of it
// there at each frame, one that's gone less, and one changed on its way goes on from where it is.
// The thing itself is kept for when it's gone, so it can still be drawn.
template <class Key, class Thing>
class Comings
{
public:
    explicit Comings (kf::ui::View& v, std::function<void()> onStep = {}) : move (v, 1.0f, std::move (onStep)) {}

    // All that's there now. `atOnce`: something else altogether (another clip, another song), so
    // nothing moves. `still`: these few are simply there, or gone.
    void now (std::map<Key, Thing> all, bool atOnce = false, const std::set<Key>& still = {})
    {
        const bool same = all.size() == here.size()
                       && std::equal (all.begin(), all.end(), here.begin(), [] (auto& a, auto& b) { return a.first == b.first; });
        if (same && ! atOnce) { here = std::move (all); return; }
        std::map<Key, Thing> left;
        std::map<Key, float> starts;
        bool moves = false;
        if (! atOnce)
        {
            for (auto* was : { &here, &gone })
                for (auto& [which, thing] : *was)
                {
                    const float t = there (which);
                    const bool stays = all.count (which) > 0;
                    if (still.count (which) > 0) { if (stays) starts[which] = 1.0f; continue; }
                    if (! stays && t > 0.0f) left[which] = thing;
                    starts[which] = t;
                    moves = moves || t != (stays ? 1.0f : 0.0f);
                }
            for (auto& [which, thing] : all)
                if (starts.try_emplace (which, still.count (which) > 0 ? 1.0f : 0.0f).second) moves = moves || still.count (which) == 0;
        }
        here = std::move (all);
        gone = std::move (left);
        from = std::move (starts);
        move.jump (moves ? 0.0f : 1.0f);
        if (moves) move.to (1.0f, { 160 });
    }
    float there (const Key& which) const   // how much of it there is, 0 to 1
    {
        const float end = here.count (which) > 0 ? 1.0f : 0.0f;
        if (! move.isMoving()) return end;
        const auto at = from.find (which);
        return at == from.end() ? end : at->second + (end - at->second) * move.now();
    }
    // One that's coming: how much of it; 1 for all others, one never told of included.
    float come (const Key& which) const { return move.isMoving() && here.count (which) > 0 ? there (which) : 1.0f; }
    const std::map<Key, Thing>& present() const { return here; }
    // Those still to be seen going.
    const std::map<Key, Thing>& going() const { static const std::map<Key, Thing> none; return move.isMoving() ? gone : none; }
    bool isMoving() const { return move.isMoving(); }

protected:
    std::map<Key, Thing> here, gone;

private:
    std::map<Key, float> from;
    kf::ui::Motion move;
};

// Things in places that don't move (a drum hit, a step), each known by a number, with a value it's
// drawn by (a velocity, a pitch).
class Cells : public Comings<int, float>
{
public:
    using Comings::Comings;
    float value (int which) const;   // as it is, or as it was when it went
};

// What the playhead's on (0207), for a view that lights it: a note is lit from its start to its
// end, and fades in the quarter of a second after. A thing of the song's time alone, so it's the
// same however often it's asked; what ended before playing began, or before a jump, isn't lit.
class Playing
{
public:
    explicit Playing (kf::ui::View& v) : left (v) {}
    // Each frame: where the song is. Stopped, what's lit fades (the view drawn again as it does).
    void at (const TempoMap&, double tick, bool playing);
    float lit (Tick start, Tick end) const;   // 0 to 1
    bool any() const { return on || left.now() > 0.0f; }
    double tick() const { return now; }
    double fades() const { return now - fade; }   // nothing that ended before this is still lit

private:
    double now = 0, since = 0, fade = 0;
    bool on = false;
    kf::ui::Motion left;    // how much is left of it all, once stopped
};

} // namespace kal::theme
