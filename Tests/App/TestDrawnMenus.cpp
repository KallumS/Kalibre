// Stage 6, layer 5 (decision 0199): Windows' and Linux's menus drawn by
// Kalibre itself in a window of its own (kf::ui::DrawnMenu), held against
// JUCE's PopupMenu shown the same way through the same calls and driven by
// the same events: the menus' own windows told of the pointer as the system
// tells them, a window of Kalibre's own pressed in and given the keys.
//
// JUCE's menu looks at the real pointer (where it's over) and at whether the
// test program is the one in front; neither can be set by a test. So JUCE's
// menus were put on the half of the screen away from the pointer, and its
// answers are kept (Tests/App/References/menus/, a file per system: they rest
// on the fonts) with that scene: the screen's usable area, the half used, the
// pointer and whether the tests were in front (0199 layer 7, piece 8, step c).
// Kalibre's drawn menu is asked the same questions by the test, answered from
// the kept scene, and shown in windows with no screen of their own (the
// screen's places theirs), so it answers as JUCE's did whatever the screen
// here. While JUCE is still fetched it's asked again: on the Mac, on the scene
// kept, its answers must be the ones kept. What only shows with the pointer
// over a menu and the program in front is held against JUCE's rules on
// Kalibre's alone, its questions answered by the test.
#include "Check.h"
#include "Threads.h"
#include "Clock.h"
#include "Messages.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "Uikf.h"
#include "TheLook.h"
#include "KeptUi.h"
#include "References.h"
#include "DrawnMenu.h"
#include "MenuBar.h"
#include "Screens.h"
#include "Image.h"
#include "Window.h"
#if KALIBRE_TESTS_ASK_JUCE
 #include "UiJuce.h"
 #include "JuceMenus.h"
 #include <juce_gui_basics/juce_gui_basics.h>
#endif

#include <cstdlib>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

namespace uikf = kal::uikf;
namespace refs = kal::testing::references;
using kf::ui::DrawnMenu;
using Rect = kf::draw::IntRect;
using Pt = kf::draw::IntPoint;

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

#if KALIBRE_TESTS_ASK_JUCE
void heldButtons (bool held) { juce::ModifierKeys::currentModifiers = juce::ModifierKeys (held ? juce::ModifierKeys::leftButtonModifier : 0); }
#else
void heldButtons (bool) {}
#endif

// The menus the bridge shows, one kind or the other: JUCE's PopupMenu (while JUCE is
// here), or Kalibre's drawn one (on the Mac only when asked, KALIBRE_DRAWN_MENUS=on);
// shown on the screen, not held as the test program holds them.
struct Showing
{
    explicit Showing (bool drawnOne)
        :
         #if KALIBRE_TESTS_ASK_JUCE
          juceOnes (! drawnOne),
         #endif
          drawnOnes ("KALIBRE_DRAWN_MENUS", drawnOne ? "on" : nullptr)
    {
        uikf::holdMenusForTests (false);
    }
    ~Showing()
    {
        uikf::dismissMenus();
        heldButtons (false);
        settle (120);
        uikf::holdMenusForTests (true);
    }
   #if KALIBRE_TESTS_ASK_JUCE
    kal::testing::JuceMenus juceOnes;   // JUCE's PopupMenu, as KALIBRE_JUCE_MENUS=on gave (0199 layer 7)
   #endif
    Switch drawnOnes;
};

bool drawnAvailable()
{
    Showing s (true);
    return uikf::drawnMenus();
}

kf::ui::Menu numbered (int n, int from = 1)
{
    kf::ui::Menu m;
    for (int i = 0; i < n; ++i) m.addItem (from + i, kf::String ("Item " + std::to_string (from + i)));
    return m;
}

// The drawn menu's system made ready (the bridge does it as the first menu shows).
void systemReady()
{
    static bool ready = false;
    if (ready) return;
    ready = true;
    Showing s (true);
    uikf::showAt (numbered (1), Rect { 40, 40, 10, 10 });
    uikf::dismissMenus();
    settle (40);
}

std::string place (Rect r)
{
    return std::to_string (r.getX()) + "," + std::to_string (r.getY()) + " " + std::to_string (r.getWidth()) + "x" + std::to_string (r.getHeight());
}
std::string numbers (Rect r) { return std::to_string (r.x) + " " + std::to_string (r.y) + " " + std::to_string (r.w) + " " + std::to_string (r.h); }
Rect toInt (kf::draw::Rect r) { return r.toNearestInt(); }

// Where JUCE's menus were shown: the main screen's usable part the menus go on (as the
// drawn menu's system gives it there), the half of it away from the pointer, the pointer,
// and whether the tests were in front.
struct Scene
{
    Rect area, half;
    Pt pointer;
    bool front = true;
    bool sameScreen (const Scene& o) const { return area == o.area && half == o.half && front == o.front; }
    std::string line() const
    {
        return "scene: area " + numbers (area) + " half " + numbers (half) + " pointer " + std::to_string (pointer.x) + " "
             + std::to_string (pointer.y) + " front " + (front ? "1" : "0");
    }
    static std::optional<Scene> from (const std::string& l)
    {
        std::istringstream in (l);
        std::string w[5];
        Scene s;
        int f = 0;
        if (! (in >> w[0] >> w[1] >> s.area.x >> s.area.y >> s.area.w >> s.area.h >> w[2] >> s.half.x >> s.half.y >> s.half.w >> s.half.h
               >> w[3] >> s.pointer.x >> s.pointer.y >> w[4] >> f)
            || w[0] != "scene:")
            return std::nullopt;
        s.front = f != 0;
        return s;
    }
};

// The scene here, now: the half of the main screen the pointer isn't on (JUCE's menu
// asks where the real pointer is, so its menus are kept away from it).
Scene liveScene()
{
    systemReady();
    Scene s;
    const auto main = kf::ui::mainScreen();
    const Rect all = main ? main->userArea.toNearestInt() : Rect { 0, 0, 1440, 900 };
    s.pointer = kf::ui::pointerNow().roundToInt();
    s.half = s.pointer.x < all.getCentreX() ? all.withLeft (all.getCentreX()) : all.withRight (all.getCentreX());
    const auto& sys = DrawnMenu::system();
    s.area = sys.screenArea ? toInt (sys.screenArea (s.half.getCentre().toFloat())) : Rect { 0, 0, 1920, 1080 };
    s.front = kf::ui::inFront();
    return s;
}
bool rightHalf (const Scene& s) { return s.half.getX() > s.area.getX(); }

