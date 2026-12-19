// The Mac's own menus for Kalibre's (stage 5b, layer 3, decision 0197; the only
// ones on the Mac since 0199's layer 7): a kf::ui::Menu made an NSMenu, shown where
// JUCE's PopupMenu was, its chosen item's action done after it has gone, as JUCE
// does. Built with ARC.

#include "Uikf.h"
#include "Messages.h"
#include <juce_gui_basics/juce_gui_basics.h>   // JUCE's own menu bar made first (setMacMenuBar), until its application goes (piece 7)

#import <AppKit/AppKit.h>

#include <memory>
#include <optional>
#include <vector>

namespace kal::uikf
{
void fillMenu (NSMenu*, const kf::ui::Menu&, id target, SEL action, std::vector<const kf::ui::Menu::Item*>& items, bool keys);
}

// Told which item was chosen: its place in the list of every item.
@interface KalibreMenuTarget : NSObject
@property (nonatomic) NSInteger chosen;
- (void) choose: (NSMenuItem*) item;
@end

@implementation KalibreMenuTarget
- (void) choose: (NSMenuItem*) item { self.chosen = item.tag; }
@end

namespace kal::uikf
{
namespace
{
NSString* ns (const kf::String& s) { return [NSString stringWithUTF8String: s.toRawUTF8()]; }

// "⇧⌘S" as the Mac writes a key: its key and modifiers, for the item's own key.
void setKeys (NSMenuItem* item, const kf::String& keys)
{
    NSString* text = ns (keys);
    NSEventModifierFlags mods = 0;
    NSUInteger i = 0;
    for (; i < text.length; ++i)
    {
        const unichar c = [text characterAtIndex: i];
        if (c == 0x2303) mods |= NSEventModifierFlagControl;
        else if (c == 0x2325) mods |= NSEventModifierFlagOption;
        else if (c == 0x21e7) mods |= NSEventModifierFlagShift;
        else if (c == 0x2318) mods |= NSEventModifierFlagCommand;
        else break;
    }
    NSString* rest = [text substringFromIndex: i];
    if (rest.length != 1) return;   // a word ("Space"): left unwritten, as the Mac has no glyph for it here
    item.keyEquivalent = [rest lowercaseString];
    item.keyEquivalentModifierMask = mods;
}

struct Built
{
    NSMenu* menu = nil;
    std::vector<const kf::ui::Menu::Item*> items;   // by tag
};

// The menu's items into m: each chosen one tells target its tag, its place in items.
// keys: written beside the item; the menu bar's app menu writes none (the Mac would take them).
void fill (NSMenu* m, const kf::ui::Menu& menu, id target, SEL action, std::vector<const kf::ui::Menu::Item*>& items, bool keys = true)
{
    m.autoenablesItems = NO;
    for (auto& item : menu.items())
    {
        if (item.isSeparator()) { [m addItem: [NSMenuItem separatorItem]]; continue; }
        if (item.isHeader())
        {
            if (@available (macOS 14.0, *)) { [m addItem: [NSMenuItem sectionHeaderWithTitle: ns (item.text)]]; continue; }
            NSMenuItem* h = [[NSMenuItem alloc] initWithTitle: ns (item.text) action: nil keyEquivalent: @""];
            h.enabled = NO;
            [m addItem: h];
            continue;
        }
        NSMenuItem* i = [[NSMenuItem alloc] initWithTitle: ns (item.text) action: nil keyEquivalent: @""];
        i.enabled = item.enabled;
        i.state = item.ticked ? NSControlStateValueOn : NSControlStateValueOff;
        if (item.coloured)
        {
            const auto c = item.colour;
            NSColor* colour = [NSColor colorWithSRGBRed: ((c >> 16) & 0xff) / 255.0 green: ((c >> 8) & 0xff) / 255.0
                                                   blue: (c & 0xff) / 255.0 alpha: ((c >> 24) & 0xff) / 255.0];
            i.attributedTitle = [[NSAttributedString alloc] initWithString: ns (item.text)
                                                                attributes: @{ NSForegroundColorAttributeName: colour }];
        }
        if (keys && item.keys.isNotEmpty()) setKeys (i, item.keys);
        if (item.sub != nullptr)
        {
            NSMenu* sub = [[NSMenu alloc] initWithTitle: ns (item.text)];
            fill (sub, *item.sub, target, action, items, keys);
            i.submenu = sub;
        }
        else
        {
            i.target = target;
            i.action = action;
            i.tag = (NSInteger) items.size();
            items.push_back (&item);
        }
        [m addItem: i];
    }
}

} // namespace

void fillMenu (NSMenu* m, const kf::ui::Menu& menu, id target, SEL action, std::vector<const kf::ui::Menu::Item*>& items, bool keys)
{
    fill (m, menu, target, action, items, keys);
}

namespace
{
NSMenu* build (const kf::ui::Menu& menu, KalibreMenuTarget* target, std::vector<const kf::ui::Menu::Item*>& items)
{
    NSMenu* m = [[NSMenu alloc] initWithTitle: @""];
    fill (m, menu, target, @selector (choose:), items);
    return m;
}
} // namespace

// The menu open now, for tests to choose in (chooseInMacMenu), and its items by tag.
static __weak NSMenu* openMenu = nil;
static std::vector<const kf::ui::Menu::Item*> openItems;
// Counted up when Kalibre's menus are dismissed: a list asked for before then doesn't open.
static int dismissals = 0;

void showMacMenu (const kf::ui::Menu& menu, std::optional<kf::draw::IntRect> screenArea, Answer answer)
{
    // After the call that asked for it, as JUCE's showMenuAsync is: the caller finishes first.
    auto held = std::make_shared<kf::ui::Menu> (menu);
    kf::messages::post ([held, screenArea, answer = std::move (answer)]
    {
        KalibreMenuTarget* target = [[KalibreMenuTarget alloc] init];
        target.chosen = -1;
        std::vector<const kf::ui::Menu::Item*> items;
        NSMenu* m = build (*held, target, items);
        NSPoint at = [NSEvent mouseLocation];
        if (screenArea)
        {
            // JUCE's points have their origin at the top left of the main screen; the Mac's at its bottom left.
            const CGFloat top = NSMaxY ([[[NSScreen screens] firstObject] frame]);
            at = NSMakePoint (screenArea->getX(), top - screenArea->getBottom());
        }
        openMenu = m;
        openItems = items;
        [m popUpMenuPositioningItem: nil atLocation: at inView: nil];
        openMenu = nil;
        openItems.clear();
        const auto* chosen = target.chosen >= 0 && target.chosen < (NSInteger) items.size() ? items[(size_t) target.chosen] : nullptr;
        // As JUCE's: the item's action, then the answer, each after the menu has gone.
        if (chosen != nullptr && chosen->action) kf::messages::post (chosen->action);
        if (answer) kf::messages::post ([answer, id = chosen != nullptr ? chosen->id : 0] { answer (id); });
    });
}

// A combo box's list, as the Mac's own pop-up button shows its menu (0199 layer 5):
// at least as wide as the box, its chosen item over the box, or its first item
// there when nothing's chosen (as an NSPopUpButton with nothing selected puts it,
// measured on macOS 26: not below the box). The keys move through it, as the Mac's.
void showMacList (const kf::ui::Menu& menu, kf::draw::IntRect box, const kf::ui::MenuShape& shape, Answer answer)
{
    auto held = std::make_shared<kf::ui::Menu> (menu);
    kf::messages::post ([held, box, shape, answer = std::move (answer), asked = dismissals]
    {
        if (asked != dismissals) { if (answer) answer (0); return; }   // dismissed before it opened
        KalibreMenuTarget* target = [[KalibreMenuTarget alloc] init];
        target.chosen = -1;
        std::vector<const kf::ui::Menu::Item*> items;
        NSMenu* m = build (*held, target, items);
        m.minimumWidth = (CGFloat) shape.minimumWidth;
        NSMenuItem* chosenItem = nil;
        for (NSMenuItem* i in m.itemArray)
            if (i.action != nil && i.tag >= 0 && i.tag < (NSInteger) items.size() && shape.chosen != 0 && items[(size_t) i.tag]->id == shape.chosen)
            {
                chosenItem = i;
                break;
            }
        // The box's top left: the chosen item put there, or with none, the first item
        // (the Mac's way for nil). Where the list can't fit above, the Mac moves it
        // down onto the screen, as it does a pop-up button's.
        const CGFloat top = NSMaxY ([[[NSScreen screens] firstObject] frame]);
        const NSPoint at = NSMakePoint (box.getX(), top - box.getY());
        openMenu = m;
        openItems = items;
        [m popUpMenuPositioningItem: chosenItem atLocation: at inView: nil];
        openMenu = nil;
        openItems.clear();
        const auto* chosen = target.chosen >= 0 && target.chosen < (NSInteger) items.size() ? items[(size_t) target.chosen] : nullptr;
        if (chosen != nullptr && chosen->action) kf::messages::post (chosen->action);
        if (answer) kf::messages::post ([answer, id = chosen != nullptr ? chosen->id : 0] { answer (id); });
    });
}

kf::draw::Rect openMacMenuFrame()
{
    NSMenu* m = openMenu;
    if (m == nil) return {};
    // The open menu's window, in JUCE's points (origin at the main screen's top left).
    for (NSWindow* w in [NSApp windows])
        if ([w isVisible] && [w.className containsString: @"Menu"])
        {
            const CGFloat top = NSMaxY ([[[NSScreen screens] firstObject] frame]);
            const NSRect f = w.frame;
            return { (float) f.origin.x, (float) (top - NSMaxY (f)), (float) f.size.width, (float) f.size.height };
        }
    return { 0, 0, (float) m.size.width, (float) m.size.height };
}

int openMacMenuHighlighted()
{
    NSMenu* m = openMenu;
    if (m == nil || m.highlightedItem == nil) return -1;
    return (int) [m indexOfItem: m.highlightedItem];
}

// What an NSMenu holds, written as kf::ui::Menu::describe writes a menu.
static std::vector<kf::String> describeNSMenu (NSMenu* menu, const std::vector<const kf::ui::Menu::Item*>& items)
{
    std::vector<kf::String> out;
    std::function<void (NSMenu*, kf::String)> walk = [&] (NSMenu* m, kf::String prefix)
    {
        for (NSMenuItem* i in m.itemArray)
        {
            if (i.isSeparatorItem) { out.push_back (prefix + "-"); continue; }
            const kf::String title (i.title.UTF8String);
            const bool header = i.isSectionHeader || (i.action == nil && i.submenu == nil);
            kf::String line = header ? "# " + title : title;
            if (i.state == NSControlStateValueOn) line = line + " [ticked]";
            if (! i.enabled && ! header) line = line + " [greyed]";
            if (i.keyEquivalent.length > 0)
            {
                kf::String keys;
                const auto mods = i.keyEquivalentModifierMask;
                if (mods & NSEventModifierFlagControl) keys = keys + "\xe2\x8c\x83";
                if (mods & NSEventModifierFlagOption) keys = keys + "\xe2\x8c\xa5";
                if (mods & NSEventModifierFlagShift) keys = keys + "\xe2\x87\xa7";
                if (mods & NSEventModifierFlagCommand) keys = keys + "\xe2\x8c\x98";
                line = line + " (" + keys + kf::String (i.keyEquivalent.uppercaseString.UTF8String) + ")";
            }
            if (i.action != nil && i.tag >= 0 && i.tag < (NSInteger) items.size() && items[(size_t) i.tag]->id > 0)
                line = line + " =" + kf::String (items[(size_t) i.tag]->id);
            out.push_back (prefix + line);
            if (i.submenu != nil) walk (i.submenu, prefix + title + " > ");
        }
    };
    walk (menu, {});
    return out;
}

// What the NSMenu made from a menu holds (tests).
std::vector<kf::String> describeMacMenu (const kf::ui::Menu& menu)
{
    KalibreMenuTarget* target = [[KalibreMenuTarget alloc] init];
    std::vector<const kf::ui::Menu::Item*> items;
    NSMenu* m = build (menu, target, items);
    return describeNSMenu (m, items);
}
} // namespace kal::uikf

