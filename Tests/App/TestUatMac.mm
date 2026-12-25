// What the UAT of 16 December found on the Mac (docs/uat/2026-12-16), each
// first as a test that failed: plug-ins' windows blank in the rack of
// Kalibre's own main window, and a menu of the menu bar emptied while open.

#include "Check.h"
#include "Messages.h"
#include "BuiltinInstruments.h"
#include "Controller.h"
#include "DeviceRack.h"
#include "Edit.h"
#include "Engine.h"
#include "MainWindow.h"
#include "AuHost.h"
#include "PluginViewEditor.h"
#include "PluginWindow.h"
#include "MadeDevice.h"
#include "WindowMac.h"
#include "Editors.h"
#include <cmath>
#include "SettingsWindow.h"
#include "SwipeWatch.h"
#include "PluginManager.h"
#include "Theme.h"
#include "TheLook.h"
#include "Uikf.h"
#include "Window.h"
#include "NativeChild.h"
#include "AgentTools.h"
#include "Clock.h"

#import <AppKit/AppKit.h>

#include <functional>
#include <string>

using namespace kal;

namespace
{
// Each native view from one to its window, as the Mac has them: what would hide it.
std::string chainOf (NSView* v)
{
    std::string s;
    for (; v != nil; v = [v superview])
    {
        const NSRect f = [v frame];
        const NSRect inWindow = [v convertRect: [v bounds] toView: nil];
        s += "      " + std::string ([NSStringFromClass ([v class]) UTF8String])
           + " frame " + std::to_string ((int) f.origin.x) + "," + std::to_string ((int) f.origin.y) + " " + std::to_string ((int) f.size.width) + "x" + std::to_string ((int) f.size.height)
           + " in window " + std::to_string ((int) inWindow.origin.x) + "," + std::to_string ((int) inWindow.origin.y) + " " + std::to_string ((int) inWindow.size.width) + "x" + std::to_string ((int) inWindow.size.height)
           + ([v isHidden] ? " HIDDEN" : "") + ([v alphaValue] < 0.99 ? " alpha<1" : "")
           + ([v wantsLayer] ? " layer" : "")
           + ([v layer] != nil ? std::string (" ") + [NSStringFromClass ([[v layer] class]) UTF8String] + ([[v layer] isHidden] ? " layer-hidden" : "") : std::string())
           + ([v window] == nil ? " NO-WINDOW" : "") + "\n";
    }
    return s;
}

// A view of Kalibre's own, as the panel it's put on is since 0199 layer 7, piece 6 (an API move).
struct Probe : kf::ui::View
{
    int painted = 0;
    void paint (kf::draw::Canvas& g) override { ++painted; g.setColour (kf::draw::Colour (0xffff0000)); g.fillAll(); }
};

DeviceRack* findRack (kf::ui::View& v)
{
    if (auto* r = dynamic_cast<DeviceRack*> (&v)) return r;
    for (auto* k : v.children()) if (auto* r = findRack (*k)) return r;
    return nullptr;
}
} // namespace

