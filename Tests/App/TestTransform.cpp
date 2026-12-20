// A view's transform (kf::ui::View::setTransform, 0199 layer 7, piece 6, step 5a)
// against JUCE's Component::setTransform: the same parts, scaled and moved, in
// Kalibre's window and in JUCE's; what's under the pointer, where a point lands
// each way, each part's area in the window, what's drawn again when one asks,
// what's told as a transform changes, where a native child in one is put, and
// the pixels drawn, all the same.

#include "Check.h"
#include "KeptUi.h"   // JUCE's answers kept (0199 layer 7, piece 8, step c)
#include "Ui.h"
#include "Window.h"
#if KALIBRE_TESTS_ASK_JUCE
 #include "DrawJuce.h"
 #include <juce_gui_basics/juce_gui_basics.h>
#endif

#include <cmath>
#include <cstdio>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace
{
std::string text (float x, float y) { char b[64]; std::snprintf (b, sizeof (b), "%.3f,%.3f", x, y); return b; }
std::string text (kf::draw::Rect r) { char b[96]; std::snprintf (b, sizeof (b), "%.3f,%.3f %.3fx%.3f", r.x, r.y, r.w, r.h); return b; }

// What each part draws, the same calls on each side: its colour, an edge, a round and a line.
void drawPart (kf::draw::Canvas& c, float w, float h, kf::draw::Colour colour)
{
    c.setColour (colour);
    c.fillRect ({ 0, 0, w, h });
    c.setColour (kf::draw::Colour (0xff101010));
    c.drawRect ({ 0, 0, w, h }, 2.0f);
    c.setColour (kf::draw::Colour (0xffe0e0e0));
    c.fillEllipse ({ w * 0.25f, h * 0.25f, w * 0.5f, h * 0.5f });
    c.setColour (kf::draw::Colour (0xff3060c0));
    c.drawLine ({ 3, 3 }, { w - 3, h - 3 }, 1.5f);
}

// The parts, by name: the window's top, a (holding a1, and a2 holding a2x, which holds a
// native child), and b; each placed and turned the same on both sides.
const char* const partNames[] = { "top", "a", "a1", "a2", "a2x", "b", "native" };
const kf::draw::Colour partColours[] = { kf::draw::Colour (0xff202020), kf::draw::Colour (0xffc04040), kf::draw::Colour (0xff40c040),
                                         kf::draw::Colour (0xffc0c040), kf::draw::Colour (0xffc040c0), kf::draw::Colour (0xff40c0c0) };
// The points tried each way in every part.
const std::pair<float, float> tried[] = { { 0, 0 }, { 7.25f, 3.5f }, { 49, 61 }, { -4, 130.75f } };

struct OwnPart : kf::ui::View
{
    OwnPart (const char* n, kf::draw::Colour c) : name (n), colour (c) {}
    std::string name;
    kf::draw::Colour colour;
    std::vector<std::string>* told = nullptr;
    void paint (kf::draw::Canvas& c) override { drawPart (c, bounds().w, bounds().h, colour); }
    void childBoundsChanged (kf::ui::View& v) override { if (told) told->push_back (name + " child " + static_cast<OwnPart&> (v).name); }
};

struct OwnTold : kf::ui::View::Watcher
{
    std::vector<std::string>& out;
    explicit OwnTold (std::vector<std::string>& o) : out (o) {}
    void viewMovedOrResized (kf::ui::View& v, bool m, bool r) override
    {
        out.push_back (static_cast<OwnPart&> (v).name + " moved " + (m ? "1" : "0") + (r ? "1" : "0"));
    }
};

// A native child stand-in: where the window says it is.
struct Placed : kf::ui::Hosted
{
    kf::draw::Rect at;
    bool showing = false;
    void* parent = nullptr;
    void hostIn (void* p, kf::draw::Rect r, bool s) override { parent = p; at = r; showing = s; }
};

// A system that notes what it's asked to draw again.
struct Noting : kf::ui::WindowSystem
{
    std::vector<kf::draw::Rect> asked;
    void redraw (kf::draw::Rect r) override { asked.push_back (r); }
    void* nativeParent() const override { return (void*) this; }
};

kf::draw::Rect united (const std::vector<kf::draw::Rect>& rs)
{
    if (rs.empty()) return {};
    float x = rs[0].x, y = rs[0].y, r = rs[0].right(), b = rs[0].bottom();
    for (auto& a : rs) { x = std::min (x, a.x); y = std::min (y, a.y); r = std::max (r, a.right()); b = std::max (b, a.bottom()); }
    return { x, y, r - x, b - y };
}

// Kalibre's parts in a window of its own.
struct OwnScene
{
    OwnPart top { "top", partColours[0] };
    OwnPart a { "a", partColours[1] }, a1 { "a1", partColours[2] }, a2 { "a2", partColours[3] }, a2x { "a2x", partColours[4] }, b { "b", partColours[5] };
    Placed native;
    std::unique_ptr<kf::ui::Window> window;
    Noting system;

    std::vector<kf::ui::View*> parts() { return { &top, &a, &a1, &a2, &a2x, &b, &native }; }
    kf::ui::View* part (const std::string& n)
    {
        for (size_t i = 0; i < std::size (partNames); ++i)
            if (n == partNames[i]) return parts()[i];
        return nullptr;
    }
    std::string nameOf (const kf::ui::View* v)
    {
        for (size_t i = 0; i < std::size (partNames); ++i)
            if (parts()[i] == v) return partNames[i];
        return "none";
    }
    OwnScene()
    {
        top.add (a);
        a.add (a1);
        a.add (a2);
        a2.add (a2x);
        a2x.add (native);
        top.add (b);
        window = std::make_unique<kf::ui::Window> (top);
        window->setSize (300, 200);
        window->setSystem (&system);
    }
    ~OwnScene() { window->setSystem (nullptr); }
    void place (const std::string& n, int x, int y, int w, int h) { part (n)->setBounds ((float) x, (float) y, (float) w, (float) h); }
    void turn (const std::string& n, float s, float x, float y) { part (n)->setTransform (kf::draw::Transform::scaled (s).translated (x, y)); }

    // Everything it can be asked, now.
    std::vector<std::string> said()
    {
        std::vector<std::string> out;
        // What's under the pointer, on a grid finer than a point now and then.
        for (float y = 0; y < 200; y += 3.5f)
            for (float x = 0; x < 300; x += 3.5f)
                out.push_back (text (x, y) + " " + nameOf (window->viewAt ({ x, y })));
        // Points each way, each part's area in the window, and what's drawn again when it asks.
        for (size_t i = 1; i < std::size (partNames); ++i)
        {
            auto& o = *parts()[i];
            const std::string n = partNames[i];
            for (auto [px, py] : tried)
            {
                const auto there = kf::ui::Window::toWindow (o, { px, py });
                out.push_back (n + " to " + text (there.x, there.y));
                const auto back = kf::ui::Window::fromWindow (o, { px, py });
                out.push_back (n + " from " + text (back.x, back.y));
            }
            out.push_back (n + " area " + text (window->areaOf (o)));
            out.push_back (n + " in parent " + text (o.boundsInParent()));
            system.asked.clear();
            o.repaint();
            out.push_back (n + " redrawn " + text (united (system.asked)));
        }
        out.push_back ("native placed " + text (native.at) + (native.parent == &system ? "" : " (not in the window)"));
        return out;
    }
    kf::draw::Image picture() { return kf::draw::Image::drawn (300, 200, 1.0f, [this] (kf::draw::Canvas& g) { window->paint (g, { 0, 0, 300, 200 }); }); }
};

#if KALIBRE_TESTS_ASK_JUCE
// JUCE's, the same parts as JUCE's Components.
struct JucePart : juce::Component
{
    JucePart (const char* n, kf::draw::Colour c) : colour (c) { setName (n); }
    kf::draw::Colour colour;
    std::vector<std::string>* told = nullptr;
    void paint (juce::Graphics& g) override
    {
        kal::JuceCanvas canvas (g);
        drawPart (canvas, (float) getWidth(), (float) getHeight(), colour);
    }
    void childBoundsChanged (juce::Component* c) override { if (told) told->push_back (getName().toStdString() + " child " + c->getName().toStdString()); }
};

struct JuceTold : juce::ComponentListener
{
    std::vector<std::string>& out;
    explicit JuceTold (std::vector<std::string>& o) : out (o) {}
    void componentMovedOrResized (juce::Component& c, bool m, bool r) override
    {
        out.push_back (c.getName().toStdString() + " moved " + (m ? "1" : "0") + (r ? "1" : "0"));
    }
};

std::string text (juce::Rectangle<float> r) { return text (kf::draw::Rect { r.getX(), r.getY(), r.getWidth(), r.getHeight() }); }
std::string text (juce::Rectangle<int> r) { return text (r.toFloat()); }

// JUCE's internalRepaint, up to the top: clipped by each part, then put in its parent's space.
juce::Rectangle<int> juceRedrawn (juce::Component& c)
{
    auto area = c.getLocalBounds();
    juce::Component* at = &c;
    while (auto* up = at->getParentComponent())
    {
        area = up->getLocalArea (at, area.getIntersection (at->getLocalBounds()));
        at = up;
    }
    return area.getIntersection (at->getLocalBounds());
}

struct JuceScene
{
    JucePart top { "top", partColours[0] };
    JucePart a { "a", partColours[1] }, a1 { "a1", partColours[2] }, a2 { "a2", partColours[3] }, a2x { "a2x", partColours[4] }, b { "b", partColours[5] };
    juce::Component native;

    std::vector<juce::Component*> parts() { return { &top, &a, &a1, &a2, &a2x, &b, &native }; }
    juce::Component* part (const std::string& n)
    {
        for (auto* c : parts())
            if (c->getName().toStdString() == n) return c;
        return nullptr;
    }
    JuceScene()
    {
        native.setName ("native");
        top.setBounds (0, 0, 300, 200);
        top.setVisible (true);   // as a window's content is
        top.addAndMakeVisible (a);
        a.addAndMakeVisible (a1);
        a.addAndMakeVisible (a2);
        a2.addAndMakeVisible (a2x);
        a2x.addAndMakeVisible (native);
        top.addAndMakeVisible (b);
    }
    void place (const std::string& n, int x, int y, int w, int h) { part (n)->setBounds (x, y, w, h); }
    void turn (const std::string& n, float s, float x, float y) { part (n)->setTransform (juce::AffineTransform::scale (s).translated (x, y)); }

    std::vector<std::string> said()
    {
        std::vector<std::string> out;
        for (float y = 0; y < 200; y += 3.5f)
            for (float x = 0; x < 300; x += 3.5f)
            {
                auto* j = top.getComponentAt (juce::Point<float> (x, y));
                out.push_back (text (x, y) + " " + (j != nullptr ? j->getName().toStdString() : std::string ("none")));
            }
        for (auto* j : parts())
        {
            if (j == &top) continue;
            const auto n = j->getName().toStdString();
            for (auto [px, py] : tried)
            {
                const auto there = top.getLocalPoint (j, juce::Point<float> (px, py));
                out.push_back (n + " to " + text (there.x, there.y));
                const auto back = j->getLocalPoint (&top, juce::Point<float> (px, py));
                out.push_back (n + " from " + text (back.x, back.y));
            }
            out.push_back (n + " area " + text (top.getLocalArea (j, j->getLocalBounds().toFloat())));
            out.push_back (n + " in parent " + text (j->getBoundsInParent()));
            out.push_back (n + " redrawn " + text (juceRedrawn (*j)));
        }
        // The native child where JUCE's carrier would put it (its area in the window, UiJuce's HostedPlacer).
        out.push_back ("native placed " + text (top.getLocalArea (&native, native.getLocalBounds().toFloat())));
        return out;
    }
    kf::draw::Image picture()
    {
        juce::Image image (juce::Image::ARGB, 300, 200, true, juce::SoftwareImageType());
        {
            juce::Graphics g (image);
            top.paintEntireComponent (g, true);
        }
        return kal::testing::keptUi::kfPicture (image);
    }
};
#endif

// Both scenes, placed and turned alike.
struct Scene
{
    OwnScene own;
   #if KALIBRE_TESTS_ASK_JUCE
    JuceScene juce;
   #endif
    int compared = 0;
    Scene()
    {
        place ("a", 20, 10, 200, 150);
        place ("a1", 10, 10, 100, 60);
        place ("a2", 40, 40, 120, 100);
        place ("a2x", 0, 0, 50, 50);
        place ("native", 6, 8, 30, 20);
        place ("b", 150, 120, 100, 60);
    }
    void place (const std::string& n, int x, int y, int w, int h)
    {
        own.place (n, x, y, w, h);
       #if KALIBRE_TESTS_ASK_JUCE
        juce.place (n, x, y, w, h);
       #endif
    }
    void turn (const std::string& n, float s, float x, float y)
    {
        own.turn (n, s, x, y);
       #if KALIBRE_TESTS_ASK_JUCE
        juce.turn (n, s, x, y);
       #endif
    }
    // Everything the two can be asked, now, and the pixels (edges smoothed by the
    // system's own drawing may differ: the musician's rule).
    void compare (const char* what)
    {
        std::printf ("  %s\n", what);
        const auto name = "transform/" + std::to_string (compared++);
        std::vector<std::string> theirs;
        kf::draw::Image juces;
       #if KALIBRE_TESTS_ASK_JUCE
        theirs = juce.said();
        juces = juce.picture();
       #endif
        CHECK_EQ (kal::testing::keptUi::linesApart (kf::String (name), own.said(), theirs), 0);
        CHECK_EQ (kal::testing::keptUi::offFromJuce (kf::String (name), own.picture(), juces), 0);
    }
};
} // namespace