// JUCE's answers for this system and the scene they were given on, kept whole
// (Tests/App/References/<name>-<system>.txt): written when recording; otherwise, while
// JUCE is here and the screen is the one kept, on the Mac they must be JUCE's live ones.
// Where none are kept for this system, JUCE's live ones on the scene here.
struct Kept
{
    Scene scene;
    std::vector<std::string> lines;
    bool any = false;
};
Kept keptFor (const kf::String& name, const std::optional<Scene>& live, const std::vector<std::string>& juceLive)
{
    const auto f = refs::file (refs::perSystem (name));
    if (refs::recording() && live)
    {
        std::vector<std::string> all { live->line() };
        all.insert (all.end(), juceLive.begin(), juceLive.end());
        f.getParentDirectory().createDirectory();
        CHECK (f.replaceWithText (refs::joined (all), false, false, nullptr));
        std::printf ("  recorded %s\n", f.getFullPathName().toRawUTF8());
    }
    Kept k;
    if (! f.existsAsFile())
    {
        if (live)
        {
            std::printf ("  no answers of JUCE's kept for this system (%s): JUCE's live ones\n", refs::perSystem (name).toRawUTF8());
            k.scene = *live;
            k.lines = juceLive;
            k.any = true;
        }
        CHECK (k.any);
        return k;
    }
    auto lines = kf::fromLines (f.loadFileAsString());
    if (! lines.empty() && lines.back().isEmpty()) lines.pop_back();
    const auto scene = lines.empty() ? std::nullopt : Scene::from (lines.front().toStdString());
    CHECK (scene.has_value());
    if (! scene) return k;
    k.scene = *scene;
    for (size_t i = 1; i < lines.size(); ++i) k.lines.push_back (lines[i].toStdString());
    k.any = true;
    if (live && ! refs::recording())
    {
        if (k.scene.sameScreen (*live))
        {
           #if KF_MAC
            CHECK (k.lines == juceLive);
           #endif
            if (k.lines != juceLive)
                for (size_t i = 0; i < std::max (k.lines.size(), juceLive.size()); ++i)
                    if (i >= k.lines.size() || i >= juceLive.size() || k.lines[i] != juceLive[i])
                        std::printf ("    JUCE's kept %zu: \"%s\"\n      live: \"%s\"\n", i, i < k.lines.size() ? k.lines[i].c_str() : "(none)",
                                     i < juceLive.size() ? juceLive[i].c_str() : "(none)");
        }
        else
            std::printf ("  this screen isn't the one JUCE's answers were kept on (%s here): Kalibre's held to them on that one\n",
                         live->line().c_str());
    }
    return k;
}

// How many of Kalibre's lines differ from JUCE's, each shown.
int apart (const std::vector<std::string>& juce, const std::vector<std::string>& ours)
{
    int n = 0;
    for (size_t i = 0; i < std::max (juce.size(), ours.size()); ++i)
    {
        const auto a = i < juce.size() ? juce[i] : std::string ("(none)");
        const auto b = i < ours.size() ? ours[i] : std::string ("(none)");
        if (a != b) { ++n; std::printf ("    %zu: JUCE \"%s\"\n       Kalibre's \"%s\"\n", i, a.c_str(), b.c_str()); }
    }
    return n;
}

// A window of Kalibre's own at a place on the screen, with nothing to show it on.
struct ScreenAt : kf::ui::WindowSystem
{
    kf::draw::Point origin;
    void redraw (kf::draw::Rect) override {}
    kf::draw::Point screenOrigin() const override { return origin; }
};

// A menu's window on a scene: where its frame is, nothing shown.
struct Placed : DrawnMenu::System::Holder
{
    Placed (kf::ui::View& v, kf::draw::Rect r) : own (v) { own.setSystem (&screen); setFrame (r); }
    ~Placed() override { own.setSystem (nullptr); }
    kf::ui::Window& window() override { return own; }
    void setFrame (kf::draw::Rect r) override { screen.origin = r.getPosition(); own.setSize (r.w, r.h); }
    void show() override {}
    void hide() override {}
    ScreenAt screen;
    kf::ui::Window own;
};

// Kalibre's drawn menu on a scene: in windows at their places on no screen, the screen's usable area, the pointer and whether Kalibre's in front the
// scene's (a test may answer them itself after); put back as it was after.
struct OnScene
{
    explicit OnScene (const Scene& s)
    {
        systemReady();
        before = DrawnMenu::system();
        auto v = before;
        v.makeWindow = [] (kf::ui::View& view, kf::draw::Rect r) -> std::unique_ptr<DrawnMenu::System::Holder> { return std::make_unique<Placed> (view, r); };
        v.screenArea = [a = s.area] (kf::draw::Point) { return a.toFloat(); };
        v.pointer = [p = s.pointer] { return p.toFloat(); };
        v.inFront = [f = s.front] { return f; };
        v.watchOthers = nullptr;
        DrawnMenu::setSystem (v);
    }
    ~OnScene() { DrawnMenu::setSystem (before); }
    DrawnMenu::System before;
};

#if KALIBRE_TESTS_ASK_JUCE
// JUCE's menu windows open now, the menu's first, then each submenu's.
std::vector<juce::Component*> juceWindows()
{
    std::vector<juce::Component*> out;
    auto* mm = juce::ModalComponentManager::getInstance();
    for (int i = mm->getNumModalComponents(); --i >= 0;)
        if (auto* c = mm->getModalComponent (i); c != nullptr && c->getName() == "menu" && c->isVisible()) out.push_back (c);
    return out;
}
Rect own (juce::Rectangle<int> r) { return { r.getX(), r.getY(), r.getWidth(), r.getHeight() }; }

// An item of JUCE's drawn lit: the highlight's colour just inside its edge.
bool juceLit (juce::Component& item)
{
    if (item.getWidth() < 4 || item.getHeight() < 4) return false;
    const auto snap = item.createComponentSnapshot (item.getLocalBounds(), true, 1.0f);
    const auto c = snap.getPixelAt (2, 2);
    const auto want = kal::theme::rule;
    return c.getAlpha() > 250 && std::abs (c.getRed() - want.getRed()) < 3 && std::abs (c.getGreen() - want.getGreen()) < 3
        && std::abs (c.getBlue() - want.getBlue()) < 3;
}
int juceLitIn (juce::Component& w)
{
    int l = -1;
    for (int k = 0; k < w.getNumChildComponents(); ++k)
        if (juceLit (*w.getChildComponent (k))) l = k;
    return l;
}
#endif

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
   #if KALIBRE_TESTS_ASK_JUCE
    else
    {
        for (auto* w : juceWindows())
        {
            std::string items;
            for (int k = 0; k < w->getNumChildComponents(); ++k) items += " " + place (own (w->getChildComponent (k)->getBounds()));
            s += "[" + place (own (w->getScreenBounds())) + " lit " + std::to_string (juceLitIn (*w)) + ":" + items + "]";
        }
    }
   #endif
    return s.empty() ? "none" : s;
}

