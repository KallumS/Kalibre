// A view's transform (kf::ui::View::setTransform, 0199 layer 7, piece 6, step 5a)
// against JUCE's Component::setTransform: the same parts, scaled and moved, in
// Kalibre's window and in JUCE's; what's under the pointer, where a point lands
// each way, each part's area in the window, what's drawn again when one asks,
// what's told as a transform changes, where a native child in one is put, and
// the pixels drawn, all the same.

#include "Check.h"
#include "DrawJuce.h"
#include "Ui.h"
#include "Window.h"

#include <juce_gui_basics/juce_gui_basics.h>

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
std::string text (juce::Rectangle<float> r) { return text (kf::draw::Rect { r.getX(), r.getY(), r.getWidth(), r.getHeight() }); }
std::string text (juce::Rectangle<int> r) { return text (r.toFloat()); }

void same (const std::vector<std::string>& mine, const std::vector<std::string>& theirs, const char* what)
{
    CHECK_EQ (mine.size(), theirs.size());
    int shown = 0, differ = 0;
    for (size_t i = 0; i < mine.size() && i < theirs.size(); ++i)
        if (mine[i] != theirs[i])
        {
            ++differ;
            if (++shown <= 12) std::printf ("  %s, step %d:\n    Kalibre's \"%s\"\n    JUCE's    \"%s\"\n", what, (int) i, mine[i].c_str(), theirs[i].c_str());
        }
    if (differ > 0) std::printf ("  %s: %d of %d differ\n", what, differ, (int) mine.size());
    CHECK_EQ (differ, 0);
}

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

struct OwnPart : kf::ui::View
{
    OwnPart (const char* n, kf::draw::Colour c) : name (n), colour (c) {}
    std::string name;
    kf::draw::Colour colour;
    std::vector<std::string>* told = nullptr;
    void paint (kf::draw::Canvas& c) override { drawPart (c, bounds().w, bounds().h, colour); }
    void childBoundsChanged (kf::ui::View& v) override { if (told) told->push_back (name + " child " + static_cast<OwnPart&> (v).name); }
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
    std::string name = "native";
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

struct Scene
{
    // JUCE's
    JucePart jTop { "top", kf::draw::Colour (0xff202020) };
    JucePart ja { "a", kf::draw::Colour (0xffc04040) }, ja1 { "a1", kf::draw::Colour (0xff40c040) },
             ja2 { "a2", kf::draw::Colour (0xffc0c040) }, ja2x { "a2x", kf::draw::Colour (0xffc040c0) },
             jb { "b", kf::draw::Colour (0xff40c0c0) };
    juce::Component jNative;
    // Kalibre's
    OwnPart top { "top", kf::draw::Colour (0xff202020) };
    OwnPart a { "a", kf::draw::Colour (0xffc04040) }, a1 { "a1", kf::draw::Colour (0xff40c040) },
            a2 { "a2", kf::draw::Colour (0xffc0c040) }, a2x { "a2x", kf::draw::Colour (0xffc040c0) },
            b { "b", kf::draw::Colour (0xff40c0c0) };
    Placed native;
    std::unique_ptr<kf::ui::Window> window;
    Noting system;

    std::vector<std::pair<juce::Component*, kf::ui::View*>> parts()
    {
        return { { &jTop, &top }, { &ja, &a }, { &ja1, &a1 }, { &ja2, &a2 }, { &ja2x, &a2x }, { &jb, &b }, { &jNative, &native } };
    }

    Scene()
    {
        jNative.setName ("native");
        jTop.setBounds (0, 0, 300, 200);
        jTop.setVisible (true);   // as a window's content is
        jTop.addAndMakeVisible (ja);
        ja.addAndMakeVisible (ja1);
        ja.addAndMakeVisible (ja2);
        ja2.addAndMakeVisible (ja2x);
        ja2x.addAndMakeVisible (jNative);
        jTop.addAndMakeVisible (jb);
        top.add (a);
        a.add (a1);
        a.add (a2);
        a2.add (a2x);
        a2x.add (native);
        top.add (b);
        window = std::make_unique<kf::ui::Window> (top);
        window->setSize (300, 200);
        window->setSystem (&system);
        place ("a", 20, 10, 200, 150);
        place ("a1", 10, 10, 100, 60);
        place ("a2", 40, 40, 120, 100);
        place ("a2x", 0, 0, 50, 50);
        place ("native", 6, 8, 30, 20);
        place ("b", 150, 120, 100, 60);
    }

