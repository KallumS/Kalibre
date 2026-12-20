// Kalibre's own size limits and resize corner (kf::ui::BoundsConstrainer and
// kf::ui::ResizableCorner, Source/Framework/Resizing.h), and the view calls a device's
// panel needs with them (a child kept on top, a view watched as it moves and goes),
// against JUCE's ComponentBoundsConstrainer, ResizableCornerComponent, setAlwaysOnTop and
// ComponentListener: the same steps on each, every answer the same (0199 layer 7, piece 6, step 4).
// JUCE's answers kept in Tests/App/References/resizing/ (piece 8, step c), asked again while
// JUCE is here.

#include "Check.h"
#include "Resizing.h"
#include "References.h"
#if KALIBRE_TESTS_ASK_JUCE
 #include <juce_gui_basics/juce_gui_basics.h>
#endif

#include <cstdio>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace refs = kal::testing::references;

namespace
{
using Rect = kf::draw::IntRect;
using Point = kf::draw::Point;
// As JUCE's Rectangle::toString writes one.
std::string text (Rect r) { return std::to_string (r.x) + " " + std::to_string (r.y) + " " + std::to_string (r.w) + " " + std::to_string (r.h); }
std::string num (float f) { return kf::String (f).toStdString(); }   // as JUCE's String (float)
#if KALIBRE_TESTS_ASK_JUCE
std::string text (juce::Rectangle<int> r) { return r.toString().toStdString(); }
juce::Rectangle<int> juceRect (Rect r) { return { r.x, r.y, r.w, r.h }; }
juce::Point<float> jucePoint (Point p) { return { p.x, p.y }; }
#endif

// Kalibre's log against JUCE's, kept whole in Tests/App/References/resizing/<name>.txt (and
// on the Mac JUCE's live log must be the one kept).
void same (const std::vector<std::string>& mine, const std::vector<std::string>& theirsLive, const char* name)
{
   #if KALIBRE_TESTS_ASK_JUCE
    refs::keepText (kf::String ("resizing/") + name + ".txt", refs::joined (theirsLive));
   #else
    (void) theirsLive;
   #endif
    CHECK_EQ (refs::differingWords (kf::String ("resizing/") + name + ".txt", mine), 0);
}

// The limits each is given, in turn.
struct Setup
{
    int minW, minH, maxW, maxH;
    double aspect;
    int offTop, offLeft, offBottom, offRight;
};
const std::vector<Setup> setups {
    { 0, 0, 0x3fffffff, 0x3fffffff, 0.0, 0, 0, 0, 0 },          // JUCE's defaults
    { 100, 80, 600, 400, 0.0, 0, 0, 0, 0 },
    { 100, 80, 600, 400, 2.0, 0, 0, 0, 0 },                     // twice as wide as tall
    { 50, 50, 5000, 5000, 0.75, 0, 0, 0, 0 },
    { 200, 100, 1600, 800, 2.0, 0, 0, 0, 0 },                   // Scale View's
    { 120, 60, 900, 700, 0.0, 30, 20, 25, 15 },                 // kept partly in view
    { 120, 60, 900, 700, 1.5, 10000, 10000, 10000, 10000 },     // kept wholly in view
    { 300, 300, 300, 300, 0.0, 0, 0, 0, 0 },                    // one size only
    { 400, 300, 200, 100, 0.0, 0, 0, 0, 0 },                    // minimums over maximums
};
const std::vector<Rect> asked {
    { 10, 20, 300, 200 }, { 0, 0, 50, 30 }, { -40, -30, 700, 500 }, { 900, 700, 400, 300 }, { 5, 5, 5000, 40 },
    { 100, 100, 20, 900 }, { -500, 300, 250, 250 }, { 60, 70, 333, 111 }, { 0, 0, 0, 0 },
};

template <typename Constrainer, typename R>
std::vector<std::string> checks (std::function<R (Rect)> to)
{
    std::vector<std::string> log;
    const Rect old { 40, 30, 320, 240 }, limits { 0, 0, 1000, 800 };
    for (const auto& s : setups)
    {
        Constrainer c;
        c.setSizeLimits (s.minW, s.minH, s.maxW, s.maxH);
        c.setFixedAspectRatio (s.aspect);
        c.setMinimumOnscreenAmounts (s.offTop, s.offLeft, s.offBottom, s.offRight);
        log.push_back ("limits " + std::to_string (c.getMinimumWidth()) + "x" + std::to_string (c.getMinimumHeight()) + "-"
                       + std::to_string (c.getMaximumWidth()) + "x" + std::to_string (c.getMaximumHeight()));
        for (const auto& r : asked)
            for (int edges = 0; edges < 16; ++edges)
            {
                auto b = to (r);
                c.checkBounds (b, to (old), to (limits), (edges & 1) != 0, (edges & 2) != 0, (edges & 4) != 0, (edges & 8) != 0);
                log.push_back (text (r) + " edges " + std::to_string (edges) + ": " + text (b));
            }
    }
    return log;
}

// A corner dragged by these amounts from where it was pressed (fractions of a point too,
// as a trackpad gives them), each drag from the same press.
const std::vector<Point> drags {
    { 0.0f, 0.0f }, { 10.0f, 5.0f }, { 10.6f, 5.4f }, { -10.6f, -5.5f }, { 0.5f, -0.5f }, { 400.0f, 300.0f },
    { -400.0f, -300.0f }, { 2000.0f, 10.0f }, { 33.3f, 66.6f }, { -0.4f, 0.49f },
};
const std::vector<Point> presses { { 9.0f, 9.0f }, { 12.5f, 13.5f }, { 17.4f, 16.6f } };

#if KALIBRE_TESTS_ASK_JUCE
std::vector<std::string> juceCorner (bool limited)
{
    std::vector<std::string> log;
    juce::Component parent, target;
    parent.setSize (1000, 800);
    parent.addAndMakeVisible (target);
    juce::ComponentBoundsConstrainer limits;
    limits.setSizeLimits (100, 80, 600, 400);
    juce::ResizableCornerComponent corner (&target, limited ? &limits : nullptr);
    target.addAndMakeVisible (corner);
    corner.setBounds (0, 0, 18, 18);
    for (int y = 0; y < 18; ++y)
    {
        std::string row;
        for (int x = 0; x < 18; ++x) row += static_cast<juce::Component&> (corner).hitTest (x, y) ? 'x' : '.';
        log.push_back ("hit " + row);
    }
    auto source = juce::Desktop::getInstance().getMainMouseSource();
    auto event = [&] (juce::Point<float> at, juce::Point<float> down)
    {
        return juce::MouseEvent (source, at, {}, juce::MouseInputSource::defaultPressure, 0.0f, 0.0f, 0.0f, 0.0f,
                                 &corner, &corner, juce::Time(), down, juce::Time(), 1, false);
    };
    for (const auto& press : presses)
        for (const auto& d : drags)
        {
            target.setBounds (50, 40, 300, 200);
            auto& c = static_cast<juce::Component&> (corner);
            c.mouseDown (event (jucePoint (press), jucePoint (press)));
            c.mouseDrag (event (jucePoint (press + d), jucePoint (press)));
            c.mouseUp (event (jucePoint (press + d), jucePoint (press)));
            log.push_back ("dragged " + juce::String (d.x).toStdString() + "," + juce::String (d.y).toStdString() + " from "
                           + juce::String (press.x).toStdString() + "," + juce::String (press.y).toStdString() + ": " + text (target.getBounds()));
        }
    target.removeChildComponent (&corner);
    return log;
}
#endif

std::vector<std::string> ownCorner (bool limited)
{
    std::vector<std::string> log;
    kf::ui::View parent, target;
    parent.setSize (1000, 800);
    parent.add (target);
    kf::ui::BoundsConstrainer limits;
    limits.setSizeLimits (100, 80, 600, 400);
    kf::ui::ResizableCorner corner (&target, limited ? &limits : nullptr);
    target.add (corner);
    corner.setBounds ({ 0, 0, 18, 18 });
    for (int y = 0; y < 18; ++y)
    {
        std::string row;
        for (int x = 0; x < 18; ++x) row += corner.hitTest ({ (float) x, (float) y }) ? 'x' : '.';
        log.push_back ("hit " + row);
    }
    auto event = [&] (Point at, Point down)
    {
        kf::ui::Mouse m;
        m.position = at;
        m.downPosition = down;
        return m;
    };
    for (const auto& press : presses)
        for (const auto& d : drags)
        {
            target.setBounds ({ 50, 40, 300, 200 });
            corner.mouseDown (event (press, press));
            corner.mouseDrag (event (press + d, press));
            corner.mouseUp (event (press + d, press));
            log.push_back ("dragged " + num (d.x) + "," + num (d.y) + " from " + num (press.x) + "," + num (press.y) + ": "
                           + text (target.bounds().getSmallestIntegerContainer()));
        }
    target.remove (corner);
    return log;
}

// Children added, some kept on top, in this order; the order they end up in each time.
struct Step { int add; bool onTop; int raise; };
const std::vector<Step> stacking {
    { 0, false, -1 }, { 1, true, -1 }, { 2, false, -1 }, { 3, true, -1 }, { 4, false, -1 },
    { -1, false, 2 },   // the third kept on top now
    { 5, false, -1 }, { 6, true, -1 }, { 7, false, -1 },
};

template <typename Parent, typename Child>
std::vector<std::string> stack (std::function<void (Parent&, Child&)> add, std::function<void (Child&, bool)> onTop,
                                std::function<std::vector<const Child*> (const Parent&)> order)
{
    std::vector<std::string> log;
    Parent parent;
    std::vector<std::unique_ptr<Child>> kids;
    for (int i = 0; i < 8; ++i) kids.push_back (std::make_unique<Child>());
    for (const auto& s : stacking)
    {
        if (s.add >= 0)
        {
            auto& k = *kids[(size_t) s.add];
            if (s.onTop) onTop (k, true);   // set before it's added
            add (parent, k);
        }
        else onTop (*kids[(size_t) s.raise], true);
        std::string now;
        for (auto* k : order (parent))
            for (size_t i = 0; i < kids.size(); ++i)
                if (kids[i].get() == k) now += std::to_string (i);
        log.push_back (now);
    }
    return log;
}
} // namespace