TEST ("UAT 16 December: in Kalibre's own main window a plug-in's window in the rack is drawn, not left blank (the musician's report: every panel empty)")
{
    kal::testing::TheLook look;
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        const Id t = edit::addTrack (c.project, TrackKind::Track, "Keys");
        c.focusTrack = t;
        c.selectedTracks = { t };
        c.zoneTab = ZoneTab::Devices;
        c.refresh();
        MainWindow window (c, false);
        auto* own = window.ownWindow();
        if (own == nullptr) { CHECK (false); window.setVisible (false); return; }   // always Kalibre's own (JUCE's windows gone, 0199 layer 7)
        MainView& view = window.view();
        view.showLowerZone();
        kf::messages::runDispatchLoopUntil (200);
        c.apply ("Add", [t] (Project& p) { edit::addDevice (p, t, synthRef(), DeviceRole::Instrument); });
        kf::messages::runDispatchLoopUntil (300);
        auto* rack = findRack (view);
        CHECK (rack != nullptr);
        const Id dev = c.project.track (t)->devices.empty() ? Id() : c.project.track (t)->devices.front().id;
        auto* editor = rack != nullptr ? rack->editorOf (dev) : nullptr;
        CHECK (editor != nullptr);
        if (editor == nullptr) { window.setVisible (false); return; }
        // Its window: in the panel, shown, and in the part of the window the panel shows
        // (in the panel's clip, a view of Kalibre's own since 0199 layer 7, piece 6).
        if (auto* panel = rack->panelOf (dev))
        {
            CHECK (editor->isShowing());
            const auto s = own->shownOf (*editor);
            const auto p = own->areaOf (*panel);
            CHECK (! s.part.empty());
            CHECK (s.part.x >= p.x && s.part.y >= p.y && s.part.right() <= p.right() && s.part.bottom() <= p.bottom());
        }
        CHECK (rack->onScreen (dev));

        // A probe over the plug-in's window: is anything of it drawn?
        Probe probe;
        editor->add (probe);
        probe.setBounds (0, 0, 24, 24);
        probe.repaint();
        for (int i = 0; i < 20 && probe.painted == 0; ++i) kf::messages::runDispatchLoopUntil (50);
        CHECK (probe.painted > 0);
        if (probe.painted == 0)   // what hides it, from the plug-in's view to the window
            for (NSWindow* w in [NSApp windows])   // each window's own views (JUCE's carrier gone, 0199 layer 7, piece 8)
                for (NSView* v in [[w contentView] subviews])
                    std::printf ("%s", chainOf (v).c_str());
        editor->remove (probe);
        window.setVisible (false);
    }
}

TEST ("UAT 16 December: a menu of the Mac's menu bar asked to be made again while it's open (its words changed: Automate Cutoff) keeps its items, their words changed where they are, not taken out from under it (the Automation menu drawn as an empty box)")
{
    kf::String first = "Automate Band 24 Spectral Tilt";
    int chosen = 0;
    bool more = false;
    uikf::MacMenuBar bar;
    bar.names = [] { return std::vector<kf::String> { "Automation" }; };
    bar.menu = [&] (int)
    {
        kf::ui::Menu m;
        m.addItem (first, true, false, [&, said = first] { chosen = said == "Automate Cutoff" ? 2 : 1; });
        m.addSeparator();
        m.addItem ("Show Lanes", true, false, [] {});
        if (more) m.addItem ("Clear Lane", true, false, [] {});
        return m;
    };
    uikf::setMacMenuBar (&bar);
    NSMenu* menu = nil;
    for (NSMenuItem* top in NSApp.mainMenu.itemArray)
        if ([top.title isEqualToString: @"Automation"]) menu = top.submenu;
    CHECK (menu != nil);
    if (menu == nil) { uikf::setMacMenuBar (nullptr); return; }
    id<NSMenuDelegate> d = menu.delegate;
    // As it opens: made, then opened.
    [d menuNeedsUpdate: menu];
    if ([d respondsToSelector: @selector (menuWillOpen:)]) [d menuWillOpen: menu];
    CHECK_EQ ((int) menu.numberOfItems, 3);
    NSMenuItem* was = [menu itemAtIndex: 0];
    // An agent moves another control; the Mac asks for it again while it's open.
    first = "Automate Cutoff";
    [d menuNeedsUpdate: menu];
    CHECK_EQ ((int) menu.numberOfItems, 3);
    CHECK ([menu itemAtIndex: 0] == was);
    CHECK (kf::String ([menu itemAtIndex: 0].title.UTF8String) == kf::String ("Automate Cutoff"));
    [menu performActionForItemAtIndex: 0];
    for (int i = 0; i < 20 && chosen == 0; ++i) kf::messages::runDispatchLoopUntil (10);
    CHECK_EQ (chosen, 2);   // what it says now
    if ([d respondsToSelector: @selector (menuDidClose:)]) [d menuDidClose: menu];
    // Closed, it's made again whole as it opens next, whatever its shape.
    more = true;
    [d menuNeedsUpdate: menu];
    CHECK_EQ ((int) menu.numberOfItems, 4);
    uikf::setMacMenuBar (nullptr);
}

