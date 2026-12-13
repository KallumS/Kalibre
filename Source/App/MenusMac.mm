// The Mac's own menus for Kalibre's (stage 5b, layer 3, decision 0197), when
// KALIBRE_OWN_MENUS=on: a kf::ui::Menu made an NSMenu, shown where JUCE's
// PopupMenu would have been, its chosen item's action done after it has gone,
// as JUCE does. Built with ARC.

#include "UiJuce.h"

#import <AppKit/AppKit.h>

#include <memory>
#include <optional>
#include <vector>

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

NSMenu* build (const kf::ui::Menu& menu, KalibreMenuTarget* target, std::vector<const kf::ui::Menu::Item*>& items)
{
    NSMenu* m = [[NSMenu alloc] initWithTitle: @""];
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
        if (item.keys.isNotEmpty()) setKeys (i, item.keys);
        if (item.sub != nullptr) i.submenu = build (*item.sub, target, items);
        else
        {
            i.target = target;
            i.action = @selector (choose:);
            i.tag = (NSInteger) items.size();
            items.push_back (&item);
        }
        [m addItem: i];
    }
    return m;
}
} // namespace

// The menu open now, for tests to choose in (chooseInMacMenu).
static __weak NSMenu* openMenu = nil;

void showMacMenu (const kf::ui::Menu& menu, std::optional<juce::Rectangle<int>> screenArea, Answer answer)
{
    // After the call that asked for it, as JUCE's showMenuAsync is: the caller finishes first.
    auto held = std::make_shared<kf::ui::Menu> (menu);
    juce::MessageManager::callAsync ([held, screenArea, answer = std::move (answer)]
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
        [m popUpMenuPositioningItem: nil atLocation: at inView: nil];
        openMenu = nil;
        const auto* chosen = target.chosen >= 0 && target.chosen < (NSInteger) items.size() ? items[(size_t) target.chosen] : nullptr;
        // As JUCE's: the item's action, then the answer, each after the menu has gone.
        if (chosen != nullptr && chosen->action) juce::MessageManager::callAsync (chosen->action);
        if (answer) juce::MessageManager::callAsync ([answer, id = chosen != nullptr ? chosen->id : 0] { answer (id); });
    });
}

// What the NSMenu holds, written as kf::ui::Menu::describe writes the menu (tests).
std::vector<kf::String> describeMacMenu (const kf::ui::Menu& menu)
{
    KalibreMenuTarget* target = [[KalibreMenuTarget alloc] init];
    std::vector<const kf::ui::Menu::Item*> items;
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
    walk (build (menu, target, items), {});
    return out;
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
} // namespace kal::uikf