    ~Scene() { window->setSystem (nullptr); }

    std::pair<juce::Component*, kf::ui::View*> part (const std::string& n)
    {
        for (auto& p : parts())
            if (p.first->getName().toStdString() == n) return p;
        return { nullptr, nullptr };
    }

    void place (const std::string& n, int x, int y, int w, int h)
    {
        auto [j, o] = part (n);
        j->setBounds (x, y, w, h);
        o->setBounds ((float) x, (float) y, (float) w, (float) h);
    }

    void turn (const std::string& n, float s, float x, float y)
    {
        auto [j, o] = part (n);
        j->setTransform (juce::AffineTransform::scale (s).translated (x, y));
        o->setTransform (kf::draw::Transform::scaled (s).translated (x, y));
    }

    std::string nameOf (const kf::ui::View* v)
    {
        for (auto& p : parts())
            if (p.second == v) return p.first->getName().toStdString();
        return "none";
    }
};

// Everything the two can be asked, now.
void compare (Scene& s, const char* what)
{
    std::vector<std::string> mine, theirs;
    // What's under the pointer, on a grid finer than a point now and then.
    for (float y = 0; y < 200; y += 3.5f)
        for (float x = 0; x < 300; x += 3.5f)
        {
            auto* j = s.jTop.getComponentAt (juce::Point<float> (x, y));
            theirs.push_back (text (x, y) + " " + (j != nullptr ? j->getName().toStdString() : std::string ("none")));
            mine.push_back (text (x, y) + " " + s.nameOf (s.window->viewAt ({ x, y })));
        }
    same (mine, theirs, (std::string (what) + ": under the pointer").c_str());
    mine.clear();
    theirs.clear();
    // Points each way, and each part's area in the window.
    for (auto& [j, o] : s.parts())
    {
        if (j == &s.jTop) continue;
        for (auto p : { juce::Point<float> (0, 0), juce::Point<float> (7.25f, 3.5f), juce::Point<float> (49, 61), juce::Point<float> (-4, 130.75f) })
        {
            const auto there = s.jTop.getLocalPoint (j, p);
            theirs.push_back (j->getName().toStdString() + " to " + text (there.x, there.y));
            const auto mineThere = kf::ui::Window::toWindow (*o, { p.x, p.y });
            mine.push_back (j->getName().toStdString() + " to " + text (mineThere.x, mineThere.y));
            const auto back = j->getLocalPoint (&s.jTop, p);
            theirs.push_back (j->getName().toStdString() + " from " + text (back.x, back.y));
            const auto mineBack = kf::ui::Window::fromWindow (*o, { p.x, p.y });
            mine.push_back (j->getName().toStdString() + " from " + text (mineBack.x, mineBack.y));
        }
        theirs.push_back (j->getName().toStdString() + " area " + text (s.jTop.getLocalArea (j, j->getLocalBounds().toFloat())));
        mine.push_back (j->getName().toStdString() + " area " + text (s.window->areaOf (*o)));
        theirs.push_back (j->getName().toStdString() + " in parent " + text (j->getBoundsInParent()));
        mine.push_back (j->getName().toStdString() + " in parent " + text (o->boundsInParent()));
        // Drawn again when it asks: the part of the window.
        s.system.asked.clear();
        o->repaint();
        theirs.push_back (j->getName().toStdString() + " redrawn " + text (juceRedrawn (*j)));
        mine.push_back (j->getName().toStdString() + " redrawn " + text (united (s.system.asked)));
    }
    // The native child where JUCE's carrier would put it (its area in the window, UiJuce's HostedPlacer).
    theirs.push_back ("native placed " + text (s.jTop.getLocalArea (&s.jNative, s.jNative.getLocalBounds().toFloat())));
    mine.push_back ("native placed " + text (s.native.at) + (s.native.parent == &s.system ? "" : " (not in the window)"));
    same (mine, theirs, (std::string (what) + ": points, areas, redrawn").c_str());

    // The pixels.
    juce::Image jImage (juce::Image::ARGB, 300, 200, true, juce::SoftwareImageType());
    {
        juce::Graphics g (jImage);
        s.jTop.paintEntireComponent (g, true);
    }
    juce::Image oImage (juce::Image::ARGB, 300, 200, true, juce::SoftwareImageType());
    {
        juce::Graphics g (oImage);
        kal::JuceCanvas canvas (g);
        s.window->paint (canvas, { 0, 0, 300, 200 });
    }
    int differ = 0, far = 0;
    for (int y = 0; y < 200; ++y)
        for (int x = 0; x < 300; ++x)
        {
            const auto p = jImage.getPixelAt (x, y), q = oImage.getPixelAt (x, y);
            const int d = std::max ({ std::abs ((int) p.getRed() - (int) q.getRed()), std::abs ((int) p.getGreen() - (int) q.getGreen()),
                                      std::abs ((int) p.getBlue() - (int) q.getBlue()), std::abs ((int) p.getAlpha() - (int) q.getAlpha()) });
            if (d > 0) ++differ;
            if (d > 40)
            {
                if (++far <= 6) std::printf ("  %s: pixel %d,%d Kalibre's %08x JUCE's %08x\n", what, x, y, (unsigned) q.getARGB(), (unsigned) p.getARGB());
            }
        }
    if (differ > 0) std::printf ("  %s: %d pixels differ, %d by more than an edge's shading\n", what, differ, far);
    CHECK_EQ (far, 0);
    if (const char* folder = std::getenv ("KALIBRE_TRANSFORM_PICTURES"))
    {
        for (auto [img, side] : { std::pair { &jImage, "juce" }, std::pair { &oImage, "kalibre" } })
        {
            juce::File f (juce::String (folder) + "/" + what + "-" + side + ".png");
            f.deleteFile();
            juce::FileOutputStream out (f);
            juce::PNGImageFormat().writeImageToStream (*img, out);
        }
    }
}
} // namespace