namespace kal::uikf
{
void chooseInMacMenu (int index, int ms)
{
    // An NSTimer in the common modes runs while the menu is open (its own loop).
    NSTimer* t = [NSTimer timerWithTimeInterval: ms / 1000.0 repeats: NO block: ^(NSTimer*)
    {
        NSMenu* m = openMenu;
        if (m == nil) return;
        if (index >= 0 && index < m.numberOfItems) [m performActionForItemAtIndex: index];
        [m cancelTracking];
    }];
    [[NSRunLoop mainRunLoop] addTimer: t forMode: NSRunLoopCommonModes];
}

void dismissMacMenus()
{
    ++dismissals;
    if (NSMenu* m = openMenu) [m cancelTracking];
}

void answerMacMenuWhenOpen (std::function<int()> pick)
{
    // Waits until a menu opens, unless the menus are dismissed first: then no list
    // is coming for it, and it mustn't answer the next one.
    auto told = std::make_shared<std::function<int()>> (std::move (pick));
    const int asked = dismissals;
    NSTimer* t = [NSTimer timerWithTimeInterval: 0.001 repeats: YES block: ^(NSTimer* timer)
    {
        if (asked != dismissals) { [timer invalidate]; return; }
        NSMenu* m = openMenu;
        if (m == nil) return;
        [timer invalidate];
        const int id = *told ? (*told)() : 0;
        if (id != 0)
            for (NSInteger i = 0; i < m.numberOfItems; ++i)
            {
                NSMenuItem* item = [m itemAtIndex: i];
                if (item.action != nil && item.tag >= 0 && item.tag < (NSInteger) openItems.size() && openItems[(size_t) item.tag]->id == id)
                {
                    [m performActionForItemAtIndex: i];
                    break;
                }
            }
        [m cancelTracking];
    }];
    [[NSRunLoop mainRunLoop] addTimer: t forMode: NSRunLoopCommonModes];
}

void closeMacMenuWhenOpen (std::function<void()> opened)
{
    // Looked for each millisecond, in the common modes (the menu's own loop among them).
    auto told = std::make_shared<std::function<void()>> (std::move (opened));
    NSTimer* t = [NSTimer timerWithTimeInterval: 0.001 repeats: YES block: ^(NSTimer* timer)
    {
        NSMenu* m = openMenu;
        if (m == nil) return;
        [timer invalidate];
        if (*told) (*told)();
        [m cancelTracking];
    }];
    [[NSRunLoop mainRunLoop] addTimer: t forMode: NSRunLoopCommonModes];
}
} // namespace kal::uikf

