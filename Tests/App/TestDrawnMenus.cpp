// Stage 6, layer 5 (decision 0199): Windows' and Linux's menus drawn by
// Kalibre itself in a window of its own (kf::ui::DrawnMenu), held against
// JUCE's PopupMenu shown the same way through the same calls and driven by
// the same events: the menus' own windows told of the pointer as the system
// tells them, a window of Kalibre's own pressed in and given the keys.
//
// JUCE's menu looks at the real pointer (where it's over) and at whether the
// test program is the one in front; neither can be set by a test. So the
// menus are put on the half of the screen away from the pointer, and Kalibre's
// is asked the same questions (the pointer's real place, the program in front)
// as JUCE's: the two then answer the same whatever the screen. What only shows
// with the pointer over a menu and the program in front is held against
// JUCE's rules on Kalibre's alone, its questions answered by the test.
#include "Check.h"
#include "Threads.h"
#include "Clock.h"
#include "Messages.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "UiJuce.h"
#include "JuceMenus.h"
#include "Theme.h"
#include "JuceLook.h"
#include "DrawnMenu.h"
#include "MenuBar.h"
#include "DrawJuce.h"
#include "Window.h"

#include <cstdlib>
#include <optional>
#include <string>
#include <vector>

using namespace juce;
namespace uikf = kal::uikf;
using kf::ui::DrawnMenu;

namespace
{
// Sets a switch for the test, and puts back what was there.
struct Switch
{
    Switch (const char* n, const char* value) : name (n)
    {
        if (const char* v = std::getenv (name)) { had = true; was = v; }
        set (value);
    }
    ~Switch() { set (had ? was.c_str() : nullptr); }
    void set (const char* value)
    {
       #if KF_WINDOWS
        _putenv_s (name, value != nullptr ? value : "");
       #else
        if (value != nullptr) ::setenv (name, value, 1);
        else ::unsetenv (name);
       #endif
    }
    const char* name;
    bool had = false;
    std::string was;
};

void settle (int ms = 80) { kf::messages::runDispatchLoopUntil (ms); }

// The menus the bridge shows, one kind or the other: JUCE's PopupMenu, or
// Kalibre's drawn one (on the Mac only when asked, KALIBRE_DRAWN_MENUS=on);
// shown on the screen, not held as the test program holds them.
struct Showing
{
    explicit Showing (bool drawnOne)
        : juceOnes (! drawnOne), drawnOnes ("KALIBRE_DRAWN_MENUS", drawnOne ? "on" : nullptr)
    {
        uikf::holdMenusForTests (false);
    }
    ~Showing()
    {
        uikf::dismissMenus();
        ModifierKeys::currentModifiers = {};
        settle (120);
        uikf::holdMenusForTests (true);
    }
    kal::testing::JuceMenus juceOnes;   // JUCE's PopupMenu, as KALIBRE_JUCE_MENUS=on gave (0199 layer 7)
    Switch drawnOnes;
};

bool drawnAvailable()
{
    Showing s (true);
    return uikf::drawnMenus();
}

// JUCE's menu windows open now, the menu's first, then each submenu's.
std::vector<Component*> juceWindows()
{
    std::vector<Component*> out;
    auto* mm = ModalComponentManager::getInstance();
    for (int i = mm->getNumModalComponents(); --i >= 0;)
        if (auto* c = mm->getModalComponent (i); c != nullptr && c->getName() == "menu" && c->isVisible()) out.push_back (c);
    return out;
}

std::string place (Rectangle<int> r)
{
    return std::to_string (r.getX()) + "," + std::to_string (r.getY()) + " " + std::to_string (r.getWidth()) + "x" + std::to_string (r.getHeight());
}
Rectangle<int> toInt (kf::draw::Rect r) { return Rectangle<float> (r.x, r.y, r.w, r.h).toNearestInt(); }

// An item of JUCE's drawn lit: the highlight's colour just inside its edge.
bool juceLit (Component& item)
{
    if (item.getWidth() < 4 || item.getHeight() < 4) return false;
    const auto snap = item.createComponentSnapshot (item.getLocalBounds(), true, 1.0f);
    const auto c = snap.getPixelAt (2, 2);
    const auto want = kal::theme::rule;
    return c.getAlpha() > 250 && std::abs (c.getRed() - want.getRed()) < 3 && std::abs (c.getGreen() - want.getGreen()) < 3
        && std::abs (c.getBlue() - want.getBlue()) < 3;
}

// What's open, as words: each window's place on the screen, each item's in it, the one lit.
std::string seen (bool drawn)
{
    std::string s;
    if (drawn)
    {
        for (int i = 0; i < DrawnMenu::levels(); ++i)
        {
            s += "[" + place (toInt (DrawnMenu::frameOf (i))) + " lit " + std::to_string (DrawnMenu::litOf (i)) + ":";
            for (auto& r : DrawnMenu::itemsOf (i)) s += " " + place (toInt (r));
            s += "]";
        }
    }
    else
    {
        for (auto* w : juceWindows())
        {
            int lit = -1;
            std::string items;
            for (int k = 0; k < w->getNumChildComponents(); ++k)
            {
                auto* c = w->getChildComponent (k);
                items += " " + place (c->getBounds());
                if (juceLit (*c)) lit = k;
            }
            s += "[" + place (w->getScreenBounds()) + " lit " + std::to_string (lit) + ":" + items + "]";
        }
    }
    return s.empty() ? "none" : s;
}

// Just the windows and what's lit (the steps of a test, where the places were checked once).
std::string lit (bool drawn)
{
    std::string s;
    if (drawn)
        for (int i = 0; i < DrawnMenu::levels(); ++i) s += "[" + place (toInt (DrawnMenu::frameOf (i))) + " " + std::to_string (DrawnMenu::litOf (i)) + "]";
    else
        for (auto* w : juceWindows())
        {
            int l = -1;
            for (int k = 0; k < w->getNumChildComponents(); ++k)
                if (juceLit (*w->getChildComponent (k))) l = k;
            s += "[" + place (w->getScreenBounds()) + " " + std::to_string (l) + "]";
        }
    return s.empty() ? "none" : s;
}

// Just what's lit in each window open (the steps of a test where the places were checked once).
std::string litOnly (bool drawn)
{
    std::string s;
    if (drawn)
        for (int i = 0; i < DrawnMenu::levels(); ++i) s += "[" + std::to_string (DrawnMenu::litOf (i)) + "]";
    else
        for (auto* w : juceWindows())
        {
            int l = -1;
            for (int k = 0; k < w->getNumChildComponents(); ++k)
                if (juceLit (*w->getChildComponent (k))) l = k;
            s += "[" + std::to_string (l) + "]";
        }
    return s.empty() ? "none" : s;
}

// Whether JUCE's menu, open now, can be pointed at: it asks the system which window
// is at a point, and none of the program's is while the screen is locked or another
// window lies over it. Then what JUCE's would do is the written rule (JUCE's code, read).
bool juceCanBePointedAt()
{
    const auto all = juceWindows();
    if (all.empty()) return false;
    auto* w = all.back();
    auto* peer = w->getPeer();
    return peer != nullptr && w->getNumChildComponents() > 0
        && peer->contains (w->getChildComponent (w->getNumChildComponents() - 1)->getBounds().getCentre(), true);
}

// An item's middle on the screen, in the window it's in.
Point<int> itemAt (bool drawn, int level, int index, int dx = 0, int dy = 0)
{
    Rectangle<int> frame, r;
    if (drawn)
    {
        frame = toInt (DrawnMenu::frameOf (level));
        const auto all = DrawnMenu::itemsOf (level);
        if (index < (int) all.size()) r = toInt (all[(size_t) index]);
    }
    else
    {
        const auto all = juceWindows();
        if (level < (int) all.size())
        {
            frame = all[(size_t) level]->getScreenBounds();
            if (index < all[(size_t) level]->getNumChildComponents()) r = all[(size_t) level]->getChildComponent (index)->getBounds();
        }
    }
    return frame.getPosition() + r.getCentre() + Point<int> (dx, dy);
}

// The half of the main screen the pointer isn't on: JUCE's menu asks where the
// real pointer is, so the menus are kept away from it.
Rectangle<int> awayFromPointer()
{
    const auto* d = Desktop::getInstance().getDisplays().getPrimaryDisplay();
    const auto all = d != nullptr ? d->userBounds.toNearestInt() : Rectangle<int> (0, 0, 1440, 900);
    const auto p = Desktop::getMousePosition();
    return p.x < all.getCentreX() ? all.withLeft (all.getCentreX()) : all.withRight (all.getCentreX());
}
bool rightHalf (Rectangle<int> half)
{
    const auto* d = Desktop::getInstance().getDisplays().getPrimaryDisplay();
    return d == nullptr || half.getX() > (int) d->userBounds.getX();
}

// The events, as each kind of menu is told them by the system: Kalibre's
// through the window of its own under the pointer (a menu's, or another one
// of Kalibre's), JUCE's through its menu window's peer, as the system's
// events reach JUCE. A press off the menus lands in a window of Kalibre's own,
// for both; the keys go to it too (the window with the keys).
struct Hand
{
    explicit Hand (bool d) : drawn (d) { elsewhere.setSize (20000, 20000); }
    enum class Kind { move, down, drag, up };

