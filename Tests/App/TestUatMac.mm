// What the UAT of 16 December found on the Mac (docs/uat/2026-12-16), each
// first as a test that failed: plug-ins' windows blank in the rack of
// Kalibre's own main window, and a menu of the menu bar emptied while open.

#include "Check.h"
#include "BuiltinInstruments.h"
#include "Controller.h"
#include "DeviceRack.h"
#include "Edit.h"
#include "Engine.h"
#include "MainWindow.h"
#include "MainComponent.h"
#include "SettingsWindow.h"
#include "PluginClip.h"
#include "PluginManager.h"
#include "Theme.h"
#include "UiJuce.h"
#include "Window.h"
#include "NativeChild.h"

#import <AppKit/AppKit.h>

#include <functional>
#include <string>

using namespace kal;
using namespace juce;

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
    theme::LookAndFeel look;
    LookAndFeel::setDefaultLookAndFeel (&look);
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
        if (own == nullptr) { CHECK (false); window.setVisible (false); LookAndFeel::setDefaultLookAndFeel (nullptr); return; }   // always Kalibre's own (JUCE's windows gone, 0199 layer 7)
        MainView& view = window.view();
        view.showLowerZone();
        MessageManager::getInstance()->runDispatchLoopUntil (200);
        c.apply ("Add", [t] (Project& p) { edit::addDevice (p, t, synthRef(), DeviceRole::Instrument); });
        MessageManager::getInstance()->runDispatchLoopUntil (300);
        auto* rack = findRack (view);
        CHECK (rack != nullptr);
        const Id dev = c.project.track (t)->devices.empty() ? Id() : c.project.track (t)->devices.front().id;
        auto* editor = rack != nullptr ? rack->editorOf (dev) : nullptr;
        CHECK (editor != nullptr);
        if (editor == nullptr) { window.setVisible (false); LookAndFeel::setDefaultLookAndFeel (nullptr); return; }
        // Its JUCE part: placed in the window where the panel shows it, and shown.
        if (auto* panel = rack->panelOf (dev))
            for (auto* k : panel->children())
                if (auto* f = dynamic_cast<uikf::Foreign*> (k); f != nullptr && dynamic_cast<PluginClip*> (&f->component) != nullptr)
                {
                    const auto a = own->areaOf (*f);
                    CHECK (f->isVisible());
                    CHECK (f->component.isVisible());
                    CHECK_EQ (f->component.getWidth(), (int) a.w);
                    CHECK_EQ (f->component.getHeight(), (int) a.h);
                }
        CHECK (rack->onScreen (dev));

        // A probe over the plug-in's window: is anything of it drawn?
        Probe probe;
        editor->add (probe);
        probe.setBounds (0, 0, 24, 24);
        probe.repaint();
        for (int i = 0; i < 20 && probe.painted == 0; ++i) MessageManager::getInstance()->runDispatchLoopUntil (50);
        CHECK (probe.painted > 0);
        if (probe.painted == 0)   // what hides it, from the plug-in's view to the window
            if (auto* carrier = uikf::componentOf (*editor); carrier != nullptr && carrier->getPeer() != nullptr)
                std::printf ("%s", chainOf ((__bridge NSView*) carrier->getPeer()->getNativeHandle()).c_str());
        editor->remove (probe);
        window.setVisible (false);
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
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
    for (int i = 0; i < 20 && chosen == 0; ++i) MessageManager::getInstance()->runDispatchLoopUntil (10);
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