// Just the windows and what's lit (the steps of a test, where the places were checked once).
std::string lit (bool drawn)
{
    std::string s;
    if (drawn)
        for (int i = 0; i < DrawnMenu::levels(); ++i) s += "[" + place (toInt (DrawnMenu::frameOf (i))) + " " + std::to_string (DrawnMenu::litOf (i)) + "]";
   #if KALIBRE_TESTS_ASK_JUCE
    else
        for (auto* w : juceWindows()) s += "[" + place (own (w->getScreenBounds())) + " " + std::to_string (juceLitIn (*w)) + "]";
   #endif
    return s.empty() ? "none" : s;
}

// Just what's lit in each window open (the steps of a test where the places were checked once).
std::string litOnly (bool drawn)
{
    std::string s;
    if (drawn)
        for (int i = 0; i < DrawnMenu::levels(); ++i) s += "[" + std::to_string (DrawnMenu::litOf (i)) + "]";
   #if KALIBRE_TESTS_ASK_JUCE
    else
        for (auto* w : juceWindows()) s += "[" + std::to_string (juceLitIn (*w)) + "]";
   #endif
    return s.empty() ? "none" : s;
}

// A window open now: its place on the screen, and each item's in it.
Rect frameOf (bool drawn, int level)
{
    if (drawn) return level < DrawnMenu::levels() ? toInt (DrawnMenu::frameOf (level)) : Rect {};
   #if KALIBRE_TESTS_ASK_JUCE
    const auto all = juceWindows();
    if (level < (int) all.size()) return own (all[(size_t) level]->getScreenBounds());
   #endif
    return {};
}
Rect itemOf (bool drawn, int level, int index)
{
    if (drawn)
    {
        if (level >= DrawnMenu::levels()) return {};
        const auto all = DrawnMenu::itemsOf (level);
        return index < (int) all.size() ? toInt (all[(size_t) index]) : Rect {};
    }
   #if KALIBRE_TESTS_ASK_JUCE
    const auto all = juceWindows();
    if (level < (int) all.size() && index < all[(size_t) level]->getNumChildComponents())
        return own (all[(size_t) level]->getChildComponent (index)->getBounds());
   #endif
    return {};
}
int levelsOf (bool drawn)
{
    if (drawn) return DrawnMenu::levels();
   #if KALIBRE_TESTS_ASK_JUCE
    return (int) juceWindows().size();
   #else
    return 0;
   #endif
}

// An item's middle on the screen, in the window it's in.
Pt itemAt (bool drawn, int level, int index, int dx = 0, int dy = 0)
{
    return frameOf (drawn, level).getPosition() + itemOf (drawn, level, index).getCentre() + Pt { dx, dy };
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

    static double now() { return kf::time::msCounterHiRes() / 1000.0; }

    void at (Kind kind, Pt p)
    {
        const bool held = kind == Kind::down || kind == Kind::drag;
        heldButtons (held);   // as JUCE's peers set them before telling of an event
        const kf::ui::Modifiers m (held ? kf::ui::Modifiers::leftButton : 0);
       #if KALIBRE_TESTS_ASK_JUCE
        const juce::ModifierKeys mods (held ? juce::ModifierKeys::leftButtonModifier : 0);
        if (grabbed != nullptr)   // a press that began on a JUCE window stays with it until let go
        {
            if (auto* peer = grabbed->getPeer())
                peer->handleMouseEvent (juce::MouseInputSource::InputSourceType::mouse, peer->globalToLocal (juce::Point<float> ((float) p.x, (float) p.y)), mods,
                                        juce::MouseInputSource::defaultPressure, juce::MouseInputSource::defaultOrientation, kf::time::nowMs());
            if (kind == Kind::up) grabbed = nullptr;
            return;
        }
       #endif
        kf::ui::Window* w = nullptr;
        kf::draw::Point local { (float) p.x, (float) p.y };
        if (drawn)
        {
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
        }
       #if KALIBRE_TESTS_ASK_JUCE
        else
        {
            const auto all = juceWindows();
            for (auto it = all.rbegin(); it != all.rend(); ++it)
                if (own ((*it)->getScreenBounds()).contains (p))
                {
                    if (auto* peer = (*it)->getPeer())
                        peer->handleMouseEvent (juce::MouseInputSource::InputSourceType::mouse, peer->globalToLocal (juce::Point<float> ((float) p.x, (float) p.y)),
                                                mods, juce::MouseInputSource::defaultPressure, juce::MouseInputSource::defaultOrientation, kf::time::nowMs());
                    return;
                }
            // Off the menus: a window of Kalibre's own (the press goes to what's modal there).
            if (kind == Kind::down) elsewhere.mouseDown (local, m, now());
            else if (kind == Kind::up) elsewhere.mouseUp (local, {}, now());
            else elsewhere.mouseMove (local, m, now());
            return;
        }
       #endif
        if (w == nullptr) w = &elsewhere;
        if (kind == Kind::move) w->mouseMove (local, m, now());
        else if (kind == Kind::down) w->mouseDown (local, m, now());
        else if (kind == Kind::drag) w->mouseDrag (local, m, now());
        else w->mouseUp (local, m, now());
    }
    void move (Pt p) { at (Kind::move, p); }
    void click (Pt p) { at (Kind::down, p); at (Kind::up, p); }

    void wheel (Pt p, float deltaY)
    {
        if (drawn)
        {
            for (int i = DrawnMenu::levels(); --i >= 0;)
            {
                const auto f = toInt (DrawnMenu::frameOf (i));
                if (f.contains (p))
                {
                    auto* w = DrawnMenu::windowOf (i);
                    const auto o = w->getSystem() != nullptr ? w->getSystem()->screenOrigin() : kf::draw::Point {};
                    w->wheel ({ (float) p.x - o.x, (float) p.y - o.y }, kf::ui::Wheel { 0.0f, deltaY, false, false, false }, {}, now());
                    return;
                }
            }
            return;
        }
       #if KALIBRE_TESTS_ASK_JUCE
        const auto all = juceWindows();
        for (auto it = all.rbegin(); it != all.rend(); ++it)
            if (own ((*it)->getScreenBounds()).contains (p))
            {
                juce::MouseWheelDetails d;
                d.deltaX = 0.0f;
                d.deltaY = deltaY;
                d.isReversed = d.isSmooth = d.isInertial = false;
                if (auto* peer = (*it)->getPeer())
                    peer->handleMouseWheel (juce::MouseInputSource::InputSourceType::mouse, peer->globalToLocal (juce::Point<float> ((float) p.x, (float) p.y)),
                                            kf::time::nowMs(), d);
                return;
            }
       #endif
    }

    void key (int code, char32_t c = 0) { elsewhere.key (kf::ui::Key (code, {}, c)); }

    bool drawn;
   #if KALIBRE_TESTS_ASK_JUCE
    juce::Component* grabbed = nullptr;
   #endif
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

// Kalibre's drawn menu told it's in front, and where the pointer is, by the test
// (as on a person's screen); put back as it was after.
struct AsInFront
{
    AsInFront()
    {
        systemReady();
        before = DrawnMenu::system();
        DrawnMenu::system().pointer = [this] { return pointer.toFloat(); };
        DrawnMenu::system().inFront = [this] { return front; };
    }
    ~AsInFront() { DrawnMenu::setSystem (before); }
    DrawnMenu::System before;
    Pt pointer;
    bool front = true;
};

void waitForAnswer (Told& t, size_t count)
{
    for (int i = 0; i < 100 && t.said.size() < count; ++i) settle (10);
    settle (30);
}

// JUCE's answers (asked live while JUCE is here) and Kalibre's on the kept scene: `run`
// gives a side's lines on a scene (drawn: Kalibre's; not: JUCE's).
int heldToJuce (const kf::String& name, const std::function<std::vector<std::string> (bool drawn, const Scene&)>& run, std::vector<std::string>* juceOut = nullptr)
{
    std::optional<Scene> live;
    std::vector<std::string> juce;
   #if KALIBRE_TESTS_ASK_JUCE
    live = liveScene();
    juce = run (false, *live);
   #endif
    const auto kept = keptFor (name, live, juce);
    if (! kept.any) return 1;
    if (juceOut != nullptr) *juceOut = kept.lines;
    OnScene on (kept.scene);
    return apart (kept.lines, run (true, kept.scene));
}
} // namespace