    void at (Kind kind, Point<int> p)
    {
        const bool held = kind == Kind::down || kind == Kind::drag;
        const ModifierKeys mods (held ? ModifierKeys::leftButtonModifier : 0);
        ModifierKeys::currentModifiers = mods;   // as JUCE's peers set them before telling of an event
        if (grabbed != nullptr)   // a press that began on a JUCE window stays with it until let go
        {
            auto* peer = grabbed->getPeer();
            if (peer != nullptr)
                peer->handleMouseEvent (MouseInputSource::InputSourceType::mouse, peer->globalToLocal (p.toFloat()), mods,
                                        MouseInputSource::defaultPressure, MouseInputSource::defaultOrientation, kf::time::nowMs());
            if (kind == Kind::up) grabbed = nullptr;
            return;
        }
        if (drawn)
        {
            kf::ui::Window* w = &elsewhere;
            kf::draw::Point local { (float) p.x, (float) p.y };
            for (int i = DrawnMenu::levels(); --i >= 0;)
            {
                const auto f = toInt (DrawnMenu::frameOf (i));
                if (f.contains (p))
                {
                    w = DrawnMenu::windowOf (i);
                    const auto o = w->getSystem() != nullptr ? w->getSystem()->screenOrigin() : kf::draw::Point {};
                    local = { (float) p.x - o.x, (float) p.y - o.y };
                    break;
                }
            }
            const double t = kf::time::msCounterHiRes() / 1000.0;
            const auto m = uikf::toKf (mods);
            if (kind == Kind::move) w->mouseMove (local, m, t);
            else if (kind == Kind::down) w->mouseDown (local, m, t);
            else if (kind == Kind::drag) w->mouseDrag (local, m, t);
            else w->mouseUp (local, m, t);
            return;
        }
        Component* under = nullptr;
        const auto all = juceWindows();
        for (auto it = all.rbegin(); it != all.rend(); ++it)
            if ((*it)->getScreenBounds().contains (p)) { under = *it; break; }
        if (under == nullptr)
        {
            // Off the menus: a window of Kalibre's own (the press goes to what's modal there).
            const double t = kf::time::msCounterHiRes() / 1000.0;
            const kf::draw::Point local { (float) p.x, (float) p.y };
            if (kind == Kind::down) elsewhere.mouseDown (local, uikf::toKf (mods), t);
            else if (kind == Kind::up) elsewhere.mouseUp (local, {}, t);
            else elsewhere.mouseMove (local, uikf::toKf (mods), t);
            return;
        }
        if (auto* peer = under->getPeer())
            peer->handleMouseEvent (MouseInputSource::InputSourceType::mouse, peer->globalToLocal (p.toFloat()), mods,
                                    MouseInputSource::defaultPressure, MouseInputSource::defaultOrientation, kf::time::nowMs());
    }
    void move (Point<int> p) { at (Kind::move, p); }
    void click (Point<int> p) { at (Kind::down, p); at (Kind::up, p); }

    void wheel (Point<int> p, float deltaY)
    {
        if (drawn)
        {
            for (int i = DrawnMenu::levels(); --i >= 0;)
                if (toInt (DrawnMenu::frameOf (i)).contains (p))
                {
                    auto* w = DrawnMenu::windowOf (i);
                    const auto o = w->getSystem() != nullptr ? w->getSystem()->screenOrigin() : kf::draw::Point {};
                    w->wheel ({ (float) p.x - o.x, (float) p.y - o.y }, kf::ui::Wheel { 0.0f, deltaY, false, false, false }, {},
                              kf::time::msCounterHiRes() / 1000.0);
                    return;
                }
            return;
        }
        const auto all = juceWindows();
        for (auto it = all.rbegin(); it != all.rend(); ++it)
            if ((*it)->getScreenBounds().contains (p))
            {
                MouseWheelDetails d;
                d.deltaX = 0.0f;
                d.deltaY = deltaY;
                d.isReversed = d.isSmooth = d.isInertial = false;
                if (auto* peer = (*it)->getPeer())
                    peer->handleMouseWheel (MouseInputSource::InputSourceType::mouse, peer->globalToLocal (p.toFloat()), kf::time::nowMs(), d);
                return;
            }
    }

    void key (int code, char32_t c = 0) { elsewhere.key (kf::ui::Key (code, {}, c)); }