TEST ("UAT 16 December: a plug-in's own view on the Mac (kf::ui::NativeChild) says it's first placed once it's in a window, not when put in a view that isn't in one yet, so the plug-in is attached to it (the rack's plug-ins left black)")
{
    kf::ui::NativeChild child;
    int told = 0;
    bool inWindowWhenTold = false;
    child.onFirstPlaced = [&] { ++told; inWindowWhenTold = child.inWindow(); };
    // The rack's way: the plug-in's view put in its holder before the holder's in the window.
    NSView* holder = [[NSView alloc] initWithFrame: NSMakeRect (0, 0, 300, 200)];
    child.hostIn ((__bridge void*) holder, { 0, 0, 300, 200 }, false);
    CHECK_EQ (told, 0);
    child.hostIn ((__bridge void*) holder, { 0, 0, 300, 200 }, true);
    CHECK_EQ (told, 0);
    NSWindow* window = [[NSWindow alloc] initWithContentRect: NSMakeRect (0, 0, 400, 300) styleMask: NSWindowStyleMaskBorderless
                                                    backing: NSBackingStoreBuffered defer: YES];
    window.releasedWhenClosed = NO;
    [window.contentView addSubview: holder];
    CHECK_EQ (told, 1);
    CHECK (inWindowWhenTold);
    // Once only, wherever it goes after.
    [holder removeFromSuperview];
    [window.contentView addSubview: holder];
    child.hostIn ((__bridge void*) holder, { 10, 10, 300, 200 }, true);
    CHECK_EQ (told, 1);
    [holder removeFromSuperview];
}

// The UAT of 21 December: AUReverb2's words were white on white. An Audio Unit's own view draws
// its words for the Mac's light or dark mode and leaves what's behind them to the window it's
// in, and Kalibre put white there in both, as JUCE did. Now the Mac's own window colour in dark
// mode, white still in light; changed over while the window is open (the Mac's Auto at sunset).
TEST ("UAT 21 December: behind an Audio Unit's own window is what its words are drawn for, white in the Mac's light mode and the Mac's dark window in its dark mode, 7:1 or more, and it changes over while open")
{
    struct AsItWas
    {
        NSAppearance* was = [NSApp appearance];
        ~AsItWas() { [NSApp setAppearance: was]; }
    } asItWas;
    const auto mode = [] (bool dark) { [NSApp setAppearance: [NSAppearance appearanceNamed: dark ? NSAppearanceNameDarkAqua : NSAppearanceNameAqua]]; };
    const auto light = [] (double r, double g, double b)
    {
        const auto one = [] (double v) { return v <= 0.03928 ? v / 12.92 : std::pow ((v + 0.055) / 1.055, 2.4); };
        return 0.2126 * one (r) + 0.7152 * one (g) + 0.0722 * one (b);
    };
    // The Mac's colour for words, over what's behind them: their contrast.
    const auto contrast = [&light] (kf::draw::Colour back, bool dark)
    {
        double parts[4] = { 0, 0, 0, 1 };
        double* word = parts;
        [[NSAppearance appearanceNamed: dark ? NSAppearanceNameDarkAqua : NSAppearanceNameAqua] performAsCurrentDrawingAppearance: ^{
            NSColor* c = [[NSColor labelColor] colorUsingColorSpace: [NSColorSpace sRGBColorSpace]];
            word[0] = [c redComponent]; word[1] = [c greenComponent]; word[2] = [c blueComponent]; word[3] = [c alphaComponent];
        }];
        const double b[] = { back.getRed() / 255.0, back.getGreen() / 255.0, back.getBlue() / 255.0 };
        const double w = light (word[0] * word[3] + b[0] * (1 - word[3]), word[1] * word[3] + b[1] * (1 - word[3]), word[2] * word[3] + b[2] * (1 - word[3]));
        const double k = light (b[0], b[1], b[2]);
        return (std::max (w, k) + 0.05) / (std::min (w, k) + 0.05);
    };
    const auto found = kal::au::describe ("AudioUnit:Effects/aufx,rvb2,appl");
    CHECK (! found.empty());
    if (found.empty()) return;
    kf::String error;
    kal::testing::Made own = kal::au::create (found.front(), 48000.0, 256, error);
    CHECK (own != nullptr);
    if (own == nullptr) return;
    mode (true);
    PluginWindow w ("AUReverb2", editors::open (*own), {});
    auto* panel = dynamic_cast<PluginViewEditor*> (w.panel());
    CHECK (panel != nullptr);
    if (panel == nullptr) return;
    w.setTopLeftPosition ({ 120, 140 });
    w.setVisible (true);
    // Another window of Kalibre's: every one is drawn again as the Mac changes over.
    Probe probe;
    probe.setSize (80, 60);
    kf::ui::MacWindow::Options o;
    o.frame = { 700, 140, 80, 60 };
    kf::ui::MacWindow system (probe, o);
    system.show (false);
    kf::messages::runDispatchLoopUntil (300);
    for (const bool dark : { true, false, true })
    {
        const int before = probe.painted;
        if (dark != ([[[NSApp effectiveAppearance] bestMatchFromAppearancesWithNames: @[NSAppearanceNameAqua, NSAppearanceNameDarkAqua]] isEqualToString: NSAppearanceNameDarkAqua]))
        {
            mode (dark);
            for (int i = 0; i < 40 && probe.painted == before; ++i) kf::messages::runDispatchLoopUntil (50);
            CHECK (probe.painted > before);
        }
        const auto drawn = kf::draw::Image::drawn (40, 40, 1.0f, [&] (kf::draw::Canvas& g) { panel->paint (g); });
        const auto back = kf::draw::Colour (drawn.pixel (20, 20));
        const auto c = contrast (back, dark);
        std::printf ("  %s: behind it %02x%02x%02x, its words at %.1f:1\n", dark ? "dark" : "light", back.getRed(), back.getGreen(), back.getBlue(), c);
        CHECK (c >= 7.0);
        if (! dark) CHECK_EQ (drawn.pixel (20, 20), 0xffffffffu);   // as it always was
    }
    w.empty();
}