TEST ("stage 6 (0199, layer 7, piece 6): Kalibre's own size limits keep a view as JUCE's ComponentBoundsConstrainer does: its sizes, its shape, how much stays in view, whichever edges are dragged")
{
    std::vector<std::string> theirs;
   #if KALIBRE_TESTS_ASK_JUCE
    theirs = checks<juce::ComponentBoundsConstrainer, juce::Rectangle<int>> ([] (Rect r) { return juceRect (r); });
   #endif
    const auto mine = checks<kf::ui::BoundsConstrainer, Rect> ([] (Rect r) { return r; });
    same (mine, theirs, "limits");
    CHECK (mine.size() > 1000);
}

TEST ("stage 6 (0199, layer 7, piece 6): Kalibre's own resize corner is JUCE's ResizableCornerComponent: where it takes a click, and a view dragged bigger and smaller by it, through limits or none, by fractions of a point too")
{
    for (bool limited : { true, false })
    {
        std::vector<std::string> theirs;
       #if KALIBRE_TESTS_ASK_JUCE
        theirs = juceCorner (limited);
       #endif
        same (ownCorner (limited), theirs, limited ? "corner-limited" : "corner");
    }
}

TEST ("stage 6 (0199, layer 7, piece 6): a view kept on top stays in front of its brothers and sisters as JUCE's setAlwaysOnTop does, one added later going behind it")
{
    std::vector<std::string> theirs;
   #if KALIBRE_TESTS_ASK_JUCE
    theirs = stack<juce::Component, juce::Component> (
        [] (juce::Component& p, juce::Component& k) { p.addAndMakeVisible (k); },
        [] (juce::Component& k, bool on) { k.setAlwaysOnTop (on); },
        [] (const juce::Component& p) { std::vector<const juce::Component*> v; for (auto* k : p.getChildren()) v.push_back (k); return v; });
   #endif
    const auto mine = stack<kf::ui::View, kf::ui::View> (
        [] (kf::ui::View& p, kf::ui::View& k) { p.add (k); },
        [] (kf::ui::View& k, bool on) { k.setAlwaysOnTop (on); },
        [] (const kf::ui::View& p) { std::vector<const kf::ui::View*> v; for (auto* k : p.children()) v.push_back (k); return v; });
    same (mine, theirs, "order");
}