    bool drawn;
    Component* grabbed = nullptr;
    kf::ui::View blank;
    kf::ui::Window elsewhere { blank };   // a window of Kalibre's own with no screen: its places are the screen's
};

// What was answered and done, in order.
struct Told
{
    std::vector<std::string> said;
    uikf::Answer answer() { return [this] (int r) { said.push_back ("answer " + std::to_string (r)); }; }
    std::function<void()> action (int id) { return [this, id] { said.push_back ("action " + std::to_string (id)); }; }
    std::string all() const
    {
        std::string s;
        for (auto& w : said) s += (s.empty() ? "" : ", ") + w;
        return s.empty() ? "nothing" : s;
    }
};

// A menu with every kind of item, its actions told.
kf::ui::Menu mixed (Told& told)
{
    kf::ui::Menu sub;
    sub.addItem (11, "Eleven");
    sub.addItem (12, "Twelve (Greyed)", false);
    sub.addItem (kf::ui::Menu::Item ("Thirteen").setID (13).setAction (told.action (13)));
    kf::ui::Menu m;
    m.addSectionHeader ("Heading");
    m.addItem (kf::ui::Menu::Item ("One").setID (1).setAction (told.action (1)).setKeys ("Ctrl+1"));
    m.addItem (2, "Two, Greyed", false);
    m.addSeparator();
    m.addItem (3, "Three, Ticked", true, true);
    m.addSubMenu ("More", sub);
    m.addItem (kf::ui::Menu::Item ("Four, with longer words than the others").setID (4).setAction (told.action (4)));
    m.addSubMenu ("Nothing In It", kf::ui::Menu());
    m.addSeparator();   // a last separator isn't shown, as JUCE's
    return m;
}

kf::ui::Menu numbered (int n, int from = 1)
{
    kf::ui::Menu m;
    for (int i = 0; i < n; ++i) m.addItem (from + i, kf::String ("Item " + std::to_string (from + i)));
    return m;
}

// Kalibre's drawn menu told it's in front, and where the pointer is, by the test
// (as on a person's screen); put back as it was after.
struct AsInFront
{
    explicit AsInFront (Rectangle<int> somewhere)
    {
        // Its system made ready first (the bridge does it as the first menu shows).
        {
            Showing s (true);
            uikf::showAt (numbered (1), somewhere);
            uikf::dismissMenus();
            settle (40);
        }
        before = DrawnMenu::system();
        DrawnMenu::system().pointer = [this] { return kf::draw::Point { (float) pointer.x, (float) pointer.y }; };
        DrawnMenu::system().inFront = [this] { return front; };
    }
    ~AsInFront() { DrawnMenu::setSystem (before); }
    DrawnMenu::System before;
    Point<int> pointer;
    bool front = true;
};

void waitForAnswer (Told& t, size_t count)
{
    for (int i = 0; i < 100 && t.said.size() < count; ++i) settle (10);
    settle (30);
}
} // namespace