// ---- The menu bar (layer 3) ----

// One of the menu bar's menus (File, Edit...): made again from Kalibre's each time
// it opens, so its ticks and greyed items are as they are now. Its keys are written
// beside its items but left to Kalibre (Help > Keys...), as JUCE's menu bar left them.
@interface KalibreMenuBarMenu : NSObject <NSMenuDelegate>
{
@public
    std::function<kf::ui::Menu()> source;
    std::shared_ptr<kf::ui::Menu> shown;
    std::vector<const kf::ui::Menu::Item*> items;
    bool open;
}
- (void) choose: (NSMenuItem*) item;
@end

namespace
{
// Whether two menus have the same items, kind for kind (separators, headings, submenus).
bool sameShape (NSMenu* a, NSMenu* b)
{
    if (a.numberOfItems != b.numberOfItems) return false;
    for (NSInteger i = 0; i < a.numberOfItems; ++i)
    {
        NSMenuItem* x = [a itemAtIndex: i];
        NSMenuItem* y = [b itemAtIndex: i];
        if (x.isSeparatorItem != y.isSeparatorItem || (x.submenu == nil) != (y.submenu == nil)) return false;
        if (@available (macOS 14.0, *)) if (x.isSectionHeader != y.isSectionHeader) return false;
        if (x.submenu != nil && ! sameShape (x.submenu, y.submenu)) return false;
    }
    return true;
}

// b's words, ticks, greying, keys and tags given to a's items, where they are.
void takeWords (NSMenu* a, NSMenu* b)
{
    for (NSInteger i = 0; i < a.numberOfItems; ++i)
    {
        NSMenuItem* x = [a itemAtIndex: i];
        NSMenuItem* y = [b itemAtIndex: i];
        if (x.isSeparatorItem) continue;
        if (! [x.title isEqualToString: y.title]) x.title = y.title;
        x.attributedTitle = y.attributedTitle;
        x.enabled = y.enabled;
        x.state = y.state;
        x.keyEquivalent = y.keyEquivalent;
        x.keyEquivalentModifierMask = y.keyEquivalentModifierMask;
        x.tag = y.tag;
        if (x.submenu != nil) takeWords (x.submenu, y.submenu);
    }
}
} // namespace