// The musician's every plug-in opened (22 December): DS Thorn, DS Tantra 2, Riffer and
// Unfiltered Audio's were blank in the rack, or their top cut off. Told their new size, they put
// their view where the height of what holds it says; that still had the old one.
TEST ("UAT 22 December: a plug-in told its window's new size finds what holds it that size already, made smaller, bigger and shrunk to fit (DS Thorn blank in the rack)")
{
    struct Fake final : kf::plugins::PluginView
    {
        int width() const override { return 640; }
        int height() const override { return 480; }
        bool resizable() const override { return true; }
        void allowed (int&, int&) override {}
        void resize (int w, int h) override
        {
            const NSSize is = [(__bridge NSView*) area().handle() frame].size;
            ++told;
            if (std::abs (is.width - w) > 0.01 || std::abs (is.height - h) > 0.01)
            {
                ++wrong;
                std::printf ("    told %d x %d, held in %g x %g\n", w, h, is.width, is.height);
            }
        }
        int told = 0, wrong = 0;
    };
    const auto found = kal::au::describe ("AudioUnit:Effects/aufx,lpas,appl");
    CHECK (! found.empty());
    if (found.empty()) return;
    kf::String error;
    kal::testing::Made any = kal::au::create (found.front(), 48000.0, 256, error);
    CHECK (any != nullptr);
    if (any == nullptr) return;
    auto made = std::make_unique<Fake>();
    auto* fake = made.get();
    PluginViewEditor editor (*any, std::move (made));
    Probe root;
    root.setSize (900, 700);
    root.add (editor);
    kf::ui::MacWindow::Options o;
    o.frame = { 200, 140, 900, 700 };
    kf::ui::MacWindow window (root, o);   // never shown
    const int before = fake->told;
    editor.setSize (318, 230);
    editor.setSize (800, 600);
    editor.setTransform (kf::draw::Transform::scaled (0.5f));
    editor.setSize (525, 380);
    CHECK_EQ (fake->told - before, 3);
    CHECK_EQ (fake->wrong, 0);
    root.remove (editor);
}