//==============================================================================
TEST ("stage 6 (0199, layer 5): Windows' and Linux's menus are Kalibre's own, drawn by it (JUCE's way back, KALIBRE_JUCE_MENUS=on, gone in layer 7); the Mac keeps its own (drawn ones there only with KALIBRE_DRAWN_MENUS=on), and the test program holds Kalibre's open as it does the Mac's")
{
    kal::theme::JuceLook look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    {
        Switch theirs ("KALIBRE_JUCE_MENUS", nullptr), own ("KALIBRE_OWN_MENUS", nullptr), drawn ("KALIBRE_DRAWN_MENUS", nullptr);
        CHECK (uikf::ownMenus());
       #if KF_MAC
        CHECK (uikf::macMenusOn());
        CHECK (! uikf::drawnMenus());
        drawn.set ("on");
        CHECK (uikf::drawnMenus());
        CHECK (! uikf::macMenusOn());
       #else
        CHECK (uikf::drawnMenus());
       #endif
        // Held, as the Mac's: what's held is the menu, and choosing in it gives the action then the answer.
        Told told;
        auto m = mixed (told);
        uikf::show (m, told.answer());
        CHECK (uikf::heldMenu() != nullptr);
        CHECK (uikf::menuOpen());
        CHECK_EQ (DrawnMenu::levels(), 0);   // not on the screen
        uikf::chooseInHeldMenu (4);
        waitForAnswer (told, 2);
        CHECK_EQ (told.all(), std::string ("action 4, answer 4"));
        CHECK (! uikf::menuOpen());
        // JUCE's way back is gone (layer 7): KALIBRE_JUCE_MENUS=on and KALIBRE_OWN_MENUS=off change nothing
        // ("stage 6 (0199, layer 2): a menu Kalibre opens is Kalibre's own…" in TestJuceGone.cpp).
        theirs.set ("on");
        own.set ("off");
        CHECK (uikf::ownMenus());
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

//==============================================================================
TEST ("stage 6 (0199, layer 5): Kalibre's drawn menu is laid out as JUCE's PopupMenu: its window's size and place below or above an area, at a point, beside the screen's edges, every item's place (headings, separators, keys' words), columns, and a menu taller than the screen")
{
    kal::theme::JuceLook look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    if (! drawnAvailable()) { std::printf ("  (no window of Kalibre's own here: skipped)\n"); LookAndFeel::setDefaultLookAndFeel (nullptr); return; }
    {
        const auto half = awayFromPointer();
        const bool right = rightHalf (half);
        Told told;
        const auto m = mixed (told);
        const auto many = numbered (60);
        const auto tooMany = numbered (400);
        // Beside an area: in the middle; at the bottom (it goes above); at the screen's outer side; at the top.
        const int side = right ? half.getRight() - 70 : half.getX() + 4;
        const std::vector<Rectangle<int>> areas {
            { half.getCentreX() - 60, half.getCentreY() - 100, 120, 24 },
            { half.getCentreX() - 60, half.getBottom() - 40, 120, 24 },
            { side, half.getCentreY(), 66, 24 },
            { half.getCentreX(), half.getY() + 2, 100, 20 },
            // At a point (an area with no size): in the middle, near the bottom, near the outer side.
            { half.getCentreX(), half.getCentreY() - 50, 0, 0 },
            { half.getCentreX(), half.getBottom() - 20, 0, 0 },
            { right ? half.getRight() - 10 : half.getX() + 10, half.getCentreY(), 0, 0 },
        };
        int checked = 0;
        for (const auto* menu : { &m, &many, &tooMany })
            for (auto& area : areas)
            {
                std::string juce, own;
                for (bool drawn : { false, true })
                {
                    Showing s (drawn);
                    uikf::showAt (*menu, area);
                    (drawn ? own : juce) = seen (drawn);
                }
                CHECK_EQ (own, juce);
                CHECK (juce != "none");
                ++checked;
            }
        // Beside a JUCE part (its target component): its screen bounds.
        Component target;
        target.setBounds (half.getCentreX() - 50, half.getCentreY() + 120, 100, 30);
        target.addToDesktop (ComponentPeer::windowIsTemporary);
        target.setVisible (true);
        settle (50);
        std::string juce, own;
        for (bool drawn : { false, true })
        {
            Showing s (drawn);
            uikf::show (m, &target, {});
            (drawn ? own : juce) = seen (drawn);
        }
        CHECK_EQ (own, juce);
        target.removeFromDesktop();
        std::printf ("  %d places held against JUCE's (one of them: %s)\n", checked + 1, juce.substr (0, 120).c_str());
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

//==============================================================================
TEST ("stage 6 (0199, layer 5): a list's menu (a combo box's) drawn by Kalibre is JUCE's: as wide as its box, one column, items its box's height, the chosen item over the box and lit, scrolled to it in a long list, kept on the screen")
{
    kal::theme::JuceLook look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    if (! drawnAvailable()) { LookAndFeel::setDefaultLookAndFeel (nullptr); return; }
    {
        const auto half = awayFromPointer();
        const auto shortList = numbered (6);
        const auto longList = numbered (90);
        struct Case { const kf::ui::Menu* menu; Rectangle<int> box; int chosen; };
        const std::vector<Case> cases {
            { &shortList, { half.getCentreX() - 80, half.getCentreY(), 160, 22 }, 3 },
            { &shortList, { half.getCentreX() - 80, half.getCentreY(), 160, 22 }, 0 },
            { &shortList, { half.getCentreX() - 80, half.getBottom() - 30, 160, 22 }, 6 },
            { &shortList, { half.getCentreX() - 80, half.getY() + 4, 160, 22 }, 1 },
            { &longList, { half.getCentreX() - 80, half.getCentreY(), 200, 20 }, 70 },
            { &longList, { half.getCentreX() - 80, half.getY() + 40, 200, 20 }, 2 },
            { &longList, { half.getCentreX() - 80, half.getBottom() - 60, 90, 18 }, 88 },
        };
        int n = 0;
        for (auto& c : cases)
        {
            kf::ui::MenuShape shape;
            shape.minimumWidth = c.box.getWidth();
            shape.itemHeight = c.box.getHeight();
            shape.chosen = c.chosen;
            shape.oneColumn = true;
            std::string juce, own;
            for (bool drawn : { false, true })
            {
                Showing s (drawn);
                uikf::showList (*c.menu, c.box, shape);
                (drawn ? own : juce) = seen (drawn);
            }
            CHECK_EQ (own, juce);
            if (n++ == 0) std::printf ("  a list of 6, the third chosen: %s\n", juce.substr (0, 140).c_str());
        }
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

//==============================================================================
TEST ("stage 6 (0199, layer 5): the keys in Kalibre's drawn menu are JUCE's: Up and Down past what can't be chosen and round, Right into a submenu and Left out, Return and Space choose, Escape closes; the answer, then the item's action, once it's gone")
{
    kal::theme::JuceLook look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    if (! drawnAvailable()) { LookAndFeel::setDefaultLookAndFeel (nullptr); return; }
    {
        const auto half = awayFromPointer();
        const Rectangle<int> area (half.getCentreX() - 60, half.getCentreY() - 150, 120, 24);
        using K = kf::ui::Key;
        struct Run { std::vector<int> keys; };
        const std::vector<Run> runs {
            { { K::down, K::down, K::down, K::down, K::right, K::down, K::down, K::up, K::left, K::down, K::enter } },
            { { K::down, K::down, K::down, K::right, K::down, K::enter } },
            { { K::up, K::up, K::up, K::down, K::down, K::space } },
            { { K::down, K::left, K::right, K::escape } },
            { { K::up, K::up, K::right, K::up, K::down, K::down, K::down, K::down, K::escape } },
        };
        for (auto& run : runs)
        {
            std::string said[2];
            for (bool drawn : { false, true })
            {
                Told told;
                {
                    Showing s (drawn);
                    const auto m = mixed (told);
                    uikf::showAt (m, area, told.answer());
                    Hand hand (drawn);
                    std::string steps;
                    for (int k : run.keys)
                    {
                        hand.key (k, k == K::space ? U' ' : 0);
                        steps += lit (drawn) + " ";
                    }
                    waitForAnswer (told, 1);
                    said[drawn ? 1 : 0] = steps + "| " + told.all();
                }
            }
            CHECK_EQ (said[1], said[0]);
            std::printf ("  %s\n", said[0].substr (said[0].size() > 160 ? said[0].size() - 160 : 0).c_str());
        }
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

//==============================================================================
TEST ("stage 6 (0199, layer 5): the pointer in Kalibre's drawn menu is JUCE's: the item under it lit (a greyed one not), a submenu opened after a moment on its item and kept while the pointer heads for it, a click choosing (not a greyed item, a heading or a separator), the wheel scrolling a long menu")
{
    kal::theme::JuceLook look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    if (! drawnAvailable()) { LookAndFeel::setDefaultLookAndFeel (nullptr); return; }
    {
        const auto half = awayFromPointer();
        const Rectangle<int> area (half.getCentreX() - 60, half.getCentreY() - 150, 120, 24);
        // JUCE's, read from its code, for when its menu can't be pointed at here.
        const std::string rule = "[1] [-1] [5] [5][-1] [5][-1] [6] [-1] [-1] [-1] none | answer 4, action 4";
        std::string said[2];
        // JUCE's own isn't held against (corrected after Build 884, brand new): with its submenu
        // open the menu under it is blocked (modal), and JUCE tells it of a move there only from
        // the real pointer (Component::internalMouseMove: Desktop::sendMouseMove) and of a press by
        // asking where the real pointer is (inputAttemptWhenModal). The real pointer is kept away
        // from the menus here, so its own run can't follow these events: held against its rule,
        // its own printed.
        const bool juceLive = false;
        for (bool drawn : { false, true })
        {
            Told told;
            std::string steps;
            {
                Showing s (drawn);
                const auto m = mixed (told);
                uikf::showAt (m, area, told.answer());
                // Kalibre's told the pointer is where the hand's events put it, as a person's is
                // (JUCE's own isn't held against here). The real one may lie under the submenu,
                // which opens toward the screen's middle (CI's Windows, Build 886: its pointer at
                // the middle of a 1024-wide screen), and by JUCE's rule the menu then ignores moves
                // on itself (isOverChildren asks where the real pointer is).
                const auto before = DrawnMenu::system();
                Point<int> pointer { half.getCentreX(), half.getBottom() - 10 };
                if (drawn) DrawnMenu::system().pointer = [&] { return kf::draw::Point { (float) pointer.x, (float) pointer.y }; };
                Hand hand (drawn);
                auto move = [&] (Point<int> p) { pointer = p; hand.move (p); };
                auto click = [&] (Point<int> p) { pointer = p; hand.click (p); };
                auto step = [&] { steps += litOnly (drawn) + " "; };
                // Items 0 heading, 1 One, 2 greyed, 3 separator, 4 Three, 5 More (a submenu), 6 Four, 7 Nothing In It.
                move (itemAt (drawn, 0, 1)); step();
                move (itemAt (drawn, 0, 2)); step();
                move (itemAt (drawn, 0, 5)); step();
                kf::Thread::sleep (150);   // JUCE's 100 ms on the item
                const auto from = itemAt (drawn, 0, 5, 1);
                move (from); step();
                // Toward the submenu, half way to it, over the item below: kept.
                Rectangle<int> sub, root;
                if (drawn && DrawnMenu::levels() > 1) { sub = toInt (DrawnMenu::frameOf (1)); root = toInt (DrawnMenu::frameOf (0)); }
                if (! drawn && juceWindows().size() > 1) { sub = juceWindows()[1]->getScreenBounds(); root = juceWindows()[0]->getScreenBounds(); }
                const int edge = sub.getX() > root.getX() ? sub.getX() : sub.getRight();
                const int below = itemAt (drawn, 0, 6).y - (itemAt (drawn, 0, 6).y - from.y) / 2 + 3;
                move ({ from.x + (edge - from.x) / 2, below }); step();
                // Straight down, away from it: the submenu goes, the item there lit.
                move (itemAt (drawn, 0, 6)); step();
                kf::Thread::sleep (260);   // a click counts 250 ms after the menu opened, as JUCE's
                click (itemAt (drawn, 0, 2)); step();   // greyed: nothing
                click (itemAt (drawn, 0, 0)); step();   // the heading: nothing
                click (itemAt (drawn, 0, 3)); step();   // the separator: nothing
                move (itemAt (drawn, 0, 6));
                click (itemAt (drawn, 0, 6)); step();
                waitForAnswer (told, 2);
                if (drawn) DrawnMenu::setSystem (before);   // before `pointer` goes and Showing's settle runs the timer
            }
            said[drawn ? 1 : 0] = steps + "| " + told.all();
        }
        if (! juceLive)
        {
            std::printf ("  (held against JUCE's rule; JUCE's own, driven away from the real pointer, gave %s)\n", said[0].c_str());
            said[0] = rule;
        }
        CHECK_EQ (said[1], said[0]);
        std::printf ("  %s\n", said[0].c_str());
        // The wheel: a list too long for the screen, scrolled down twice and up once over an item.
        std::string wheeled[2];
        for (bool drawn : { false, true })
        {
            Showing s (drawn);
            kf::ui::MenuShape shape;
            shape.minimumWidth = 150;
            shape.itemHeight = 20;
            shape.oneColumn = true;
            uikf::showList (numbered (200), juce::Rectangle<int> { half.getCentreX() - 75, half.getCentreY(), 150, 20 }, shape);
            Hand hand (drawn);
            const auto middle = drawn ? toInt (DrawnMenu::frameOf (0)).getCentre() : juceWindows()[0]->getScreenBounds().getCentre();
            std::string steps = seen (drawn).substr (0, 120) + " ";
            for (float d : { -0.25f, -0.25f, 0.25f, 0.1f })
            {
                hand.wheel (middle, d);
                const auto at = drawn ? toInt (DrawnMenu::itemsOf (0)[0]) : juceWindows()[0]->getChildComponent (0)->getBounds();
                steps += place (at) + " ";
            }
            wheeled[drawn ? 1 : 0] = steps;
        }
        CHECK_EQ (wheeled[1], wheeled[0]);
        std::printf ("  wheel: %s\n", wheeled[0].substr (wheeled[0].size() > 90 ? wheeled[0].size() - 90 : 0).c_str());
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

//==============================================================================
TEST ("stage 6 (0199, layer 5): Kalibre's drawn menu goes as JUCE's: a press off it or Escape closes it and answers 0, and a press on what opens it, dragged to an item and let go, chooses it (let go at once, it stays open)")
{
    kal::theme::JuceLook look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    if (! drawnAvailable()) { LookAndFeel::setDefaultLookAndFeel (nullptr); return; }
    {
        const auto half = awayFromPointer();
        const Rectangle<int> area (half.getCentreX() - 60, half.getCentreY() - 150, 120, 24);
        const Point<int> off { half.getCentreX(), half.getBottom() - 10 };
        // Closed by a press off it, and by Escape.
        std::string closed[2];
        for (bool drawn : { false, true })
        {
            Told first, second;
            Showing s (drawn);
            Told unused;
            const auto m = mixed (unused);
            uikf::showAt (m, area, first.answer());
            Hand hand (drawn);
            const std::string open = litOnly (drawn);
            hand.click (off);
            const std::string afterPress = litOnly (drawn);
            waitForAnswer (first, 1);
            uikf::showAt (m, area, second.answer());
            hand.key (kf::ui::Key::escape);
            const std::string afterEscape = litOnly (drawn);
            waitForAnswer (second, 1);
            closed[drawn ? 1 : 0] = open + " " + afterPress + " " + afterEscape + " | " + first.all() + " | " + second.all();
        }
        CHECK_EQ (closed[1], closed[0]);
        CHECK_EQ (closed[0], std::string ("[-1] none none | answer 0 | answer 0"));
        std::printf ("  %s\n", closed[0].c_str());

        // Pressed on what opens it (the menu opens while the press is held), let go at once (it
        // stays), pressed off it (gone); pressed again, dragged to an item and let go there.
        // What opens it is a JUCE part (JUCE's windows tell Kalibre's menu as they tell JUCE's),
        // and a view in a window of Kalibre's own (Kalibre's own windows tell it; JUCE's menu
        // learns of the pointer there only by looking where it is, which a test can't set).
        const std::string rule = "[-1] [6] | answer 0, answer 4, action 4";
        auto dragged = [&] (bool drawn, bool fromJuce, bool& pointable) -> std::string
        {
            std::optional<AsInFront> inFront;
            if (drawn) inFront.emplace (area);
            auto pointTo = [&] (Point<int> p) { if (inFront) inFront->pointer = p; };
            Showing s (drawn);
            Told told;
            const auto m = mixed (told);
            std::string steps;
            Hand hand (drawn);
            struct Opener : Component
            {
                std::function<void()> opened;
                void mouseDown (const MouseEvent&) override { if (opened) opened(); }
            };
            struct OwnOpener : kf::ui::View
            {
                std::function<void()> opened;
                void mouseDown (const kf::ui::Mouse&) override { if (opened) opened(); }
            };
            Opener opener;
            OwnOpener ownOpener;
            kf::ui::View ownContent;
            ownContent.add (ownOpener);
            kf::ui::Window ownWindow (ownContent);   // no screen: its places are the screen's
            ownWindow.setSize (20000, 20000);
            ownOpener.setBounds (kf::draw::Rect { (float) area.getX(), (float) area.getY(), (float) area.getWidth(), (float) area.getHeight() });
            ownOpener.opened = [&] { uikf::show (m, &ownOpener, told.answer()); };
            if (fromJuce)
            {
                opener.setBounds (area);
                opener.addToDesktop (ComponentPeer::windowIsTemporary);
                opener.setVisible (true);
                settle (60);
                opener.opened = [&] { uikf::show (m, &opener, told.answer()); };
                pointable = opener.getPeer() != nullptr && opener.getPeer()->contains ({ 5, 5 }, true);
            }
            const auto t = [] { return kf::time::msCounterHiRes() / 1000.0; };
            const kf::ui::Modifiers left (kf::ui::Modifiers::leftButton);
            auto press = [&] (Hand::Kind kind, Point<int> p)
            {
                if (fromJuce) { hand.grabbed = &opener; hand.at (kind, p); return; }
                ModifierKeys::currentModifiers = kind == Hand::Kind::up ? ModifierKeys() : ModifierKeys (ModifierKeys::leftButtonModifier);
                const kf::draw::Point at { (float) p.x, (float) p.y };
                if (kind == Hand::Kind::down) ownWindow.mouseDown (at, left, t());
                else if (kind == Hand::Kind::drag) ownWindow.mouseDrag (at, left, t());
                else ownWindow.mouseUp (at, left, t());
                ModifierKeys::currentModifiers = kind == Hand::Kind::up ? ModifierKeys() : ModifierKeys::currentModifiers;
            };
            pointTo (area.getCentre());
            press (Hand::Kind::down, area.getCentre());
            press (Hand::Kind::up, area.getCentre());
            steps += litOnly (drawn) + " ";
            hand.grabbed = nullptr;
            pointTo (off);
            hand.click (off);
            waitForAnswer (told, 1);
            pointTo (area.getCentre());
            press (Hand::Kind::down, area.getCentre());
            pointTo (itemAt (drawn, 0, 4));
            press (Hand::Kind::drag, itemAt (drawn, 0, 4));
            pointTo (itemAt (drawn, 0, 6));
            press (Hand::Kind::drag, itemAt (drawn, 0, 6));
            steps += litOnly (drawn) + " ";
            kf::Thread::sleep (260);   // a let go counts 250 ms after the menu opened, as JUCE's
            pointTo (itemAt (drawn, 0, 6, 1));
            press (Hand::Kind::drag, itemAt (drawn, 0, 6, 1));
            press (Hand::Kind::up, itemAt (drawn, 0, 6, 1));
            waitForAnswer (told, 3);
            if (fromJuce) opener.removeFromDesktop();
            return steps + "| " + told.all();
        };
        // Held against JUCE's rule (corrected after Build 884, brand new): a drag on what opened
        // JUCE's menu, while it's modal, is told to no one (Component::internalMouseDrag drops it,
        // global listeners too), so JUCE's menu learns of it only by looking where the real
        // pointer is, which isn't where these events are. JUCE's own is run to know whether a
        // JUCE opener can be pressed here (and the tests are in front), and printed.
        bool pointable = false;
        const auto juce = dragged (false, true, pointable);
        pointable = pointable && Process::isForegroundProcess();
        const auto wanted = rule;
        std::printf ("  (held against JUCE's rule; JUCE's own gave %s)\n", juce.c_str());
        bool unused = false;
        CHECK_EQ (dragged (true, false, unused), wanted);
        if (pointable) CHECK_EQ (dragged (true, true, unused), wanted);
        std::printf ("  %s\n", wanted.c_str());
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

//==============================================================================
TEST ("stage 6 (0199, layer 5): Kalibre's drawn menu is drawn as JUCE's with Kalibre's look: its background and edge, the lit item, a tick, greyed words fainter, the heading, a separator, a submenu's arrow, each item within a few pixels of JUCE's")
{
    kal::theme::JuceLook look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    if (! drawnAvailable()) { LookAndFeel::setDefaultLookAndFeel (nullptr); return; }
    {
        const auto half = awayFromPointer();
        const Rectangle<int> area (half.getCentreX() - 60, half.getCentreY() - 150, 120, 24);
        Image pictures[2];
        std::vector<Rectangle<int>> items;
        for (bool drawn : { false, true })
        {
            Told told;
            Showing s (drawn);
            const auto m = mixed (told);
            kf::ui::MenuShape shape;
            shape.chosen = 1;   // lit at first
            uikf::showList (m, area, shape);
            if (drawn)
            {
                const auto f = toInt (DrawnMenu::frameOf (0));
                Image img (Image::ARGB, f.getWidth(), f.getHeight(), true);
                {
                    Graphics g (img);
                    kal::JuceCanvas c (g);
                    if (auto* w = DrawnMenu::windowOf (0)) w->paint (c, { 0, 0, (float) f.getWidth(), (float) f.getHeight() });
                }
                pictures[1] = img;
            }
            else if (auto all = juceWindows(); ! all.empty())
            {
                pictures[0] = all[0]->createComponentSnapshot (all[0]->getLocalBounds(), true, 1.0f);
                for (int k = 0; k < all[0]->getNumChildComponents(); ++k) items.push_back (all[0]->getChildComponent (k)->getBounds());
            }
        }
        CHECK (pictures[0].isValid() && pictures[1].isValid());
        if (pictures[0].isValid() && pictures[1].isValid())
        {
            CHECK_EQ (pictures[1].getWidth(), pictures[0].getWidth());
            CHECK_EQ (pictures[1].getHeight(), pictures[0].getHeight());
            // Each item's pixels: how many differ by more than a little (smoothing aside).
            auto differ = [&] (Rectangle<int> r)
            {
                int n = 0;
                r = r.getIntersection (pictures[0].getBounds()).getIntersection (pictures[1].getBounds());
                for (int y = r.getY(); y < r.getBottom(); ++y)
                    for (int x = r.getX(); x < r.getRight(); ++x)
                    {
                        const auto a = pictures[0].getPixelAt (x, y), b = pictures[1].getPixelAt (x, y);
                        if (std::abs (a.getRed() - b.getRed()) + std::abs (a.getGreen() - b.getGreen()) + std::abs (a.getBlue() - b.getBlue()) > 60) ++n;
                    }
                return n;
            };
            std::string counts;
            for (size_t k = 0; k < items.size(); ++k)
            {
                const int n = differ (items[k]);
                counts += std::to_string (n) + " ";
                // Item 1 has its keys' words, which JUCE squeezes to 95% wide and Kalibre's canvas can't:
                // those words may sit a pixel or two apart; the rest are drawn alike.
                CHECK (n <= (k == 1 ? 120 : 12));
            }
            // The edge, and the background between.
            CHECK (differ ({ 0, 0, pictures[0].getWidth(), 2 }) <= 2);
            std::printf ("  pixels apart, item by item: %s\n", counts.c_str());
        }
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

//==============================================================================
TEST ("stage 6 (0199, layer 5): with the pointer over Kalibre's drawn menu and Kalibre in front (as on a person's screen), it keeps JUCE's rules: into a submenu and a click there chooses its item; let go off it after a press on it, it closes; Kalibre no longer in front, it closes")
{
    kal::theme::JuceLook look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    if (! drawnAvailable()) { LookAndFeel::setDefaultLookAndFeel (nullptr); return; }
    {
        const auto half = awayFromPointer();
        const Rectangle<int> area (half.getCentreX() - 60, half.getCentreY() - 150, 120, 24);
        // The pointer where the events put it, and Kalibre in front: the test's answers.
        Showing s (true);
        uikf::showAt (numbered (1), area);   // the system made ready
        uikf::dismissMenus();
        settle (50);
        const auto before = DrawnMenu::system();
        Point<int> pointer;
        bool front = true;
        DrawnMenu::system().pointer = [&] { return kf::draw::Point { (float) pointer.x, (float) pointer.y }; };
        DrawnMenu::system().inFront = [&] { return front; };
        Hand hand (true);
        auto moveTo = [&] (Point<int> p) { pointer = p; hand.move (p); };
        auto clickAt = [&] (Point<int> p) { pointer = p; hand.click (p); };
        {
            Told told;
            const auto m = mixed (told);
            uikf::showAt (m, area, told.answer());
            moveTo (itemAt (true, 0, 5));
            kf::Thread::sleep (150);
            moveTo (itemAt (true, 0, 5, 1));
            CHECK_EQ (DrawnMenu::levels(), 2);
            moveTo (itemAt (true, 1, 0));
            moveTo (itemAt (true, 1, 2));
            settle (60);   // its looks round, 20 a second: still open with the pointer over it
            CHECK_EQ (DrawnMenu::levels(), 2);
            CHECK_EQ (DrawnMenu::litOf (1), 2);
            kf::Thread::sleep (260);
            clickAt (itemAt (true, 1, 2));
            waitForAnswer (told, 2);
            CHECK_EQ (told.all(), std::string ("answer 13, action 13"));
        }
        {
            // Pressed on it, let go off it (once the pointer's been over): closed, answering 0.
            Told told;
            uikf::showAt (numbered (4), area, told.answer());
            moveTo (itemAt (true, 0, 1));
            kf::Thread::sleep (260);
            pointer = itemAt (true, 0, 1);
            hand.at (Hand::Kind::down, pointer);
            pointer = { half.getCentreX(), half.getBottom() - 10 };
            hand.at (Hand::Kind::up, pointer);
            settle (30);
            CHECK_EQ (told.all(), std::string ("answer 0"));
        }
        {
            // Kalibre no longer in front (another app clicked): closed at its next look.
            Told told;
            uikf::showAt (numbered (4), area, told.answer());
            pointer = { half.getCentreX(), half.getBottom() - 10 };
            settle (120);
            CHECK (DrawnMenu::isOpen());
            front = false;
            for (int i = 0; i < 30 && told.said.empty(); ++i) settle (20);
            CHECK_EQ (told.all(), std::string ("answer 0"));
        }
        DrawnMenu::setSystem (before);
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

//==============================================================================
// Kalibre's own menu bar, for Windows and Linux (0199 layer 7, piece 6): JUCE's
// MenuBarComponent ported. Both shown at the same place on the screen with the
// same names and menus; JUCE's told of the pointer as its global listener tells
// it (its own calls), Kalibre's through its window, as the system tells it.
namespace
{
const std::vector<kf::String> barNames { "File", "Edit", "Track", "Help" };
kf::ui::Menu barMenu (int index)   // a menu of its own length, to tell which is open
{
    kf::ui::Menu m;
    for (int k = 0; k < index + 2; ++k) m.addItem (k + 1, "Item " + std::to_string (index) + "." + std::to_string (k));
    return m;
}
struct JuceBarModel : MenuBarModel
{
    StringArray getMenuBarNames() override { StringArray a; for (auto& n : barNames) a.add (juce::String::fromUTF8 (n.toStdString().c_str())); return a; }
    PopupMenu getMenuForIndex (int index, const juce::String&) override { return uikf::toJuce (barMenu (index)); }
    void menuItemSelected (int, int) override {}
};
struct ScreenAt : kf::ui::WindowSystem
{
    kf::draw::Point origin;
    void redraw (kf::draw::Rect) override {}
    kf::draw::Point screenOrigin() const override { return origin; }
};
} // namespace

TEST ("stage 6 (0199, layer 7): Kalibre's own menu bar (Windows and Linux) is JUCE's MenuBarComponent: each name's place, drawn alike with Kalibre's look, a name's menu opened under it at least as wide, Left and Right going round, the pointer over another name opening that one, a press on the bar where there's no name closing it")
{
    kal::theme::JuceLook look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    auto* lookBefore = kf::ui::look();
    kf::ui::setLook (&look);
    if (drawnAvailable())
    {
        const auto half = awayFromPointer();
        const Point<int> origin (half.getX() + 40, half.getY() + 120);
        const int width = 600, height = 24;
        std::string said[2];
        Image pictures[2];
        bool juceTakesPointer = true;
        std::pair<std::string, std::string> juceMenuAt;   // JUCE's first menu and third, where they opened
        for (bool drawn : { false, true })
        {
            Showing s (drawn);
            std::string steps;
            JuceBarModel juceModel;
            MenuBarComponent juceBar (&juceModel);
            ScreenAt screen;
            screen.origin = { (float) origin.x, (float) origin.y };
            kf::ui::MenuBar bar ({ [] { return barNames; }, [] (int i) { return barMenu (i); }, {} });
            kf::ui::Window window (bar);
            window.setSystem (&screen);
            window.setSize ((float) width, (float) height);
            if (! drawn)
            {
                juceBar.setBounds (origin.x, origin.y, width, height);
                juceBar.addToDesktop (ComponentPeer::windowIsTemporary);
                juceBar.setVisible (true);
                // JUCE's menu goes once no window of the program has the keys
                // (MenuWindow::doesAnyJuceCompHaveFocus); in the app the main window has them.
                juceBar.setWantsKeyboardFocus (true);
                juceBar.grabKeyboardFocus();
            }
            settle (60);

            // Each name's place.
            for (int i = 0; i < (int) barNames.size(); ++i)
            {
                const auto r = drawn ? Rectangle<int> (bar.itemBounds (i).x, bar.itemBounds (i).y, bar.itemBounds (i).w, bar.itemBounds (i).h)
                                     : juceBar.getChildComponent (i)->getBounds();
                steps += place (r) + " ";
            }
            // What's open: its menu's window, from the bar's place, and how many items it has.
            // JUCE's is read at once, before its timer looks: it closes whenever the test program
            // isn't the one in front (MenuWindow::doesAnyJuceCompHaveFocus), as the layout test reads it.
            auto open = [&]
            {
                if (drawn)
                {
                    if (DrawnMenu::levels() == 0) return std::string ("none");
                    return place (toInt (DrawnMenu::frameOf (0)) - origin) + " of " + std::to_string (DrawnMenu::itemsOf (0).size());
                }
                const auto all = juceWindows();
                if (all.empty()) return std::string ("none");
                return place (all[0]->getScreenBounds() - origin) + " of " + std::to_string (all[0]->getNumChildComponents());
            };
            auto key = [&] (bool right)
            {
                if (drawn) bar.keyPressed (kf::ui::Key (right ? kf::ui::Key::right : kf::ui::Key::left));
                else juceBar.keyPressed (KeyPress (right ? KeyPress::rightKey : KeyPress::leftKey));
            };
            auto pointer = [&] (Hand::Kind kind, Point<int> local)
            {
                const auto mods = kind == Hand::Kind::down ? ModifierKeys (ModifierKeys::leftButtonModifier) : ModifierKeys();
                ModifierKeys::currentModifiers = mods;
                if (drawn)
                {
                    const double t = kf::time::msCounterHiRes() / 1000.0;
                    const kf::draw::Point p { (float) local.x, (float) local.y };
                    if (kind == Hand::Kind::move) window.mouseMove (p, uikf::toKf (mods), t);
                    else if (kind == Hand::Kind::down) window.mouseDown (p, uikf::toKf (mods), t);
                    else window.mouseUp (p, uikf::toKf (mods), t);
                    return;
                }
                const auto& source = Desktop::getInstance().getMainMouseSource();
                const MouseEvent e (source, local.toFloat(), mods, MouseInputSource::defaultPressure, 0, 0, 0, 0, &juceBar, &juceBar,
                                    Time::getCurrentTime(), local.toFloat(), Time::getCurrentTime(), 1, false);
                if (kind == Hand::Kind::move) juceBar.mouseMove (e);
                else if (kind == Hand::Kind::down) juceBar.mouseDown (e);
                else juceBar.mouseUp (e);
            };
            auto centreOf = [&] (int i)
            {
                const auto r = drawn ? Rectangle<int> (bar.itemBounds (i).x, 0, bar.itemBounds (i).w, height) : juceBar.getChildComponent (i)->getBounds();
                return r.getCentre();
            };

            steps += "| " + open();
            if (drawn) bar.showMenu (1); else juceBar.showMenu (1);
            steps += " | " + open();
            // The bar, its second name open.
            if (drawn)
            {
                Image img (Image::ARGB, width, height, true);
                {
                    Graphics g (img);
                    kal::JuceCanvas c (g);
                    window.paint (c, { 0, 0, (float) width, (float) height });
                }
                pictures[1] = img;
            }
            else pictures[0] = juceBar.createComponentSnapshot (juceBar.getLocalBounds(), true, 1.0f);
            key (true);
            const auto third = open();
            steps += " | right " + third;
            std::string first;
            for (int k = 0; k < 3; ++k) { key (false); const auto now = open(); if (k == 1) first = now; steps += " | left " + now; }
            if (! drawn) juceMenuAt = { first, third };
            // JUCE's bar takes the pointer only where the system says its window is the one
            // at that point (Component::reallyContains): another program's window over it, it
            // can't be asked, and those steps are left out on both sides.
            if (! drawn)
                for (auto p : { centreOf (0), centreOf (2), Point<int> (width - 10, height / 2) })
                    juceTakesPointer = juceTakesPointer && juceBar.reallyContains (p, true);
            steps += " ||";
            pointer (Hand::Kind::move, centreOf (0));
            steps += " | over 0 " + open();
            pointer (Hand::Kind::move, centreOf (2) + Point<int> (2, 0));
            steps += " | over 2 " + open();
            pointer (Hand::Kind::move, { width - 10, height / 2 });
            steps += " | past the names " + open();
            pointer (Hand::Kind::down, { width - 10, height / 2 });
            pointer (Hand::Kind::up, { width - 10, height / 2 });
            steps += " | pressed there " + open();
            said[drawn ? 1 : 0] = steps;
            if (drawn) DrawnMenu::dismissAll(); else PopupMenu::dismissAllActiveMenus();
            settle (60);
            window.setSystem (nullptr);
        }
        if (! juceTakesPointer)
        {
            // Held against JUCE's rule instead (MenuBarComponent::mouseMove opens the menu of the
            // name under the pointer while one's open; mouseUp on the bar off the names closes it),
            // with JUCE's own menus where they opened from the keys.
            std::printf ("  (another window over JUCE's bar here: its pointer's steps held against its rule)\n");
            said[0] = said[0].substr (0, said[0].find (" ||")) + " || | over 0 " + juceMenuAt.first + " | over 2 " + juceMenuAt.second
                    + " | past the names " + juceMenuAt.second + " | pressed there none";
        }
        CHECK_EQ (said[1], said[0]);
        std::printf ("  %s\n", said[0].c_str());
        CHECK (pictures[0].isValid() && pictures[1].isValid());
        if (pictures[0].isValid() && pictures[1].isValid())
        {
            int apart = 0, worst = 0;
            for (int y = 0; y < height; ++y)
                for (int x = 0; x < width; ++x)
                {
                    const auto a = pictures[0].getPixelAt (x, y), b = pictures[1].getPixelAt (x, y);
                    const int d = std::max ({ std::abs (a.getRed() - b.getRed()), std::abs (a.getGreen() - b.getGreen()), std::abs (a.getBlue() - b.getBlue()) });
                    worst = std::max (worst, d);
                    if (d > 8) ++apart;
                }
            // Words' edges may be smoothed a little differently; nothing else.
            std::printf ("  pixels apart by more than 8/255: %d (the most %d)\n", apart, worst);
            if (auto* dir = std::getenv ("KALIBRE_TEST_PICTURES"))
                for (int k = 0; k < 2; ++k)
                {
                    File f (juce::String (dir) + (k == 0 ? "/menubar-juce.png" : "/menubar-kalibre.png"));
                    f.deleteFile();
                    FileOutputStream out (f);
                    PNGImageFormat().writeImageToStream (pictures[k], out);
                }
            CHECK (apart <= 40);
        }
    }
    kf::ui::setLook (lookBefore);
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}