@implementation KalibreMenuBarMenu
// Asked again while it's open (the Mac's accessibility asks, as an agent or a
// screen reader reads it): its items' words changed where they are, as they
// are now; taken out from under it, the open menu was drawn as an empty box
// (UAT 16 December). A menu whose shape changed keeps what it had until closed.
- (void) menuWillOpen: (NSMenu*) menu { (void) menu; open = true; }
- (void) menuDidClose: (NSMenu*) menu { (void) menu; open = false; }
- (void) menuNeedsUpdate: (NSMenu*) menu
{
    if (open)
    {
        auto now = std::make_shared<kf::ui::Menu> (source ? source() : kf::ui::Menu());
        std::vector<const kf::ui::Menu::Item*> nowItems;
        NSMenu* made = [[NSMenu alloc] initWithTitle: menu.title];
        kal::uikf::fillMenu (made, *now, self, @selector (choose:), nowItems, true);
        if (! sameShape (menu, made)) return;
        takeWords (menu, made);
        shown = now;
        items = std::move (nowItems);
        return;
    }
    [menu removeAllItems];
    items.clear();
    shown = std::make_shared<kf::ui::Menu> (source ? source() : kf::ui::Menu());
    kal::uikf::fillMenu (menu, *shown, self, @selector (choose:), items, true);
}
- (BOOL) menuHasKeyEquivalent: (NSMenu*) menu forEvent: (NSEvent*) event target: (id*) target action: (SEL*) action
{
    return NO;   // Kalibre's own keys take them
}
- (void) choose: (NSMenuItem*) item
{
    if (item.tag < 0 || item.tag >= (NSInteger) items.size()) return;
    if (auto action = items[(size_t) item.tag]->action) kf::messages::post (action);
}
@end