TEST ("stage 6 (0199, layer 7, piece 6): a view's transform is JUCE's: drawn, found under the pointer, its points and area, drawn again, told, and a native child in it placed, as JUCE's setTransform")
{
    Scene s;
    s.compare ("plain");
    s.turn ("a", 0.5f, 30, 15);
    s.compare ("a halved and moved");
    s.turn ("a2", 0.75f, 5, -3);
    s.compare ("a2 three quarters in it");
    s.turn ("b", 1.25f, -40, -30);
    s.compare ("b larger");
    s.turn ("a", 1.0f, 0, 0);
    s.compare ("a plain again");
    s.turn ("a2x", 0.6f, 12.5f, 7.25f);
    s.compare ("a2x by a fraction");

    // What's told as a transform changes (JUCE's sendMovedResizedMessages (false, false)).
    std::vector<std::string> mine, theirs;
    OwnTold ot (mine);
    for (auto* o : s.own.parts())
    {
        o->addWatcher (&ot);
        if (auto* p = dynamic_cast<OwnPart*> (o)) p->told = &mine;
    }
   #if KALIBRE_TESTS_ASK_JUCE
    JuceTold jt (theirs);
    for (auto* j : s.juce.parts())
    {
        j->addComponentListener (&jt);
        if (auto* p = dynamic_cast<JucePart*> (j)) p->told = &theirs;
    }
   #endif
    s.turn ("a2", 0.75f, 5, -3);   // the same again: nothing told
    s.turn ("a2", 0.5f, 5, -3);
    s.turn ("b", 1.0f, 0, 0);
    s.turn ("a1", 2.0f, 0, 0);
    for (auto* o : s.own.parts()) o->removeWatcher (&ot);
   #if KALIBRE_TESTS_ASK_JUCE
    for (auto* j : s.juce.parts()) j->removeComponentListener (&jt);
   #endif
    CHECK_EQ (kal::testing::keptUi::linesApart ("transform/told", mine, theirs), 0);
    s.compare ("after the telling");
}