TEST ("stage 6 (0199, layer 7, piece 6): a view's transform is JUCE's: drawn, found under the pointer, its points and area, drawn again, told, and a native child in it placed, as JUCE's setTransform")
{
    Scene s;
    compare (s, "plain");
    s.turn ("a", 0.5f, 30, 15);
    compare (s, "a halved and moved");
    s.turn ("a2", 0.75f, 5, -3);
    compare (s, "a2 three quarters in it");
    s.turn ("b", 1.25f, -40, -30);
    compare (s, "b larger");
    s.turn ("a", 1.0f, 0, 0);
    compare (s, "a plain again");
    s.turn ("a2x", 0.6f, 12.5f, 7.25f);
    compare (s, "a2x by a fraction");

    // What's told as a transform changes (JUCE's sendMovedResizedMessages (false, false)).
    std::vector<std::string> mine, theirs;
    JuceTold jt (theirs);
    OwnTold ot (mine);
    for (auto& [j, o] : s.parts())
    {
        j->addComponentListener (&jt);
        o->addWatcher (&ot);
        if (auto* p = dynamic_cast<JucePart*> (j)) p->told = &theirs;
        if (auto* p = dynamic_cast<OwnPart*> (o)) p->told = &mine;
    }
    s.top.told = &mine;
    s.turn ("a2", 0.75f, 5, -3);   // the same again: nothing told
    s.turn ("a2", 0.5f, 5, -3);
    s.turn ("b", 1.0f, 0, 0);
    s.turn ("a1", 2.0f, 0, 0);
    for (auto& [j, o] : s.parts())
    {
        j->removeComponentListener (&jt);
        o->removeWatcher (&ot);
    }
    same (mine, theirs, "told");
    compare (s, "after the telling");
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