//==============================================================================
TEST ("stage 6 (0199, layer 5): Windows' and Linux's menus are Kalibre's own, drawn by it (JUCE's way back, KALIBRE_JUCE_MENUS=on, gone in layer 7); the Mac keeps its own (drawn ones there only with KALIBRE_DRAWN_MENUS=on), and the test program holds Kalibre's open as it does the Mac's")
{
    kal::testing::TheLook look;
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

//==============================================================================
TEST ("stage 6 (0199, layer 5): Kalibre's drawn menu is laid out as JUCE's PopupMenu: its window's size and place below or above an area, at a point, beside the screen's edges, every item's place (headings, separators, keys' words), columns, and a menu taller than the screen")
{
    kal::testing::TheLook look;
    if (! drawnAvailable()) { std::printf ("  (no window of Kalibre's own here: skipped)\n"); return; }
    std::vector<std::string> juce;
    const int apart = heldToJuce ("menus/layout", [] (bool drawn, const Scene& scene)
    {
        std::vector<std::string> lines;
        const auto& half = scene.half;
        const bool right = rightHalf (scene);
        Told told;
        const auto m = mixed (told);
        const auto many = numbered (60);
        const auto tooMany = numbered (400);
        // Beside an area: in the middle; at the bottom (it goes above); at the screen's outer side; at the top.
        const int side = right ? half.getRight() - 70 : half.getX() + 4;
        const std::vector<Rect> areas {
            { half.getCentreX() - 60, half.getCentreY() - 100, 120, 24 },
            { half.getCentreX() - 60, half.getBottom() - 40, 120, 24 },
            { side, half.getCentreY(), 66, 24 },
            { half.getCentreX(), half.getY() + 2, 100, 20 },
            // At a point (an area with no size): in the middle, near the bottom, near the outer side.
            { half.getCentreX(), half.getCentreY() - 50, 0, 0 },
            { half.getCentreX(), half.getBottom() - 20, 0, 0 },
            { right ? half.getRight() - 10 : half.getX() + 10, half.getCentreY(), 0, 0 },
        };
        for (const auto* menu : { &m, &many, &tooMany })
            for (auto& area : areas)
            {
                Showing s (drawn);
                uikf::showAt (*menu, area);
                lines.push_back (seen (drawn));
            }
        // Beside a part on the screen (JUCE's target component): its screen bounds.
        const Rect target { half.getCentreX() - 50, half.getCentreY() + 120, 100, 30 };
        {
            Showing s (drawn);
           #if KALIBRE_TESTS_ASK_JUCE
            juce::Component part;
            if (! drawn)
            {
                part.setBounds (target.x, target.y, target.w, target.h);
                part.addToDesktop (juce::ComponentPeer::windowIsTemporary);
                part.setVisible (true);
                settle (50);
                uikf::show (m, &part, {});
            }
           #endif
            if (drawn) uikf::showAt (m, target);
            lines.push_back (seen (drawn));
           #if KALIBRE_TESTS_ASK_JUCE
            if (! drawn) { uikf::dismissMenus(); part.removeFromDesktop(); }
           #endif
        }
        return lines;
    }, &juce);
    CHECK_EQ (apart, 0);   // worked out first: Windows' compiler takes no #if inside a check's brackets
    CHECK (juce.size() == 22 && juce.front() != "none");
    std::printf ("  %d places held against JUCE's (one of them: %s)\n", (int) juce.size(), juce.empty() ? "" : juce.back().substr (0, 120).c_str());
}

//==============================================================================
TEST ("stage 6 (0199, layer 5): a list's menu (a combo box's) drawn by Kalibre is JUCE's: as wide as its box, one column, items its box's height, the chosen item over the box and lit, scrolled to it in a long list, kept on the screen")
{
    kal::testing::TheLook look;
    if (! drawnAvailable()) return;
    std::vector<std::string> juce;
    CHECK_EQ (heldToJuce ("menus/lists", [] (bool drawn, const Scene& scene)
    {
        std::vector<std::string> lines;
        const auto& half = scene.half;
        const auto shortList = numbered (6);
        const auto longList = numbered (90);
        struct Case { const kf::ui::Menu* menu; Rect box; int chosen; };
        const std::vector<Case> cases {
            { &shortList, { half.getCentreX() - 80, half.getCentreY(), 160, 22 }, 3 },
            { &shortList, { half.getCentreX() - 80, half.getCentreY(), 160, 22 }, 0 },
            { &shortList, { half.getCentreX() - 80, half.getBottom() - 30, 160, 22 }, 6 },
            { &shortList, { half.getCentreX() - 80, half.getY() + 4, 160, 22 }, 1 },
            { &longList, { half.getCentreX() - 80, half.getCentreY(), 200, 20 }, 70 },
            { &longList, { half.getCentreX() - 80, half.getY() + 40, 200, 20 }, 2 },
            { &longList, { half.getCentreX() - 80, half.getBottom() - 60, 90, 18 }, 88 },
        };
        for (auto& c : cases)
        {
            kf::ui::MenuShape shape;
            shape.minimumWidth = c.box.getWidth();
            shape.itemHeight = c.box.getHeight();
            shape.chosen = c.chosen;
            shape.oneColumn = true;
            Showing s (drawn);
            uikf::showList (*c.menu, c.box, shape);
            lines.push_back (seen (drawn));
        }
        return lines;
    }, &juce), 0);
    CHECK_EQ ((int) juce.size(), 7);
    if (! juce.empty()) std::printf ("  a list of 6, the third chosen: %s\n", juce[0].substr (0, 140).c_str());
}

//==============================================================================
TEST ("stage 6 (0199, layer 5): the keys in Kalibre's drawn menu are JUCE's: Up and Down past what can't be chosen and round, Right into a submenu and Left out, Return and Space choose, Escape closes; the answer, then the item's action, once it's gone")
{
    kal::testing::TheLook look;
    if (! drawnAvailable()) return;
    std::vector<std::string> juce;
    CHECK_EQ (heldToJuce ("menus/keys", [] (bool drawn, const Scene& scene)
    {
        std::vector<std::string> lines;
        const auto& half = scene.half;
        const Rect area { half.getCentreX() - 60, half.getCentreY() - 150, 120, 24 };
        using K = kf::ui::Key;
        const std::vector<std::vector<int>> runs {
            { K::down, K::down, K::down, K::down, K::right, K::down, K::down, K::up, K::left, K::down, K::enter },
            { K::down, K::down, K::down, K::right, K::down, K::enter },
            { K::up, K::up, K::up, K::down, K::down, K::space },
            { K::down, K::left, K::right, K::escape },
            { K::up, K::up, K::right, K::up, K::down, K::down, K::down, K::down, K::escape },
        };
        for (auto& run : runs)
        {
            Told told;
            std::string steps;
            {
                Showing s (drawn);
                const auto m = mixed (told);
                uikf::showAt (m, area, told.answer());
                Hand hand (drawn);
                for (int k : run)
                {
                    hand.key (k, k == K::space ? U' ' : 0);
                    steps += lit (drawn) + " ";
                }
                waitForAnswer (told, 1);
            }
            lines.push_back (steps + "| " + told.all());
        }
        return lines;
    }, &juce), 0);
    CHECK_EQ ((int) juce.size(), 5);
    for (auto& l : juce) std::printf ("  %s\n", l.substr (l.size() > 160 ? l.size() - 160 : 0).c_str());
}

//==============================================================================
TEST ("stage 6 (0199, layer 5): the pointer in Kalibre's drawn menu is JUCE's: the item under it lit (a greyed one not), a submenu opened after a moment on its item and kept while the pointer heads for it, a click choosing (not a greyed item, a heading or a separator), the wheel scrolling a long menu")
{
    kal::testing::TheLook look;
    if (! drawnAvailable()) return;
    // JUCE's, read from its code: JUCE's own isn't held against (corrected after Build 884, brand
    // new): with its submenu open the menu under it is blocked (modal), and JUCE tells it of a move
    // there only from the real pointer (Component::internalMouseMove: Desktop::sendMouseMove) and of
    // a press by asking where the real pointer is (inputAttemptWhenModal). The real pointer is kept
    // away from the menus, so its own run can't follow these events: held against its rule, its own
    // printed (JUCE's own, while it's here) and the wheel's steps kept.
    const std::string rule = "[1] [-1] [5] [5][-1] [5][-1] [6] [-1] [-1] [-1] none | answer 4, action 4";
    auto pointed = [] (bool drawn, const Scene& scene)
    {
        const auto& half = scene.half;
        const Rect area { half.getCentreX() - 60, half.getCentreY() - 150, 120, 24 };
        Told told;
        std::string steps;
        {
            Showing s (drawn);
            const auto m = mixed (told);
            uikf::showAt (m, area, told.answer());
            // Kalibre's told the pointer is where the hand's events put it, as a person's is. The
            // real one may lie under the submenu, which opens toward the screen's middle (CI's
            // Windows, Build 886: its pointer at the middle of a 1024-wide screen), and by JUCE's
            // rule the menu then ignores moves on itself (isOverChildren asks where the real pointer is).
            const auto before = DrawnMenu::system();
            Pt pointer { half.getCentreX(), half.getBottom() - 10 };
            if (drawn) DrawnMenu::system().pointer = [&] { return pointer.toFloat(); };
            Hand hand (drawn);
            auto move = [&] (Pt p) { pointer = p; hand.move (p); };
            auto click = [&] (Pt p) { pointer = p; hand.click (p); };
            auto step = [&] { steps += litOnly (drawn) + " "; };
            // Items 0 heading, 1 One, 2 greyed, 3 separator, 4 Three, 5 More (a submenu), 6 Four, 7 Nothing In It.
            move (itemAt (drawn, 0, 1)); step();
            move (itemAt (drawn, 0, 2)); step();
            move (itemAt (drawn, 0, 5)); step();
            kf::Thread::sleep (150);   // JUCE's 100 ms on the item
            const auto from = itemAt (drawn, 0, 5, 1);
            move (from); step();
            // Toward the submenu, half way to it, over the item below: kept.
            Rect sub, root;
            if (levelsOf (drawn) > 1) { sub = frameOf (drawn, 1); root = frameOf (drawn, 0); }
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
        return steps + "| " + told.all();
    };
   #if KALIBRE_TESTS_ASK_JUCE
    std::printf ("  (held against JUCE's rule; JUCE's own, driven away from the real pointer, gave %s)\n", pointed (false, liveScene()).c_str());
   #endif
    // The wheel: a list too long for the screen, scrolled down twice and up once over an item.
    std::vector<std::string> juce;
    std::string ours;
    CHECK_EQ (heldToJuce ("menus/wheel", [&] (bool drawn, const Scene& scene)
    {
        const auto& half = scene.half;
        if (drawn) ours = pointed (true, scene);
        Showing s (drawn);
        kf::ui::MenuShape shape;
        shape.minimumWidth = 150;
        shape.itemHeight = 20;
        shape.oneColumn = true;
        uikf::showList (numbered (200), Rect { half.getCentreX() - 75, half.getCentreY(), 150, 20 }, shape);
        Hand hand (drawn);
        const auto middle = frameOf (drawn, 0).getCentre();
        std::string steps = seen (drawn).substr (0, 120) + " ";
        for (float d : { -0.25f, -0.25f, 0.25f, 0.1f })
        {
            hand.wheel (middle, d);
            steps += place (itemOf (drawn, 0, 0)) + " ";
        }
        return std::vector<std::string> { steps };
    }, &juce), 0);
    CHECK_EQ (ours, rule);
    std::printf ("  %s\n", rule.c_str());
    if (! juce.empty()) std::printf ("  wheel: %s\n", juce[0].substr (juce[0].size() > 90 ? juce[0].size() - 90 : 0).c_str());
}

//==============================================================================
TEST ("stage 6 (0199, layer 5): Kalibre's drawn menu goes as JUCE's: a press off it or Escape closes it and answers 0, and a press on what opens it, dragged to an item and let go, chooses it (let go at once, it stays open)")
{
    kal::testing::TheLook look;
    if (! drawnAvailable()) return;
    // Closed by a press off it, and by Escape.
    std::vector<std::string> juce;
    CHECK_EQ (heldToJuce ("menus/closed", [] (bool drawn, const Scene& scene)
    {
        const auto& half = scene.half;
        const Rect area { half.getCentreX() - 60, half.getCentreY() - 150, 120, 24 };
        const Pt off { half.getCentreX(), half.getBottom() - 10 };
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
        return std::vector<std::string> { open + " " + afterPress + " " + afterEscape + " | " + first.all() + " | " + second.all() };
    }, &juce), 0);
    CHECK (juce == std::vector<std::string> { "[-1] none none | answer 0 | answer 0" });
    if (! juce.empty()) std::printf ("  %s\n", juce[0].c_str());

    // Pressed on what opens it (the menu opens while the press is held), let go at once (it
    // stays), pressed off it (gone); pressed again, dragged to an item and let go there.
    // What opens it is a view in a window of Kalibre's own (Kalibre's own windows tell it),
    // and while JUCE is here a JUCE part too (JUCE's windows tell Kalibre's menu as they tell
    // JUCE's; JUCE's menu learns of the pointer in Kalibre's only by looking where it is,
    // which a test can't set).
    const std::string rule = "[-1] [6] | answer 0, answer 4, action 4";
    auto dragged = [] (bool drawn, bool fromJuce, bool& pointable, const Scene& scene) -> std::string
    {
        const auto& half = scene.half;
        const Rect area { half.getCentreX() - 60, half.getCentreY() - 150, 120, 24 };
        const Pt off { half.getCentreX(), half.getBottom() - 10 };
        std::optional<AsInFront> inFront;
        if (drawn) inFront.emplace();
        auto pointTo = [&] (Pt p) { if (inFront) inFront->pointer = p; };
        Showing s (drawn);
        Told told;
        const auto m = mixed (told);
        std::string steps;
        Hand hand (drawn);
        struct OwnOpener : kf::ui::View
        {
            std::function<void()> opened;
            void mouseDown (const kf::ui::Mouse&) override { if (opened) opened(); }
        };
        OwnOpener ownOpener;
        kf::ui::View ownContent;
        ownContent.add (ownOpener);
        kf::ui::Window ownWindow (ownContent);   // no screen: its places are the screen's
        ownWindow.setSize (20000, 20000);
        ownOpener.setBounds (area.toFloat());
        ownOpener.opened = [&] { uikf::show (m, &ownOpener, told.answer()); };
       #if KALIBRE_TESTS_ASK_JUCE
        struct Opener : juce::Component
        {
            std::function<void()> opened;
            void mouseDown (const juce::MouseEvent&) override { if (opened) opened(); }
        };
        Opener opener;
        if (fromJuce)
        {
            opener.setBounds (area.x, area.y, area.w, area.h);
            opener.addToDesktop (juce::ComponentPeer::windowIsTemporary);
            opener.setVisible (true);
            settle (60);
            opener.opened = [&] { uikf::show (m, &opener, told.answer()); };
            pointable = opener.getPeer() != nullptr && opener.getPeer()->contains ({ 5, 5 }, true);
        }
       #else
        (void) fromJuce;
        (void) pointable;
       #endif
        const kf::ui::Modifiers left (kf::ui::Modifiers::leftButton);
        auto press = [&] (Hand::Kind kind, Pt p)
        {
           #if KALIBRE_TESTS_ASK_JUCE
            if (fromJuce) { hand.grabbed = &opener; hand.at (kind, p); return; }
           #endif
            heldButtons (kind != Hand::Kind::up);
            const kf::draw::Point at = p.toFloat();
            if (kind == Hand::Kind::down) ownWindow.mouseDown (at, left, Hand::now());
            else if (kind == Hand::Kind::drag) ownWindow.mouseDrag (at, left, Hand::now());
            else ownWindow.mouseUp (at, left, Hand::now());
        };
        pointTo (area.getCentre());
        press (Hand::Kind::down, area.getCentre());
        press (Hand::Kind::up, area.getCentre());
        steps += litOnly (drawn) + " ";
       #if KALIBRE_TESTS_ASK_JUCE
        hand.grabbed = nullptr;
       #endif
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
       #if KALIBRE_TESTS_ASK_JUCE
        if (fromJuce) opener.removeFromDesktop();
       #endif
        return steps + "| " + told.all();
    };
    // Held against JUCE's rule (corrected after Build 884, brand new): a drag on what opened
    // JUCE's menu, while it's modal, is told to no one (Component::internalMouseDrag drops it,
    // global listeners too), so JUCE's menu learns of it only by looking where the real
    // pointer is, which isn't where these events are. JUCE's own is run to know whether a
    // JUCE opener can be pressed here (and the tests are in front), and printed.
    bool unused = false;
   #if KALIBRE_TESTS_ASK_JUCE
    {
        const auto live = liveScene();
        bool pointable = false;
        const auto theirs = dragged (false, true, pointable, live);
        pointable = pointable && kf::ui::inFront();
        std::printf ("  (held against JUCE's rule; JUCE's own gave %s)\n", theirs.c_str());
        // From a JUCE part on the screen (Kalibre's own drawn menu, its real windows).
        if (pointable) CHECK_EQ (dragged (true, true, unused, live), rule);
    }
   #endif
    {
        Scene scene = liveScene();
        OnScene on (scene);
        CHECK_EQ (dragged (true, false, unused, scene), rule);
    }
    std::printf ("  %s\n", rule.c_str());
}

//==============================================================================
TEST ("stage 6 (0199, layer 5): Kalibre's drawn menu is drawn as JUCE's with Kalibre's look: its background and edge, the lit item, a tick, greyed words fainter, the heading, a separator, a submenu's arrow, each item within a few pixels of JUCE's")
{
    kal::testing::TheLook look;
    if (! drawnAvailable()) return;
    // Each side's picture of the menu, and (JUCE's) its items' places.
    kf::draw::Image pictures[2];
    std::vector<std::string> items;
    auto draw = [&] (bool drawn, const Scene& scene)
    {
        const auto& half = scene.half;
        const Rect area { half.getCentreX() - 60, half.getCentreY() - 150, 120, 24 };
        std::vector<std::string> lines;
        Told told;
        Showing s (drawn);
        const auto m = mixed (told);
        kf::ui::MenuShape shape;
        shape.chosen = 1;   // lit at first
        uikf::showList (m, area, shape);
        if (drawn)
        {
            const auto f = toInt (DrawnMenu::frameOf (0));
            if (auto* w = DrawnMenu::windowOf (0))
                pictures[1] = kf::draw::Image::drawn (f.w, f.h, 1.0f, [&] (kf::draw::Canvas& c) { w->paint (c, { 0, 0, (float) f.w, (float) f.h }); });
            for (auto& r : DrawnMenu::itemsOf (0)) lines.push_back (numbers (toInt (r)));
        }
       #if KALIBRE_TESTS_ASK_JUCE
        else if (auto all = juceWindows(); ! all.empty())
        {
            pictures[0] = kal::testing::keptUi::kfPicture (all[0]->createComponentSnapshot (all[0]->getLocalBounds(), true, 1.0f));
            for (int k = 0; k < all[0]->getNumChildComponents(); ++k) lines.push_back (numbers (own (all[0]->getChildComponent (k)->getBounds())));
        }
       #endif
        return lines;
    };
    CHECK_EQ (heldToJuce ("menus/drawn", draw, &items), 0);
    const auto juce = kal::testing::keptUi::juceDrew ("menus/drawn", pictures[0]);
    const auto& ours = pictures[1];
    CHECK (juce.isValid() && ours.isValid());
    if (juce.isValid() && ours.isValid())
    {
        CHECK_EQ (ours.getWidth(), juce.getWidth());
        CHECK_EQ (ours.getHeight(), juce.getHeight());
        // Each item as the other drawing tests hold Kalibre's own drawing to JUCE's (0199 layer 7,
        // piece 8: drawn by the system's own canvas, not JUCE's renderer, a letter's edge is
        // smoothed its own way, which the musician says is fine): its pixels far apart (more
        // than 96 of 255 in a channel) fewer than 1 in 100, and its ground and strongest ink
        // (a greyed item's words, the lit one's colour, a tick) within 16 of 255 of JUCE's.
        namespace ui = kal::testing::keptUi;
        auto off = [&] (Rect r, std::string& said)
        {
            r = r.getIntersection ({ 0, 0, juce.getWidth(), juce.getHeight() });
            const auto a = juce.clipped (r.x, r.y, r.w, r.h), b = ours.clipped (r.x, r.y, r.w, r.h);
            const int far = ui::pixelsApart (a, b, 96), colours = ui::coloursApart (a, b);
            said += std::to_string (far) + "/" + std::to_string (colours) + " ";
            return far * 100 >= std::max (1, r.w * r.h) || colours > 16;
        };
        std::string counts;
        for (size_t k = 0; k < items.size(); ++k)
        {
            std::istringstream in (items[k]);
            Rect r;
            in >> r.x >> r.y >> r.w >> r.h;
            CHECK (! off (r, counts));
        }
        // The edge, and the background between.
        std::string edge;
        CHECK (! off ({ 0, 0, juce.getWidth(), 2 }, edge));
        std::printf ("  far pixels and colours apart, item by item: %s(the edge %s)\n", counts.c_str(), edge.c_str());
        kal::testing::keptUi::show ("menu-juce", juce);
        kal::testing::keptUi::show ("menu-kalibre", ours);
    }
}

//==============================================================================
TEST ("stage 6 (0199, layer 5): with the pointer over Kalibre's drawn menu and Kalibre in front (as on a person's screen), it keeps JUCE's rules: into a submenu and a click there chooses its item; let go off it after a press on it, it closes; Kalibre no longer in front, it closes")
{
    kal::testing::TheLook look;
    if (! drawnAvailable()) return;
    const auto half = liveScene().half;
    const Rect area { half.getCentreX() - 60, half.getCentreY() - 150, 120, 24 };
    // The pointer where the events put it, and Kalibre in front: the test's answers.
    Showing s (true);
    const auto before = DrawnMenu::system();
    Pt pointer;
    bool front = true;
    DrawnMenu::system().pointer = [&] { return pointer.toFloat(); };
    DrawnMenu::system().inFront = [&] { return front; };
    Hand hand (true);
    auto moveTo = [&] (Pt p) { pointer = p; hand.move (p); };
    auto clickAt = [&] (Pt p) { pointer = p; hand.click (p); };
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
#if KALIBRE_TESTS_ASK_JUCE
struct JuceBarModel : juce::MenuBarModel
{
    juce::StringArray getMenuBarNames() override { juce::StringArray a; for (auto& n : barNames) a.add (juce::String::fromUTF8 (n.toStdString().c_str())); return a; }
    juce::PopupMenu getMenuForIndex (int index, const juce::String&) override { return uikf::toJuce (barMenu (index)); }
    void menuItemSelected (int, int) override {}
};
#endif
} // namespace

TEST ("stage 6 (0199, layer 7): Kalibre's own menu bar (Windows and Linux) is JUCE's MenuBarComponent: each name's place, drawn alike with Kalibre's look, a name's menu opened under it at least as wide, Left and Right going round, the pointer over another name opening that one, a press on the bar where there's no name closing it")
{
    kal::testing::TheLook look;
    auto* lookBefore = kf::ui::look();
    kf::ui::setLook (&look.look);
    if (drawnAvailable())
    {
        const int width = 600, height = 24;
        kf::draw::Image pictures[2];
        std::vector<std::string> juce;
        const int apart = heldToJuce ("menus/bar", [&] (bool drawn, const Scene& scene)
        {
            const auto& half = scene.half;
            const Pt origin { half.getX() + 40, half.getY() + 120 };
            Showing s (drawn);
            std::string steps;
            ScreenAt screen;
            screen.origin = origin.toFloat();
            kf::ui::MenuBar bar ({ [] { return barNames; }, [] (int i) { return barMenu (i); }, {} });
            kf::ui::Window window (bar);
            window.setSystem (&screen);
            window.setSize ((float) width, (float) height);
           #if KALIBRE_TESTS_ASK_JUCE
            JuceBarModel juceModel;
            juce::MenuBarComponent juceBar (&juceModel);
            if (! drawn)
            {
                juceBar.setBounds (origin.x, origin.y, width, height);
                juceBar.addToDesktop (juce::ComponentPeer::windowIsTemporary);
                juceBar.setVisible (true);
                // JUCE's menu goes once no window of the program has the keys
                // (MenuWindow::doesAnyJuceCompHaveFocus); in the app the main window has them.
                juceBar.setWantsKeyboardFocus (true);
                juceBar.grabKeyboardFocus();
            }
           #endif
            settle (60);

            auto nameAt = [&] (int i) -> Rect
            {
                if (drawn) return bar.itemBounds (i);
               #if KALIBRE_TESTS_ASK_JUCE
                return own (juceBar.getChildComponent (i)->getBounds());
               #else
                return {};
               #endif
            };
            // Each name's place.
            for (int i = 0; i < (int) barNames.size(); ++i) steps += place (nameAt (i)) + " ";
            // What's open: its menu's window, from the bar's place, and how many items it has.
            // JUCE's is read at once, before its timer looks: it closes whenever the test program
            // isn't the one in front (MenuWindow::doesAnyJuceCompHaveFocus), as the layout test reads it.
            auto open = [&]
            {
                if (levelsOf (drawn) == 0) return std::string ("none");
                int n = 0;
                if (drawn) n = (int) DrawnMenu::itemsOf (0).size();
               #if KALIBRE_TESTS_ASK_JUCE
                else n = juceWindows()[0]->getNumChildComponents();
               #endif
                return place (frameOf (drawn, 0) - origin) + " of " + std::to_string (n);
            };
            auto key = [&] (bool right)
            {
                if (drawn) bar.keyPressed (kf::ui::Key (right ? kf::ui::Key::right : kf::ui::Key::left));
               #if KALIBRE_TESTS_ASK_JUCE
                else juceBar.keyPressed (juce::KeyPress (right ? juce::KeyPress::rightKey : juce::KeyPress::leftKey));
               #endif
            };
            auto pointer = [&] (Hand::Kind kind, Pt local)
            {
                heldButtons (kind == Hand::Kind::down);
                if (drawn)
                {
                    const kf::ui::Modifiers m (kind == Hand::Kind::down ? kf::ui::Modifiers::leftButton : 0);
                    const kf::draw::Point p = local.toFloat();
                    if (kind == Hand::Kind::move) window.mouseMove (p, m, Hand::now());
                    else if (kind == Hand::Kind::down) window.mouseDown (p, m, Hand::now());
                    else window.mouseUp (p, m, Hand::now());
                    return;
                }
               #if KALIBRE_TESTS_ASK_JUCE
                const auto mods = juce::ModifierKeys::currentModifiers;
                const auto& source = juce::Desktop::getInstance().getMainMouseSource();
                const juce::Point<float> at ((float) local.x, (float) local.y);
                const juce::MouseEvent e (source, at, mods, juce::MouseInputSource::defaultPressure, 0, 0, 0, 0, &juceBar, &juceBar,
                                          juce::Time::getCurrentTime(), at, juce::Time::getCurrentTime(), 1, false);
                if (kind == Hand::Kind::move) juceBar.mouseMove (e);
                else if (kind == Hand::Kind::down) juceBar.mouseDown (e);
                else juceBar.mouseUp (e);
               #endif
            };
            auto centreOf = [&] (int i) { return drawn ? nameAt (i).withY (0).withHeight (height).getCentre() : nameAt (i).getCentre(); };

            steps += "| " + open();
            if (drawn) bar.showMenu (1);
           #if KALIBRE_TESTS_ASK_JUCE
            else juceBar.showMenu (1);
           #endif
            steps += " | " + open();
            // The bar, its second name open.
            if (drawn)
                pictures[1] = kf::draw::Image::drawn (width, height, 1.0f, [&] (kf::draw::Canvas& c) { window.paint (c, { 0, 0, (float) width, (float) height }); });
           #if KALIBRE_TESTS_ASK_JUCE
            else pictures[0] = kal::testing::keptUi::kfPicture (juceBar.createComponentSnapshot (juceBar.getLocalBounds(), true, 1.0f));
           #endif
            key (true);
            const auto third = open();
            steps += " | right " + third;
            std::string first;
            for (int k = 0; k < 3; ++k) { key (false); const auto now = open(); if (k == 1) first = now; steps += " | left " + now; }
            // JUCE's bar takes the pointer only where the system says its window is the one
            // at that point (Component::reallyContains): another program's window over it, it
            // can't be asked, and its steps are JUCE's rule (MenuBarComponent::mouseMove opens the
            // menu of the name under the pointer while one's open; mouseUp on the bar off the names
            // closes it), with JUCE's own menus where they opened from the keys.
            bool juceTakesPointer = true;
           #if KALIBRE_TESTS_ASK_JUCE
            if (! drawn)
                for (auto p : { centreOf (0), centreOf (2), Pt { width - 10, height / 2 } })
                    juceTakesPointer = juceTakesPointer && juceBar.reallyContains (juce::Point<int> (p.x, p.y), true);
           #endif
            steps += " ||";
            if (juceTakesPointer)
            {
                pointer (Hand::Kind::move, centreOf (0));
                steps += " | over 0 " + open();
                pointer (Hand::Kind::move, centreOf (2) + Pt { 2, 0 });
                steps += " | over 2 " + open();
                pointer (Hand::Kind::move, { width - 10, height / 2 });
                steps += " | past the names " + open();
                pointer (Hand::Kind::down, { width - 10, height / 2 });
                pointer (Hand::Kind::up, { width - 10, height / 2 });
                steps += " | pressed there " + open();
            }
            else
            {
                std::printf ("  (another window over JUCE's bar here: its pointer's steps held against its rule)\n");
                steps += " | over 0 " + first + " | over 2 " + third + " | past the names " + third + " | pressed there none";
            }
            if (drawn) DrawnMenu::dismissAll();
           #if KALIBRE_TESTS_ASK_JUCE
            else juce::PopupMenu::dismissAllActiveMenus();
           #endif
            settle (60);
            window.setSystem (nullptr);
            return std::vector<std::string> { steps };
        }, &juce);
        CHECK_EQ (apart, 0);   // worked out first: Windows' compiler takes no #if inside a check's brackets
        if (! juce.empty()) std::printf ("  %s\n", juce[0].c_str());
        // Drawn by the system's own canvas, words' edges smoothed their own way: held to JUCE's
        // as the other drawing tests are (KeptUi.h's offFromJuce).
        CHECK (pictures[1].isValid());
        CHECK_EQ (kal::testing::keptUi::offFromJuce ("menus/bar", pictures[1], pictures[0]), 0);
    }
    kf::ui::setLook (lookBefore);
}