TEST ("stage 6 (0199, layer 7, piece 6): a view watched is told it moved or was resized, and that it's going while it's still in its parent, as JUCE's ComponentListener is")
{
   #if KALIBRE_TESTS_ASK_JUCE
    struct JuceWatch : juce::ComponentListener
    {
        std::vector<std::string>& log;
        explicit JuceWatch (std::vector<std::string>& l) : log (l) {}
        void componentMovedOrResized (juce::Component& c, bool moved, bool resized) override
        {
            log.push_back ("moved " + std::to_string (moved) + " resized " + std::to_string (resized) + " now " + text (c.getBounds()));
        }
        void componentBeingDeleted (juce::Component& c) override { log.push_back ("going, in its parent " + std::to_string (c.getParentComponent() != nullptr)); }
    };
   #endif
    struct OwnWatch : kf::ui::View::Watcher
    {
        std::vector<std::string>& log;
        explicit OwnWatch (std::vector<std::string>& l) : log (l) {}
        void viewMovedOrResized (kf::ui::View& v, bool moved, bool resized) override
        {
            log.push_back ("moved " + std::to_string (moved) + " resized " + std::to_string (resized) + " now " + text (v.bounds().getSmallestIntegerContainer()));
        }
        void viewBeingDeleted (kf::ui::View& v) override { log.push_back ("going, in its parent " + std::to_string (v.parent() != nullptr)); }
    };
    const std::vector<Rect> moves { { 0, 0, 100, 50 }, { 10, 0, 100, 50 }, { 10, 0, 120, 50 }, { 10, 0, 120, 50 }, { 20, 30, 40, 60 }, { 20, 30, 40, 61 } };

    std::vector<std::string> theirs, mine;
   #if KALIBRE_TESTS_ASK_JUCE
    {
        juce::Component parent;
        auto* kid = new juce::Component();
        parent.addAndMakeVisible (kid);
        JuceWatch w (theirs);
        kid->addComponentListener (&w);
        for (auto r : moves) kid->setBounds (juceRect (r));
        delete kid;
    }
   #endif
    {
        kf::ui::View parent;
        auto* kid = new kf::ui::View();
        parent.add (*kid);
        OwnWatch w (mine);
        kid->addWatcher (&w);
        for (auto r : moves) kid->setBounds (r.toFloat());
        delete kid;
        CHECK (parent.children().empty());
    }
    same (mine, theirs, "watched");
    CHECK (mine.size() > 3);
}