// The same day: Eclectic Tempo Sync, EclecticLink and Apple's AUAudioFilePlayer, moved from the
// rack to a window of their own, showed Apple's plain list there: the plug-in gives one window at
// a time, and the one just closed was still held until the Mac's next turn.
TEST ("UAT 22 December: an Audio Unit's own window closed and opened again at once is its own again, not Apple's plain one")
{
    const auto found = kal::au::describe ("AudioUnit:Generators/augn,afpl,appl");
    CHECK (! found.empty());
    if (found.empty()) return;
    kf::String error;
    kal::testing::Made own = kal::au::create (found.front(), 48000.0, 256, error);
    CHECK (own != nullptr);
    if (own == nullptr) return;
    const auto shows = [] (PluginWindow& w)
    {
        @autoreleasepool {
        auto* panel = dynamic_cast<PluginViewEditor*> (w.panel());
        NSArray* in = panel != nullptr ? [(__bridge NSView*) panel->pluginView().area().handle() subviews] : @[];
        return [in count] > 0 ? std::string ([NSStringFromClass ([in[0] class]) UTF8String]) : std::string ("nothing");
        }
    };
    std::string first;
    std::unique_ptr<PluginWindow> open;
    for (int time = 0; time < 3; ++time)
    {
        // One turn of the Mac's: the one before closed and the next opened, as a click on the window button does.
        @autoreleasepool
        {
            if (open != nullptr) open->empty();
            open = std::make_unique<PluginWindow> ("AUAudioFilePlayer", editors::open (*own), std::function<void()>());
            open->setTopLeftPosition ({ 120, 140 });
            open->setVisible (true);
        }
        kf::messages::runDispatchLoopUntil (300);
        const auto is = shows (*open);
        std::printf ("  %s\n", is.c_str());
        if (time == 0) first = is;
        CHECK_EQ (is, first);
        CHECK (is.find ("Generic") == std::string::npos);
    }
    @autoreleasepool { open->empty(); open.reset(); }
}

// HALion 7, HALion Sonic and Groove Agent SE (the same day): in the rack, each asks a moment after
// it opens to be as tall as the screen has room for below it, and was cut off there. Melodya and
// MIDIMutator, shown shrunk, ask to be the size they're shown at: shrunk again, and again, to 10 by
// 10, then Kalibre was gone.
TEST ("UAT 22 December: in the rack a plug-in asking to be only as tall as the screen has room below it, or the size it's shown shrunk at, is refused, whatever else it asks for isn't, and in a window of its own none of it is (HALion 7, Melodya)")
{
    struct Fake final : kf::plugins::PluginView
    {
        int w = 1000, h = 700;
        int width() const override { return w; }
        int height() const override { return h; }
        bool resizable() const override { return true; }
        void allowed (int&, int&) override {}
        void resize (int, int) override {}
    } fake;
    Probe root;
    root.setSize (1100, 800);
    root.add (fake.area());
    fake.area().setBounds ({ 40, 500, 1000, 700 });
    kf::ui::MacWindow::Options o;
    o.frame = { 100, 60, 1100, 800 };
    kf::ui::MacWindow window (root, o);   // never shown
    NSView* v = (__bridge NSView*) fake.area().handle();
    NSScreen* screen = [[v window] screen] != nil ? [[v window] screen] : [NSScreen mainScreen];
    const auto roomNow = [&]
    {
        const NSRect at = [[v window] convertRectToScreen: [v convertRect: [v bounds] toView: nil]];
        return (int) std::lround (NSMaxY (at) - NSMinY ([screen visibleFrame]));
    };
    const int room = roomNow();
    CHECK (room > 50);
    CHECK (room < 690);
    CHECK (! fake.onlyForBeingShrunk (1000, room));   // a window of its own: its to ask
    fake.shownToFit = true;
    CHECK (fake.onlyForBeingShrunk (1000, room));
    CHECK (fake.onlyForBeingShrunk (1300, room));
    CHECK (! fake.onlyForBeingShrunk (1000, room + 40));   // a panel of its closed
    CHECK (! fake.onlyForBeingShrunk (1000, 700));
    // Moved: what it measured just before is still that ask.
    fake.area().setBounds ({ 40, 300, 1000, 700 });
    const int moved = roomNow();
    CHECK (moved != room);
    CHECK (fake.onlyForBeingShrunk (1000, room));
    CHECK (fake.onlyForBeingShrunk (1000, moved));
    // Growing to that very height is no cutting short: one that says its size only once it's in
    // its place (Kontakt 8), 10 by 10 till then, on a screen where that's the room (Build 937).
    fake.w = fake.h = 10;
    CHECK (! fake.onlyForBeingShrunk (1000, moved));
    fake.w = 1000;
    fake.h = 700;
    // Shown at three fifths.
    CHECK (! fake.onlyForBeingShrunk (600, 420));
    fake.area().setTransform (kf::draw::Transform::scaled (0.6f));
    CHECK (fake.onlyForBeingShrunk (600, 420));
    CHECK (fake.onlyForBeingShrunk (601, 419));
    CHECK (! fake.onlyForBeingShrunk (800, 560));
    fake.shownToFit = false;
    CHECK (! fake.onlyForBeingShrunk (600, 420));
    root.remove (fake.area());
}