namespace kal::uikf
{
namespace
{
NSMutableArray* menuBarMenus = nil;   // the delegates (an NSMenu holds its delegate weakly)
std::shared_ptr<kf::ui::Menu> appShown;
KalibreMenuBarMenu* appTarget = nil;

NSMenuItem* standard (NSMenu* menu, NSString* title, SEL action, NSString* key, NSEventModifierFlags mods = NSEventModifierFlagCommand)
{
    NSMenuItem* i = [[NSMenuItem alloc] initWithTitle: title action: action keyEquivalent: key];
    i.keyEquivalentModifierMask = mods;
    i.target = NSApp;
    [menu addItem: i];
    return i;
}
} // namespace

void setMacMenuBar (const MacMenuBar* bar)
{
    // JUCE makes its own menu bar the first time it's asked for one, and puts it up:
    // as it finishes starting, after Kalibre's initialise has put Kalibre's up, which
    // it took the place of (Build 890). Made first here, so it's never new after.
    if (juce::JUCEApplicationBase::isStandaloneApp() && juce::JUCEApplicationBase::getInstance() != nullptr
        && juce::MenuBarModel::getMacMainMenu() == nullptr)
        juce::MenuBarModel::setMacMainMenu (nullptr);
    [NSApplication sharedApplication];   // made if not yet (a test run alone), as a running app has

    NSMenu* main = [[NSMenu alloc] initWithTitle: @"Main"];
    menuBarMenus = [NSMutableArray array];

    // The app's own menu: Kalibre's items (About Kalibre, the settings), then the Mac's.
    NSString* app = NSProcessInfo.processInfo.processName;
    NSMenu* appMenu = [[NSMenu alloc] initWithTitle: app];
    appTarget = [[KalibreMenuBarMenu alloc] init];
    [menuBarMenus addObject: appTarget];
    if (bar != nullptr && ! bar->app.isEmpty())
    {
        appShown = std::make_shared<kf::ui::Menu> (bar->app);
        fillMenu (appMenu, *appShown, appTarget, @selector (choose:), appTarget->items, false);
        [appMenu addItem: [NSMenuItem separatorItem]];
    }
    NSMenuItem* services = [[NSMenuItem alloc] initWithTitle: @"Services" action: nil keyEquivalent: @""];
    NSMenu* servicesMenu = [[NSMenu alloc] initWithTitle: @"Services"];
    services.submenu = servicesMenu;
    [appMenu addItem: services];
    NSApp.servicesMenu = servicesMenu;
    [appMenu addItem: [NSMenuItem separatorItem]];
    standard (appMenu, [@"Hide " stringByAppendingString: app], @selector (hide:), @"h");
    standard (appMenu, @"Hide Others", @selector (hideOtherApplications:), @"h", NSEventModifierFlagCommand | NSEventModifierFlagOption);
    standard (appMenu, @"Show All", @selector (unhideAllApplications:), @"");
    [appMenu addItem: [NSMenuItem separatorItem]];
    standard (appMenu, [@"Quit " stringByAppendingString: app], @selector (terminate:), @"q");
    NSMenuItem* appItem = [[NSMenuItem alloc] initWithTitle: app action: nil keyEquivalent: @""];
    appItem.submenu = appMenu;
    [main addItem: appItem];

    // Kalibre's menus, each made as it opens.
    if (bar != nullptr && bar->names)
    {
        const auto names = bar->names();
        for (int index = 0; index < (int) names.size(); ++index)
        {
            KalibreMenuBarMenu* d = [[KalibreMenuBarMenu alloc] init];
            d->source = [menuFor = bar->menu, index] { return menuFor ? menuFor (index) : kf::ui::Menu(); };
            [menuBarMenus addObject: d];
            NSMenu* m = [[NSMenu alloc] initWithTitle: ns (names[(size_t) index])];
            m.delegate = d;
            NSMenuItem* top = [[NSMenuItem alloc] initWithTitle: ns (names[(size_t) index]) action: nil keyEquivalent: @""];
            top.submenu = m;
            [main addItem: top];
        }
    }
    NSApp.mainMenu = main;
}

std::vector<kf::String> describeMacMenuBar()
{
    std::vector<kf::String> out;
    NSMenu* main = NSApp.mainMenu;
    for (NSInteger t = 0; t < main.numberOfItems; ++t)
    {
        NSMenuItem* top = [main itemAtIndex: t];
        NSMenu* m = top.submenu;
        if (m == nil) continue;
        KalibreMenuBarMenu* d = t == 0 ? appTarget : (KalibreMenuBarMenu*) m.delegate;
        if (t > 0 && d != nil) [d menuNeedsUpdate: m];   // as when it opens
        const kf::String name (top.title.UTF8String);
        for (auto& line : describeNSMenu (m, d != nil ? d->items : std::vector<const kf::ui::Menu::Item*>()))
            out.push_back (name + " > " + line);
    }
    return out;
}

bool chooseInMacMenuBar (const kf::String& menu, const kf::String& item)
{
    NSMenu* main = NSApp.mainMenu;
    for (NSMenuItem* top in main.itemArray)
    {
        if (kf::String (top.title.UTF8String) != menu || top.submenu == nil) continue;
        if (auto* d = (KalibreMenuBarMenu*) top.submenu.delegate) [d menuNeedsUpdate: top.submenu];
        const NSInteger i = [top.submenu indexOfItemWithTitle: ns (item)];
        if (i < 0) return false;
        [top.submenu performActionForItemAtIndex: i];
        return true;
    }
    return false;
}
} // namespace kal::uikf

namespace kal::uikf
{
kf::String macAppName() { return kf::String (NSProcessInfo.processInfo.processName.UTF8String); }
}