// Told its parents changed (JUCE's parentHierarchyChanged): added, taken out, moved to
// another parent, a parent added or taken out, brought to the front, in the same order.
TEST ("stage 6 (0199, layer 7, piece 6): a view is told its parents changed as JUCE's parentHierarchyChanged tells it: added, taken out, moved, its parent added, brought to the front")
{
   #if KALIBRE_TESTS_ASK_JUCE
    struct JuceTold : juce::Component
    {
        JuceTold (const char* n, std::vector<std::string>& l) : log (l) { setName (n); }
        std::vector<std::string>& log;
        void parentHierarchyChanged() override
        {
            log.push_back (getName().toStdString() + " in " + (getParentComponent() != nullptr ? getParentComponent()->getName().toStdString() : std::string ("none")));
        }
    };
   #endif
    struct OwnTold : kf::ui::View
    {
        OwnTold (const char* n, std::vector<std::string>& l) : name (n), log (l) {}
        std::string name;
        std::vector<std::string>& log;
        void parentHierarchyChanged() override
        {
            log.push_back (name + " in " + (parent() != nullptr ? static_cast<OwnTold*> (parent())->name : std::string ("none")));
        }
    };
    std::vector<std::string> theirs, mine;
   #if KALIBRE_TESTS_ASK_JUCE
    {
        JuceTold p ("p", theirs), a ("a", theirs), b ("b", theirs), c ("c", theirs), d ("d", theirs);
        a.addChildComponent (b);
        b.addChildComponent (c);
        b.addChildComponent (d);
        p.addChildComponent (a);
        a.removeChildComponent (&b);
        p.addChildComponent (b);
        a.addChildComponent (c);   // from b to a
        p.addChildComponent (b);   // already there
        b.setAlwaysOnTop (true);   // brought to the front
        p.addChildComponent (d);   // from b, goes behind b
        a.setAlwaysOnTop (true);
        p.removeChildComponent (&a);
        p.removeChildComponent (&b);
        p.removeChildComponent (&d);
        a.removeChildComponent (&c);
    }
   #endif
    {
        OwnTold p ("p", mine), a ("a", mine), b ("b", mine), c ("c", mine), d ("d", mine);
        a.add (b);
        b.add (c);
        b.add (d);
        p.add (a);
        a.remove (b);
        p.add (b);
        a.add (c);
        p.add (b);
        b.setAlwaysOnTop (true);
        p.add (d);
        a.setAlwaysOnTop (true);
        p.remove (a);
        p.remove (b);
        p.remove (d);
        a.remove (c);
    }
    same (mine, theirs, "told");
    CHECK (mine.size() > 8);
}