// Every plug-in opened in 1.0.0, 24 December: with Roland's "not authorised" message open (it holds
// everything but itself), an agent took another Roland off its track, and Kalibre crashed.
TEST ("after 1.0.0: while a plug-in's message is open nothing is taken out: an agent is told so, and a plug-in already taken off is deleted only once it's closed")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    c.refresh();
    auto server = makeAgentServer (c);
    const auto call = [&] (const char* tool, mcp::json args)
    {
        return mcp::json::parse (server->handle (mcp::json ({ { "jsonrpc", "2.0" }, { "id", 1 }, { "method", "tools/call" },
                                                              { "params", { { "name", tool }, { "arguments", args } } } }).dump()))["result"];
    };
    Id t {}, a {}, b {};
    PluginRef synth;
    synth.name = "Kalibre Synth";
    synth.format = "Kalibre";
    synth.identifier = "synth";
    c.apply ("Add", [&] (Project& p)
    {
        t = edit::addTrack (p, TrackKind::Track, "Synths");
        a = edit::addDevice (p, t, synth, DeviceRole::Instrument);
        b = edit::addDevice (p, t, synth, DeviceRole::Instrument);
    });
    engine.letGoOfOld (kf::time::msCounter() + 60000);
    const auto before = engine.waitingToGo();
    c.apply ("Remove", [&] (Project& p) { edit::removeDevice (p, a); });
    CHECK_EQ (engine.waitingToGo(), before + 1);

    NSPanel* message = [[NSPanel alloc] initWithContentRect: NSMakeRect (100, 100, 260, 120) styleMask: NSWindowStyleMaskTitled backing: NSBackingStoreBuffered defer: NO];
    message.releasedWhenClosed = NO;
    NSModalSession open = [NSApp beginModalSessionForWindow: message];
    const auto later = kf::time::msCounter() + 60000;
    engine.letGoOfOld (later);
    CHECK_EQ (engine.waitingToGo(), before + 1);   // kept while it's open
    const auto refused = call ("remove_plugin", { { "device", b } });
    CHECK (refused["isError"].get<bool>());
    CHECK (kf::String (refused["content"][0]["text"].get<std::string>()).contains ("message"));
    CHECK (c.project.device (b) != nullptr);
    CHECK (! call ("get_song", mcp::json::object())["isError"].get<bool>());   // looking is fine
    [NSApp endModalSession: open];
    [message orderOut: nil];

    CHECK (! call ("remove_plugin", { { "device", b } })["isError"].get<bool>());
    CHECK (c.project.device (b) == nullptr);
    engine.letGoOfOld (later);
    CHECK_EQ (engine.waitingToGo(), before);
}