// A native child (a plug-in's own window) in a view that's shrunk and cut: its window
// tells it the part of it that shows and how much it's shrunk, before where it is, and
// again whenever either changes, on every system (0199 layer 7, piece 6, as the rack's
// PluginClip cut and shrank a plug-in's window, 0058). The Mac's own cut is proved in
// TestNativeCutMac.mm; Windows' region and Linux's X shape are made from what's told here.
TEST ("stage 6 (0199, layer 7, piece 6): a native child in a view that's shrunk and cut is told the part of it that shows and how much it's shrunk, before its place, and again when either changes")
{
    struct Cut : kf::ui::Hosted
    {
        std::vector<std::string> told;
        static std::string text (kf::draw::Rect r)
        {
            char b[80];
            std::snprintf (b, sizeof (b), "%g,%g %gx%g", r.x, r.y, r.w, r.h);
            return b;
        }
        void hostIn (void* p, kf::draw::Rect r, bool s) override { told.push_back ("at " + (p != nullptr ? text (r) : std::string ("none")) + (s ? "" : " hidden")); }
        void cutTo (kf::draw::Rect shown, float scale) override { char b[24]; std::snprintf (b, sizeof (b), " x%g", scale); told.push_back ("cut " + text (shown) + b); }
    };
    kf::ui::View top, clip, panel;
    Cut child;
    top.add (clip);
    clip.add (panel);
    panel.add (child);
    clip.setBounds ({ 50, 40, 200, 150 });
    panel.setBounds ({ 0, 0, 300, 200 });
    child.setBounds ({ 0, 0, 300, 200 });
    kf::ui::Window window (top);
    window.setSize (400, 300);
    Noting system;
    auto step = [&] (std::function<void()> f, std::vector<std::string> want, const char* what)
    {
        child.told.clear();
        f();
        CHECK_EQ (child.told.size(), want.size());
        for (size_t i = 0; i < std::min (want.size(), child.told.size()); ++i)
        {
            if (child.told[i] != want[i]) std::printf ("  %s, %d: told \"%s\", wanted \"%s\"\n", what, (int) i, child.told[i].c_str(), want[i].c_str());
            CHECK_EQ (child.told[i], want[i]);
        }
    };
    step ([&] { window.setSystem (&system); }, { "cut 50,40 200x150 x1", "at 50,40 300x200" }, "first");
    step ([] {}, {}, "nothing changed");
    step ([&] { panel.setTransform (kf::draw::Transform::scaled (0.5f).translated (-20, -10)); },
          { "cut 50,40 130x90 x0.5", "at 30,30 150x100" }, "halved, moved up and left");
    step ([&] { panel.setTransform (kf::draw::Transform::scaled (0.75f).translated (10, 20)); },
          { "cut 60,60 190x130 x0.75", "at 60,60 225x150" }, "three quarters, inside");
    step ([&] { clip.setBounds ({ 50, 40, 100, 150 }); }, { "cut 60,60 90x130 x0.75", "at 60,60 225x150" }, "its clip narrower");
    step ([&] { top.setBounds ({ 0, 0, 400, 300 }); clip.setBounds ({ 50, 40, 400, 150 }); }, { "cut 60,60 225x130 x0.75", "at 60,60 225x150" }, "its clip wider than it");
    step ([&] { panel.setTransform (kf::draw::Transform::scaled (0.5f).translated (-400, 0)); },
          { "cut 0,0 0x0 x0.5", "at -350,40 150x100" }, "scrolled right out");
    step ([&] { panel.setTransform ({}); }, { "cut 50,40 300x150 x1", "at 50,40 300x200" }, "whole again");
    window.setSystem (nullptr);
}
