/*
    kf::ui::MacWindow - see WindowMac.h. A flipped view; the wheel's sizes (precise deltas * 0.5 / 256, a
    wheel's notches * 10 / 256); keys by their characters ignoring modifiers,
    letters in capitals; the system's typing first when a text box has the
    keys and no Command or Ctrl is held, the key itself to the views only if
    the system didn't type it; what's being composed typed in and chosen,
    underlined, until it's done.
*/

#include "WindowMac.h"
#include "DrawMac.h"
#include "Controls.h"
#include "Messages.h"

#import <AppKit/AppKit.h>

#include <algorithm>
#include <map>
#include <cmath>

using namespace kf;
using namespace kf::ui;

namespace
{
MacWindow::MenuShower& menuShower()
{
    static MacWindow::MenuShower shower;
    return shower;
}

float mainScreenHeight()
{
    NSArray<NSScreen*>* screens = [NSScreen screens];
    return screens.count > 0 ? (float) screens[0].frame.size.height : 0.0f;
}

Modifiers keysOf (NSEventModifierFlags f)
{
    int m = 0;
    if (f & NSEventModifierFlagShift) m |= Modifiers::shift;
    if (f & NSEventModifierFlagControl) m |= Modifiers::ctrl;
    if (f & NSEventModifierFlagOption) m |= Modifiers::alt;
    if (f & NSEventModifierFlagCommand) m |= Modifiers::command;
    return Modifiers (m);
}

int buttonsOf (NSUInteger pressed)
{
    int m = 0;
    if (pressed & 1) m |= Modifiers::leftButton;
    if (pressed & 2) m |= Modifiers::rightButton;
    if (pressed & 4) m |= Modifiers::middleButton;
    return m;
}

// A key as Kalibre's codes have it, from the Mac's characters (the key's own, ignoring modifiers).
Key keyOf (NSEvent* ev)
{
    NSString* plain = [ev charactersIgnoringModifiers];
    NSString* typed = [ev characters];
    const unichar c = plain.length > 0 ? [plain characterAtIndex: 0] : 0;
    const unichar t = typed.length > 0 ? [typed characterAtIndex: 0] : 0;
    auto mods = keysOf ([ev modifierFlags]);
    const bool pad = ([ev modifierFlags] & NSEventModifierFlagNumericPad) != 0;
    int code = c;
    char32_t character = (t >= 0x20 && t < 0xF700 && t != 0x7f) ? (char32_t) t : 0;
    switch (c)
    {
        case NSUpArrowFunctionKey: code = Key::up; character = 0; break;
        case NSDownArrowFunctionKey: code = Key::down; character = 0; break;
        case NSLeftArrowFunctionKey: code = Key::left; character = 0; break;
        case NSRightArrowFunctionKey: code = Key::right; character = 0; break;
        case NSPageUpFunctionKey: code = Key::pageUp; character = 0; break;
        case NSPageDownFunctionKey: code = Key::pageDown; character = 0; break;
        case NSHomeFunctionKey: code = Key::home; character = 0; break;
        case NSEndFunctionKey: code = Key::end; character = 0; break;
        case NSDeleteFunctionKey: code = Key::deleteForward; character = 0; break;
        case NSInsertFunctionKey: code = Key::insert; character = 0; break;
        case 0x7f: case 0x08: code = Key::backspace; character = 0; break;
        case 0x03: case 0x0d: code = Key::enter; character = 0; break;
        case 0x19: code = Key::tab; character = 0; mods = Modifiers (mods.flags | Modifiers::shift); break;   // Shift-Tab
        case 0x09: code = Key::tab; character = 0; break;
        case 0x1b: code = Key::escape; character = 0; break;
        default:
            if (c >= NSF1FunctionKey && c <= NSF35FunctionKey) { code = Key::F1 + (c - NSF1FunctionKey); character = 0; }
            else if (c >= 'a' && c <= 'z') code = c - 'a' + 'A';
            break;
    }
    if (pad && c >= '0' && c <= '9') code = Key::numberPad0 + (c - '0');
    return Key (code, mods, character);
}

// The Mac's diagonal resizing pointer, which AppKit doesn't name before macOS 15:
// HIServices' own picture for the corner; the arrow if it's not there.
NSCursor* cornerCursor()
{
    static NSCursor* made = []() -> NSCursor*
    {
        NSString* folder = @"/System/Library/Frameworks/ApplicationServices.framework/Versions/A/Frameworks/HIServices.framework/Versions/A/Resources/cursors/resizenorthwestsoutheast";
        NSImage* original = [[NSImage alloc] initByReferencingFile: [folder stringByAppendingString: @"/cursor.pdf"]];
        if (original == nil || ! [original isValid]) return nil;
        const NSSize size = [original size];
        NSImage* image = [[NSImage alloc] initWithSize: size];
        for (int scale = 1; scale <= 4; ++scale)
        {
            NSAffineTransform* t = [NSAffineTransform transform];
            [t scaleBy: (CGFloat) scale];
            CGImageRef raster = [original CGImageForProposedRect: nil context: nil hints: @{ NSImageHintCTM: t }];
            if (raster == nullptr) return nil;
            NSBitmapImageRep* rep = [[NSBitmapImageRep alloc] initWithCGImage: raster];
            [rep setSize: size];
            [image addRepresentation: rep];
        }
        NSDictionary* info = [NSDictionary dictionaryWithContentsOfFile: [folder stringByAppendingString: @"/info.plist"]];
        const CGFloat hotX = [[info valueForKey: @"hotx"] doubleValue], hotY = [[info valueForKey: @"hoty"] doubleValue];
        return [[NSCursor alloc] initWithImage: image hotSpot: NSMakePoint (hotX, hotY)];
    }();
    return made != nil ? made : [NSCursor arrowCursor];
}

NSCursor* cursorFor (const Cursor& c)
{
    using K = Cursor::Kind;
    switch (c.kind)
    {
        case K::crosshair: return [NSCursor crosshairCursor];
        case K::draggingHand: return [NSCursor closedHandCursor];
        case K::iBeam: return [NSCursor IBeamCursor];
        case K::leftRightResize: return [NSCursor resizeLeftRightCursor];
        case K::upDownResize: return [NSCursor resizeUpDownCursor];
        case K::bottomRightCornerResize: return cornerCursor();
        case K::pointingHand: return [NSCursor pointingHandCursor];
        case K::picture:
        {
            if (c.picture == nullptr) break;
            const auto& p = *c.picture;
            NSBitmapImageRep* rep = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes: nullptr pixelsWide: p.width pixelsHigh: p.height
                                                                         bitsPerSample: 8 samplesPerPixel: 4 hasAlpha: YES isPlanar: NO
                                                                        colorSpaceName: NSDeviceRGBColorSpace
                                                                          bitmapFormat: NSBitmapFormatAlphaFirst
                                                                           bytesPerRow: p.width * 4 bitsPerPixel: 32];
            auto* bytes = [rep bitmapData];
            for (int i = 0; i < p.width * p.height; ++i)
            {
                const auto px = p.argb[(size_t) i];   // premultiplied ARGB, as the rep keeps it
                bytes[i * 4 + 0] = (unsigned char) (px >> 24);
                bytes[i * 4 + 1] = (unsigned char) (px >> 16);
                bytes[i * 4 + 2] = (unsigned char) (px >> 8);
                bytes[i * 4 + 3] = (unsigned char) px;
            }
            NSImage* image = [[NSImage alloc] initWithSize: NSMakeSize (p.width / p.scale, p.height / p.scale)];
            [image addRepresentation: rep];
            return [[NSCursor alloc] initWithImage: image hotSpot: NSMakePoint (p.hotX, p.hotY)];
        }
        case K::normal: break;
    }
    return [NSCursor arrowCursor];
}
} // namespace

// ---- the view ----

@interface KalibreOwnView : NSView <NSTextInputClient>
{
@public
    MacWindow* owner;
    BOOL typedBySystem;     // the key being handled was typed by the system's input
    NSRange composing;      // what's being composed, in the text box's characters
    NSTrackingArea* tracking;
}
@end

@interface KalibreOwnWindowDelegate : NSObject <NSWindowDelegate>
{
@public
    MacWindow* owner;
}
@end

// The tip: the look's, drawn by the Mac's own drawing.
@interface KalibreTipView : NSView
{
@public
    kf::String words;
}
@end

@implementation KalibreTipView
- (BOOL) isFlipped { return YES; }
- (BOOL) isOpaque { return NO; }
- (void) drawRect: (NSRect) dirty
{
    (void) dirty;
    auto* look = kf::ui::look();
    if (look == nullptr) return;
    draw::MacCanvas canvas ([[NSGraphicsContext currentContext] CGContext]);
    const NSRect b = [self bounds];
    look->drawTip (canvas, words, { 0, 0, (float) b.size.width, (float) b.size.height });
}
@end

// A view as the Mac's screen reader finds it, from the view's own answers (its
// role, title, description, help, value, actions), as VoiceOver has always heard
// Kalibre's views.
@interface KalibreOwnElement : NSAccessibilityElement
{
@public
    kf::ui::View* view;
    MacWindow* owner;
}
@end

namespace
{
using kf::ui::Role;

bool checkable (const View& v) { return v.tickState() >= 0; }
TextInput* textOf (const View& v) { return dynamic_cast<TextInput*> (const_cast<View*> (&v)); }

// The view's role, then the Mac's for it (a read-only text box is static text).
NSAccessibilityRole roleOf (const View& v)
{
    if (auto* t = textOf (v); t != nullptr && t->readOnly()) return NSAccessibilityStaticTextRole;
    switch (v.role())
    {
        case Role::window: case Role::dialog: case Role::menu: return NSAccessibilityWindowRole;
        case Role::none: case Role::group: return NSAccessibilityGroupRole;
        case Role::label: case Role::text: return NSAccessibilityStaticTextRole;
        case Role::tree: case Role::list: case Role::table: return NSAccessibilityOutlineRole;
        case Role::listItem: case Role::treeItem: return NSAccessibilityRowRole;
        case Role::button: return NSAccessibilityButtonRole;
        case Role::toggle: return NSAccessibilityCheckBoxRole;
        case Role::radio: return NSAccessibilityRadioButtonRole;
        case Role::comboBox: return NSAccessibilityPopUpButtonRole;
        case Role::image: return NSAccessibilityImageRole;
        case Role::slider: return NSAccessibilitySliderRole;
        case Role::textBox: return NSAccessibilityTextAreaRole;
        case Role::menuItem: return NSAccessibilityMenuItemRole;
        case Role::scrollBar: return NSAccessibilityScrollBarRole;
    }
    return NSAccessibilityUnknownRole;
}

NSString* ns (const kf::String& s) { return [NSString stringWithUTF8String: s.toRawUTF8()] ?: @""; }

bool editableText (const View& v)
{
    auto* t = textOf (v);
    return t != nullptr && ! t->readOnly() && v.role() == Role::textBox;
}

// Its value: a tick box's state, else a text box's words (stars if hidden); none for a
// list or what can be chosen in one; else its spoken value, else its number's words.
id valueOf (const View& v)
{
    if (checkable (v))
    {
        const bool on = v.tickState() > 0;
        if (v.role() == Role::toggle || v.role() == Role::radio) return on ? @YES : @NO;
        return on ? @"On" : @"Off";
    }
    if (auto* t = textOf (v))
    {
        const int n = t->characterCount();
        if (t->hidesText()) return [@"" stringByPaddingToLength: (NSUInteger) n withString: @"*" startingAtIndex: 0];
        return ns (t->textIn ({ 0, n }));
    }
    if (v.listRowCount() >= 0 || v.chosenState() >= 0) return nil;
    if (auto words = v.spokenValue()) return ns (*words);
    if (auto n = v.number()) return ns (n->text);
    return nil;
}

bool hasValue (const View& v)
{
    return checkable (v) || textOf (v) != nullptr || (v.listRowCount() < 0 && v.chosenState() < 0 && (v.spokenValue() || v.number()));
}

bool pressable (const View& v)
{
    const auto r = v.role();
    return r == Role::button || r == Role::toggle || r == Role::radio || r == Role::menuItem || r == Role::listItem
        || r == Role::treeItem || r == Role::comboBox;
}
bool togglable (const View& v) { return v.tickState() >= 0 || v.chosenState() >= 0; }
bool ranged (const View& v)
{
    if (v.listRowCount() >= 0 || v.chosenState() >= 0 || v.spokenValue() || textOf (v) != nullptr) return false;
    const auto n = v.number();
    return n && n->minimum < n->maximum;
}
} // namespace

@implementation KalibreOwnElement

- (BOOL) isAccessibilityElement { return view != nullptr && view->role() != Role::window; }
- (BOOL) isAccessibilityEnabled { return view != nullptr && view->isEnabled(); }
- (NSAccessibilityRole) accessibilityRole { return view != nullptr ? roleOf (*view) : nil; }
- (NSAccessibilitySubrole) accessibilitySubrole
{
    if (view == nullptr) return nil;
    if (auto* t = textOf (*view); t != nullptr && t->hidesText()) return NSAccessibilitySecureTextFieldSubrole;
    switch (view->role())
    {
        case Role::window: return NSAccessibilityStandardWindowSubrole;
        case Role::dialog: return NSAccessibilityDialogSubrole;
        case Role::toggle: return NSAccessibilityToggleSubrole;
        case Role::listItem: case Role::treeItem: return NSAccessibilityOutlineRowSubrole;
        default: return NSAccessibilityUnknownRole;
    }
}
- (NSString*) accessibilityLabel { return view != nullptr ? ns (view->description()) : nil; }
- (NSString*) accessibilityTitle
{
    if (view == nullptr) return nil;
    NSString* t = ns (view->heardTitle());
    return [[self accessibilityValue] isEqual: t] ? @"" : t;
}
- (NSString*) accessibilityHelp { return view != nullptr ? ns (view->heardHelp()) : nil; }
- (id) accessibilityValue { return view != nullptr ? valueOf (*view) : nil; }
- (void) setAccessibilityValue: (id) value
{
    if (view == nullptr || ! [value isKindOfClass: [NSString class]]) return;
    const kf::String s ([(NSString*) value UTF8String]);
    if (editableText (*view)) { textOf (*view)->setAllText (s); return; }
    if (view->number() && ! view->spokenValue()) view->setNumberText (s);
}
- (id) accessibilityParent { return owner != nullptr ? NSAccessibilityUnignoredAncestor ((__bridge id) owner->nsView()) : nil; }
- (NSArray*) accessibilityChildren { return @[]; }
- (id) accessibilityWindow { return owner != nullptr ? (__bridge id) owner->nsWindow() : nil; }
- (id) accessibilityTopLevelUIElement { return [self accessibilityWindow]; }
- (NSRect) accessibilityFrame
{
    if (view == nullptr || owner == nullptr) return NSZeroRect;
    const auto a = owner->window().areaOf (*view);
    NSView* host = (__bridge NSView*) owner->nsView();
    return [[host window] convertRectToScreen: [host convertRect: NSMakeRect (a.x, a.y, a.w, a.h) toView: nil]];
}
- (BOOL) isAccessibilityFocused { return view != nullptr && owner != nullptr && owner->window().focused() == view; }
- (void) setAccessibilityFocused: (BOOL) focused
{
    if (view == nullptr) return;
    if (focused) { view->focusAction(); if (view != nullptr) view->grabKeyboardFocus(); }
    else view->giveAwayKeyboardFocus();
}
- (BOOL) accessibilityPerformPress
{
    if (view == nullptr) return NO;
    if (checkable (*view) && togglable (*view) && view->toggle()) return YES;
    return pressable (*view) && view->activate();
}
- (BOOL) accessibilityPerformShowMenu { return view != nullptr && view->role() == Role::comboBox && view->activate(); }
- (BOOL) step: (double) sign
{
    if (view == nullptr || ! ranged (*view)) return NO;
    const auto n = *view->number();
    view->setNumber (std::clamp (n.value + sign * n.step, n.minimum, n.maximum));
    return YES;
}
- (BOOL) accessibilityPerformIncrement { return [self step: 1]; }
- (BOOL) accessibilityPerformDecrement { return [self step: -1]; }
- (BOOL) isAccessibilityExpanded { return view != nullptr && view->expandedState() > 0; }

// A text box's words.
- (NSInteger) accessibilityNumberOfCharacters { auto* t = view != nullptr ? textOf (*view) : nullptr; return t != nullptr ? t->characterCount() : 0; }
- (NSRange) accessibilitySelectedTextRange
{
    auto* t = view != nullptr ? textOf (*view) : nullptr;
    if (t == nullptr) return NSMakeRange (0, 0);
    const auto r = t->chosenText();
    return r.isEmpty() ? NSMakeRange ((NSUInteger) t->caretIndex(), 0) : NSMakeRange ((NSUInteger) r.start, (NSUInteger) r.length());
}
- (void) setAccessibilitySelectedTextRange: (NSRange) r
{
    if (auto* t = view != nullptr ? textOf (*view) : nullptr) t->chooseText ({ (int) r.location, (int) (r.location + r.length) });
}
- (NSString*) accessibilityStringForRange: (NSRange) r
{
    auto* t = view != nullptr ? textOf (*view) : nullptr;
    if (t == nullptr) return nil;
    if (t->hidesText()) return [@"" stringByPaddingToLength: r.length withString: @"*" startingAtIndex: 0];
    return ns (t->textIn ({ (int) r.location, (int) (r.location + r.length) }));
}
- (NSString*) accessibilitySelectedText { return [self accessibilityStringForRange: [self accessibilitySelectedTextRange]]; }
- (NSInteger) accessibilityInsertionPointLineNumber { return 0; }

// A list's rows: each row's element while it's on screen, a stand-in
// "Offscreen Row" otherwise; those chosen; one column. A row finds no list above
// it (a screen reader's tree is one list), so each says it's row 0.
- (NSInteger) accessibilityRowCount { return view != nullptr ? std::max (0, view->listRowCount()) : 0; }
- (NSInteger) accessibilityColumnCount { return view != nullptr && view->listRowCount() >= 0 ? 1 : 0; }
- (NSArray*) accessibilityRows
{
    if (view == nullptr || owner == nullptr || view->listRowCount() < 0) return nil;
    NSMutableArray* rows = [NSMutableArray array];
    for (int row = 0, n = view->listRowCount(); row < n; ++row)
    {
        if (auto* r = view->listRowView (row)) [rows addObject: (__bridge id) owner->accessibilityElementFor (*r)];
        else [rows addObject: [NSAccessibilityElement accessibilityElementWithRole: NSAccessibilityRowRole frame: NSZeroRect
                                                                           label: @"Offscreen Row" parent: self]];
    }
    return rows;
}
- (NSArray*) accessibilitySelectedRows
{
    NSMutableArray* chosen = [NSMutableArray array];
    for (id r in [self accessibilityRows])
        if ([r isKindOfClass: [KalibreOwnElement class]] && ((KalibreOwnElement*) r)->view != nullptr && ((KalibreOwnElement*) r)->view->chosenState() > 0)
            [chosen addObject: r];
    return chosen;
}
- (void) setAccessibilitySelectedRows: (NSArray*) chosen
{
    for (id r in [self accessibilityRows])
        if ([r isKindOfClass: [KalibreOwnElement class]])
            if (auto* v = ((KalibreOwnElement*) r)->view; v != nullptr && v->chosenState() >= 0 && (v->chosenState() > 0) != (bool) [chosen containsObject: r])
                v->toggle();
}
- (id) accessibilityHeader { return nil; }
- (NSInteger) accessibilityIndex { return 0; }
- (NSRange) accessibilityRowIndexRange { return NSMakeRange (NSNotFound, 0); }
- (NSRange) accessibilityColumnIndexRange { return NSMakeRange (NSNotFound, 0); }
- (NSInteger) accessibilityDisclosureLevel { return 0; }

- (BOOL) isAccessibilitySelectorAllowed: (SEL) selector
{
    if (view == nullptr) return NO;
    const auto& v = *view;
    for (SEL table : { @selector (accessibilityRowCount), @selector (accessibilityRows), @selector (accessibilitySelectedRows),
                       @selector (accessibilityColumnCount), @selector (accessibilityHeader) })
        if (selector == table) return v.listRowCount() >= 0;
    for (SEL cell : { @selector (accessibilityRowIndexRange), @selector (accessibilityColumnIndexRange), @selector (accessibilityIndex),
                      @selector (accessibilityDisclosureLevel) })
        if (selector == cell) return v.chosenState() >= 0;
    if (selector == @selector (accessibilityValue)) return hasValue (v);
    if (selector == @selector (setAccessibilityValue:)) return editableText (v) || (v.number() && ! v.spokenValue() && v.listRowCount() < 0 && v.chosenState() < 0 && ! textOf (v));
    if (selector == @selector (accessibilityPerformIncrement) || selector == @selector (accessibilityPerformDecrement)) return ranged (v);
    if (selector == @selector (accessibilityPerformPress)) return (checkable (v) && togglable (v)) || pressable (v);
    if (selector == @selector (accessibilityPerformShowMenu)) return v.role() == Role::comboBox;
    if (selector == @selector (isAccessibilityExpanded)) return v.expandedState() >= 0;
    for (SEL text : { @selector (accessibilityNumberOfCharacters), @selector (accessibilitySelectedTextRange), @selector (setAccessibilitySelectedTextRange:),
                      @selector (accessibilityStringForRange:), @selector (accessibilitySelectedText), @selector (accessibilityInsertionPointLineNumber) })
        if (selector == text) return textOf (v) != nullptr;
    return [super isAccessibilitySelectorAllowed: selector];
}
@end

struct MacWindow::Native
{
    std::map<const View*, KalibreOwnElement*> elements;
    NSPanel* tip = nil;
    NSWindow* window = nil;
    KalibreOwnView* view = nil;
    KalibreOwnWindowDelegate* delegate = nil;
    NSTimer* frames = nil;
    NSCursor* cursor = nil;
};

namespace
{
Window& ownOf (KalibreOwnView* v) { return v->owner->window(); }

draw::Point pointOf (KalibreOwnView* v, NSEvent* ev)
{
    const NSPoint p = [v convertPoint: [ev locationInWindow] fromView: nil];
    return { (float) p.x, (float) p.y };
}

Modifiers modsOf (NSEvent* ev, bool withButtons)
{
    auto m = keysOf ([ev modifierFlags]);
    if (withButtons) m = Modifiers (m.flags | buttonsOf ([NSEvent pressedMouseButtons]));
    return m;
}
} // namespace

@implementation KalibreOwnView

- (BOOL) isFlipped { return YES; }
- (BOOL) acceptsFirstResponder { return YES; }

// A screen reader's way in: every heard view, in the window's order for them (heardInOrder).
- (BOOL) isAccessibilityElement { return NO; }
- (NSArray*) accessibilityChildren
{
    if (owner == nullptr) return @[];
    NSMutableArray* all = [NSMutableArray array];
    for (auto* v : owner->window().heardInOrder())
        [all addObject: (__bridge id) owner->accessibilityElementFor (*v)];
    return all;
}
- (id) accessibilityFocusedUIElement
{
    if (owner == nullptr) return nil;
    for (auto* v = owner->window().focused(); v != nullptr; v = v->parent())
        if (Window::isHeard (*v)) return (__bridge id) owner->accessibilityElementFor (*v);
    return self;
}
- (id) accessibilityHitTest: (NSPoint) screen
{
    if (owner == nullptr) return self;
    const NSPoint inView = [self convertPoint: [[self window] convertPointFromScreen: screen] fromView: nil];
    for (auto* v = owner->window().viewAt ({ (float) inView.x, (float) inView.y }); v != nullptr; v = v->parent())
        if (Window::isHeard (*v)) return (__bridge id) owner->accessibilityElementFor (*v);
    return self;
}
- (BOOL) acceptsFirstMouse: (NSEvent*) ev { (void) ev; return YES; }
- (BOOL) isOpaque { return NO; }

- (void) drawRect: (NSRect) dirty
{
    if (owner == nullptr) return;
    CGContextRef c = [[NSGraphicsContext currentContext] CGContext];
    draw::MacCanvas canvas (c);
    // Each part asked for by itself: AppKit's one rectangle round them all is the whole window
    // when its top and its bottom change (UAT 23 December). Each cut to its own, or what's
    // see-through in the others would be drawn twice.
    const NSRect* parts = nullptr;
    NSInteger count = 0;
    [self getRectsBeingDrawn: &parts count: &count];
    const auto part = [&] (NSRect r) { ownOf (self).paint (canvas, { (float) r.origin.x, (float) r.origin.y, (float) r.size.width, (float) r.size.height }); };
    if (count <= 1 || count > 16) { part (dirty); return; }
    for (NSInteger i = 0; i < count; ++i)
    {
        CGContextSaveGState (c);
        CGContextClipToRect (c, NSRectToCGRect (parts[i]));
        part (parts[i]);
        CGContextRestoreGState (c);
    }
}

- (void) updateTrackingAreas
{
    if (tracking != nil) [self removeTrackingArea: tracking];
    tracking = [[NSTrackingArea alloc] initWithRect: NSZeroRect
                                            options: NSTrackingMouseMoved | NSTrackingMouseEnteredAndExited | NSTrackingActiveAlways
                                                     | NSTrackingInVisibleRect | NSTrackingCursorUpdate
                                              owner: self userInfo: nil];
    [self addTrackingArea: tracking];
    [super updateTrackingAreas];
}

- (void) setFrameSize: (NSSize) size
{
    [super setFrameSize: size];
    if (owner != nullptr) ownOf (self).setSize ((float) size.width, (float) size.height);
}

// The mouse. Each event asks first whether Kalibre's window is still there: AppKit
// keeps the view a moment longer, and an event already on its way (the pointer
// entering, as a question's window closed) still comes to it.
- (void) mouseMoved: (NSEvent*) ev { if (owner != nullptr) ownOf (self).mouseMove (pointOf (self, ev), modsOf (ev, false), [ev timestamp]); }
- (void) mouseEntered: (NSEvent*) ev { if (owner != nullptr) ownOf (self).mouseMove (pointOf (self, ev), modsOf (ev, false), [ev timestamp]); }
- (void) mouseExited: (NSEvent*) ev { if (owner != nullptr) ownOf (self).mouseLeft ([ev timestamp]); }
- (void) down: (NSEvent*) ev button: (int) b
{
    if (owner == nullptr) return;
    ownOf (self).mouseDown (pointOf (self, ev), Modifiers (keysOf ([ev modifierFlags]).flags | b), [ev timestamp]);
}
- (void) mouseDown: (NSEvent*) ev { [self down: ev button: Modifiers::leftButton]; }
- (void) rightMouseDown: (NSEvent*) ev { [self down: ev button: Modifiers::rightButton]; }
- (void) otherMouseDown: (NSEvent*) ev { [self down: ev button: Modifiers::middleButton]; }
- (void) dragged: (NSEvent*) ev
{
    if (owner == nullptr) return;
    auto& w = ownOf (self);
    w.mouseDrag (pointOf (self, ev), Modifiers (keysOf ([ev modifierFlags]).flags | buttonsOf ([NSEvent pressedMouseButtons])), [ev timestamp]);
}
- (void) mouseDragged: (NSEvent*) ev { [self dragged: ev]; }
- (void) rightMouseDragged: (NSEvent*) ev { [self dragged: ev]; }
- (void) otherMouseDragged: (NSEvent*) ev { [self dragged: ev]; }
- (void) up: (NSEvent*) ev
{
    if (owner == nullptr) return;
    ownOf (self).mouseUp (pointOf (self, ev), keysOf ([ev modifierFlags]), [ev timestamp]);
}
- (void) mouseUp: (NSEvent*) ev { [self up: ev]; }
- (void) rightMouseUp: (NSEvent*) ev { [self up: ev]; }
- (void) otherMouseUp: (NSEvent*) ev { [self up: ev]; }

- (void) scrollWheel: (NSEvent*) ev
{
    if (owner == nullptr) return;
    Wheel w;
    if ([ev hasPreciseScrollingDeltas])
    {
        w.deltaX = 0.5f / 256.0f * (float) [ev scrollingDeltaX];
        w.deltaY = 0.5f / 256.0f * (float) [ev scrollingDeltaY];
        w.smooth = true;
    }
    else
    {
        w.deltaX = 10.0f / 256.0f * (float) [ev deltaX];
        w.deltaY = 10.0f / 256.0f * (float) [ev deltaY];
    }
    w.reversed = [ev isDirectionInvertedFromDevice];
    w.inertial = [ev momentumPhase] != NSEventPhaseNone;
    ownOf (self).wheel (pointOf (self, ev), w, modsOf (ev, false), [ev timestamp]);
}

- (void) magnifyWithEvent: (NSEvent*) ev
{
    if (owner == nullptr) return;
    ownOf (self).magnify (pointOf (self, ev), 1.0f + (float) [ev magnification], modsOf (ev, false), [ev timestamp]);
}

- (void) cursorUpdate: (NSEvent*) ev
{
    (void) ev;
    if (owner != nullptr) owner->cursorChanged (ownOf (self).underMouse() != nullptr ? ownOf (self).underMouse()->getMouseCursor() : Cursor {});
}

// The keys: the system's typing first for a text box (unless it's a command), then the views.
- (void) keyDown: (NSEvent*) ev
{
    if (owner == nullptr) { [super keyDown: ev]; return; }
    auto& w = ownOf (self);
    const auto flags = [ev modifierFlags];
    // Noted as held, then told (the key's own call comes after).
    const auto held = keyOf (ev);
    kf::ui::noteKeyHeld (held.code(), true, keysOf (flags));
    w.keyState (true);
    if (w.typingTarget() != nullptr && ! (flags & (NSEventModifierFlagCommand | NSEventModifierFlagControl)))
    {
        typedBySystem = NO;
        [self interpretKeyEvents: @[ev]];
        if (typedBySystem || composing.length > 0) return;
    }
    if (! w.key (keyOf (ev))) [super keyDown: ev];
}

- (void) keyUp: (NSEvent*) ev
{
    if (owner == nullptr) { [super keyUp: ev]; return; }
    kf::ui::noteKeyHeld (keyOf (ev).code(), false, keysOf ([ev modifierFlags]));
    if (! ownOf (self).keyState (false)) [super keyUp: ev];
}

// A modifier pressed or let go: every key forgotten, and told.
- (void) flagsChanged: (NSEvent*) ev
{
    if (owner == nullptr) { [super flagsChanged: ev]; return; }
    kf::ui::forgetKeysHeld (keysOf ([ev modifierFlags]));
    ownOf (self).keyState (true);
    [super flagsChanged: ev];
}

- (BOOL) performKeyEquivalent: (NSEvent*) ev
{
    // Command keys go to the views (and the app's own keys) before the menu bar's.
    if (owner == nullptr || [[self window] firstResponder] != self) return NO;
    if (([ev modifierFlags] & NSEventModifierFlagCommand) == 0) return NO;
    return ownOf (self).key (keyOf (ev)) ? YES : NO;
}

// NSTextInputClient: the system's typing into the text box with the keys.
- (kf::ui::TextInput*) inputTarget { return owner != nullptr ? ownOf (self).typingTarget() : nullptr; }

- (void) insertText: (id) text replacementRange: (NSRange) replacement
{
    auto* t = [self inputTarget];
    if (t == nullptr) return;
    NSString* s = [text isKindOfClass: [NSAttributedString class]] ? [(NSAttributedString*) text string] : (NSString*) text;
    if (composing.length > 0) t->chooseText ({ (int) composing.location, (int) (composing.location + composing.length) });
    else if (replacement.location != NSNotFound) t->chooseText ({ (int) replacement.location, (int) (replacement.location + replacement.length) });
    t->type (String ([s UTF8String]));
    t->underline ({});
    composing = NSMakeRange (0, 0);
    typedBySystem = YES;
}

- (void) setMarkedText: (id) text selectedRange: (NSRange) chosen replacementRange: (NSRange) replacement
{
    auto* t = [self inputTarget];
    if (t == nullptr) return;
    NSString* s = [text isKindOfClass: [NSAttributedString class]] ? [(NSAttributedString*) text string] : (NSString*) text;
    if (composing.length > 0) t->chooseText ({ (int) composing.location, (int) (composing.location + composing.length) });
    else if (replacement.location != NSNotFound) t->chooseText ({ (int) replacement.location, (int) (replacement.location + replacement.length) });
    const int start = t->chosenText().isEmpty() ? t->caretIndex() : t->chosenText().start;
    t->type (String ([s UTF8String]));
    const int length = (int) [s length];
    composing = NSMakeRange ((NSUInteger) start, (NSUInteger) length);
    // What's composed typed in, chosen as the system asks, underlined.
    t->chooseText ({ start + (int) chosen.location, start + (int) (chosen.location + chosen.length) });
    if (length > 0) t->underline ({ { start, start + length } });
    else { t->underline ({}); composing = NSMakeRange (0, 0); }
    typedBySystem = YES;
}

- (void) unmarkText
{
    if (auto* t = [self inputTarget]) t->underline ({});
    composing = NSMakeRange (0, 0);
}

- (BOOL) hasMarkedText { return composing.length > 0; }
- (NSRange) markedRange { return composing.length > 0 ? composing : NSMakeRange (NSNotFound, 0); }
- (NSRange) selectedRange
{
    auto* t = [self inputTarget];
    if (t == nullptr) return NSMakeRange (NSNotFound, 0);
    const auto r = t->chosenText();
    return r.isEmpty() ? NSMakeRange ((NSUInteger) t->caretIndex(), 0) : NSMakeRange ((NSUInteger) r.start, (NSUInteger) r.length());
}
- (NSArray<NSAttributedStringKey>*) validAttributesForMarkedText { return @[]; }

- (NSAttributedString*) attributedSubstringForProposedRange: (NSRange) range actualRange: (NSRangePointer) actual
{
    auto* t = [self inputTarget];
    if (t == nullptr) return nil;
    const int n = t->characterCount();
    const int a = std::min ((int) range.location, n), b = std::min ((int) (range.location + range.length), n);
    if (actual != nullptr) *actual = NSMakeRange ((NSUInteger) a, (NSUInteger) (b - a));
    const auto words = t->textIn ({ a, b });
    return [[NSAttributedString alloc] initWithString: [NSString stringWithUTF8String: words.toRawUTF8()]];
}

- (NSRect) firstRectForCharacterRange: (NSRange) range actualRange: (NSRangePointer) actual
{
    (void) actual;
    auto* t = [self inputTarget];
    auto* v = owner != nullptr ? ownOf (self).focused() : nullptr;
    if (t == nullptr || v == nullptr) return NSZeroRect;
    const auto r = t->caretArea ((int) range.location);
    const auto at = Window::toWindow (*v, { r.x, r.y });
    const NSRect inView = NSMakeRect (at.x, at.y, std::max (1.0f, r.w), r.h);
    return [[self window] convertRectToScreen: [self convertRect: inView toView: nil]];
}

- (NSUInteger) characterIndexForPoint: (NSPoint) screenPoint
{
    auto* t = [self inputTarget];
    auto* v = owner != nullptr ? ownOf (self).focused() : nullptr;
    if (t == nullptr || v == nullptr) return NSNotFound;
    const NSPoint inWindow = [[self window] convertPointFromScreen: screenPoint];
    const NSPoint inView = [self convertPoint: inWindow fromView: nil];
    const auto local = Window::fromWindow (*v, { (float) inView.x, (float) inView.y });
    return (NSUInteger) t->indexAt (local);
}

- (void) doCommandBySelector: (SEL) selector { (void) selector; }   // the key goes to the views instead

// Files dragged in from the Finder: to the views that take them.
- (std::vector<kf::String>) filesIn: (id<NSDraggingInfo>) sender
{
    std::vector<kf::String> files;
    NSArray* urls = [[sender draggingPasteboard] readObjectsForClasses: @[[NSURL class]]
                                                               options: @{ NSPasteboardURLReadingFileURLsOnlyKey: @YES }];
    for (NSURL* u in urls)
        if ([u isFileURL]) files.push_back (kf::String ([[u path] UTF8String]));
    return files;
}
- (draw::Point) placeOf: (id<NSDraggingInfo>) sender
{
    const NSPoint p = [self convertPoint: [sender draggingLocation] fromView: nil];
    return { (float) std::lround (p.x), (float) std::lround (p.y) };   // whole points
}
- (NSDragOperation) draggingUpdated: (id<NSDraggingInfo>) sender
{
    if (owner == nullptr) return NSDragOperationNone;
    const auto files = [self filesIn: sender];
    if (files.empty()) return NSDragOperationNone;
    return ownOf (self).filesDragMove (files, [self placeOf: sender]) ? NSDragOperationGeneric : NSDragOperationNone;
}
- (NSDragOperation) draggingEntered: (id<NSDraggingInfo>) sender { return [self draggingUpdated: sender]; }
- (void) draggingExited: (id<NSDraggingInfo>) sender
{
    if (owner == nullptr) return;
    const auto files = [self filesIn: sender];
    if (! files.empty()) ownOf (self).filesDragExit (files);
}
- (void) draggingEnded: (id<NSDraggingInfo>) sender { [self draggingExited: sender]; }
- (BOOL) performDragOperation: (id<NSDraggingInfo>) sender
{
    if (owner == nullptr) return NO;
    const auto files = [self filesIn: sender];
    return ! files.empty() && ownOf (self).filesDropped (files, [self placeOf: sender]);
}

@end

// Kalibre's own window: kept to the screen by the Mac's own rule, always (its size
// limits a window of ours keeps itself). Where and when the Mac applies it differs by
// macOS: CI's older one brings a title bar above the screen down and shrinks the
// window to fit, and the settings windows have always been so (0199). Not as 734b36c
// thought.
@interface KalibreOwnNSWindow : NSWindow
@end

@implementation KalibreOwnNSWindow
@end

// A pop-up (Options::popup): no frame, yet it takes the keys.
@interface KalibreOwnPopupWindow : KalibreOwnNSWindow
@end

@implementation KalibreOwnPopupWindow
- (BOOL) canBecomeKeyWindow { return YES; }
- (BOOL) canBecomeMainWindow { return NO; }
@end

// A bare window (Options::bare): a panel that takes the keys but never makes its app active.
@interface KalibreOwnBarePanel : NSPanel
@end

@implementation KalibreOwnBarePanel
- (BOOL) canBecomeKeyWindow { return YES; }
- (BOOL) canBecomeMainWindow { return NO; }
@end

@implementation KalibreOwnWindowDelegate

- (BOOL) windowShouldClose: (NSWindow*) sender
{
    (void) sender;
    if (owner->onClose) owner->onClose(); else owner->hide();
    return NO;
}
- (void) windowDidBecomeKey: (NSNotification*) n { (void) n; owner->window().activeChanged (true); }
- (void) windowDidResignKey: (NSNotification*) n { (void) n; owner->window().activeChanged (false); }

@end

// ---- MacWindow ----

MacWindow::MacWindow (View& content, Options o) : own (content), native (std::make_unique<Native>())
{
    NSWindowStyleMask style = 0;
    if (o.titled) style |= NSWindowStyleMaskTitled;
    if (o.closable) style |= NSWindowStyleMaskClosable;
    if (o.minimisable) style |= NSWindowStyleMaskMiniaturizable;
    if (o.resizable) style |= NSWindowStyleMaskResizable;
    if (! o.titled || o.popup) style = NSWindowStyleMaskBorderless;
    if (o.bare) style = NSWindowStyleMaskBorderless | NSWindowStyleMaskNonactivatingPanel;
    const NSRect frame = NSMakeRect (o.frame.x, mainScreenHeight() - o.frame.y - o.frame.h, o.frame.w, o.frame.h);
    native->window = o.bare ? [[KalibreOwnBarePanel alloc] initWithContentRect: frame styleMask: style backing: NSBackingStoreBuffered defer: NO]
                   : o.popup && o.takesKeys ? [[KalibreOwnPopupWindow alloc] initWithContentRect: frame styleMask: style backing: NSBackingStoreBuffered defer: NO]
                             : [[KalibreOwnNSWindow alloc] initWithContentRect: frame styleMask: style backing: NSBackingStoreBuffered defer: NO];
    [native->window setReleasedWhenClosed: NO];
    [native->window setTitle: [NSString stringWithUTF8String: o.title.toRawUTF8()]];
    [native->window setCollectionBehavior: o.popup ? NSWindowCollectionBehaviorFullScreenAuxiliary | NSWindowCollectionBehaviorTransient
                                                   : NSWindowCollectionBehaviorFullScreenPrimary];
    [native->window setAcceptsMouseMovedEvents: YES];
    if (o.inFront) [native->window setLevel: NSFloatingWindowLevel];
    if (o.popup)
    {
        // A pop-up: over the others, a shadow, not in the Window menu.
        [native->window setLevel: NSPopUpMenuWindowLevel];
        [native->window setHasShadow: YES];
        [native->window setExcludedFromWindowsMenu: YES];
    }
    if (o.bare)
    {
        // As the helper's panel was (0192 layer 3): see-through, no shadow, at the usual level,
        // wherever the other window is (another Space, full screen).
        auto* panel = (NSPanel*) native->window;
        [panel setHidesOnDeactivate: NO];
        [panel setFloatingPanel: NO];
        [panel setBecomesKeyOnlyIfNeeded: NO];
        [panel setHasShadow: NO];
        [panel setOpaque: NO];
        [panel setBackgroundColor: [NSColor clearColor]];
        [panel setLevel: NSNormalWindowLevel];
        [panel setExcludedFromWindowsMenu: YES];
        [panel setCollectionBehavior: NSWindowCollectionBehaviorCanJoinAllSpaces | NSWindowCollectionBehaviorFullScreenAuxiliary
                                      | NSWindowCollectionBehaviorIgnoresCycle];
    }
    if (o.smallest.x > 0 || o.smallest.y > 0) [native->window setContentMinSize: NSMakeSize (o.smallest.x, o.smallest.y)];
    native->view = [[KalibreOwnView alloc] initWithFrame: NSMakeRect (0, 0, o.frame.w, o.frame.h)];
    native->view->owner = this;
    native->view->composing = NSMakeRange (0, 0);
    [native->view registerForDraggedTypes: @[NSPasteboardTypeFileURL]];
    [native->window setContentView: native->view];
    [native->window makeFirstResponder: native->view];
    native->delegate = [[KalibreOwnWindowDelegate alloc] init];
    native->delegate->owner = this;
    [native->window setDelegate: native->delegate];
    own.setSize (o.frame.w, o.frame.h);
    own.setSystem (this);
}

MacWindow::~MacWindow()
{
    hideTip();
    for (auto& [v, e] : native->elements) { e->view = nullptr; e->owner = nullptr; }
    native->elements.clear();
    framesWanted (false);
    own.setSystem (nullptr);
    native->view->owner = nullptr;
    [native->window setDelegate: nil];
    [native->window orderOut: nil];
    [native->window close];
}

void MacWindow::show (bool takeKeys)
{
    if (takeKeys) [native->window makeKeyAndOrderFront: nil];
    else [native->window orderFront: nil];
}

void MacWindow::hide() { [native->window orderOut: nil]; }
bool MacWindow::isVisible() const { return [native->window isVisible]; }
void MacWindow::setTitle (const String& t) { [native->window setTitle: [NSString stringWithUTF8String: t.toRawUTF8()]]; }

void MacWindow::setFrame (draw::Rect r)
{
    const NSRect content = NSMakeRect (r.x, mainScreenHeight() - r.y - r.h, r.w, r.h);
    [native->window setFrame: [native->window frameRectForContentRect: content] display: YES];
}

draw::Rect MacWindow::frame() const
{
    const NSRect c = [native->window contentRectForFrameRect: [native->window frame]];
    return { (float) c.origin.x, mainScreenHeight() - (float) (c.origin.y + c.size.height), (float) c.size.width, (float) c.size.height };
}

void MacWindow::setFullScreen (bool on) { if (on != isFullScreen()) [native->window toggleFullScreen: nil]; }
bool MacWindow::isFullScreen() const { return ([native->window styleMask] & NSWindowStyleMaskFullScreen) != 0; }
void* MacWindow::nsWindow() const { return (__bridge void*) native->window; }
void* MacWindow::nsView() const { return (__bridge void*) native->view; }
void MacWindow::drawNow() { [native->view displayIfNeeded]; }

void MacWindow::setMenuShower (MenuShower s) { menuShower() = std::move (s); }

void MacWindow::redraw (draw::Rect r) { [native->view setNeedsDisplayInRect: NSMakeRect (r.x, r.y, r.w, r.h)]; }

void MacWindow::cursorChanged (const Cursor& c)
{
    native->cursor = cursorFor (c);
    NSPoint p = [native->window mouseLocationOutsideOfEventStream];
    if (NSPointInRect ([native->view convertPoint: p fromView: nil], [native->view bounds])) [native->cursor set];
}

bool MacWindow::onScreen() const { return [native->window isVisible] && ! [native->window isMiniaturized]; }
float MacWindow::pixelScale() const { return native->window != nil ? (float) [native->window backingScaleFactor] : 1.0f; }

void MacWindow::typingChanged()
{
    native->view->composing = NSMakeRange (0, 0);
    [[native->view inputContext] invalidateCharacterCoordinates];
}

void MacWindow::endComposing()
{
    native->view->composing = NSMakeRange (0, 0);
    [[native->view inputContext] discardMarkedText];
}

void MacWindow::showMenu (const Menu& menu, draw::Rect beside, const MenuShape& shape, std::function<void (int)> answer)
{
    if (! menuShower()) { if (answer) answer (0); return; }
    const auto o = screenOrigin();
    menuShower() (menu, { beside.x + o.x, beside.y + o.y, beside.w, beside.h }, shape, std::move (answer));
}

void MacWindow::framesWanted (bool on)
{
    if (on == (native->frames != nil)) return;
    if (! on) { [native->frames invalidate]; native->frames = nil; return; }
    MacWindow* me = this;
    native->frames = [NSTimer scheduledTimerWithTimeInterval: 1.0 / 60.0 repeats: YES block: ^(NSTimer*) { me->window().eachFrame(); }];
}

draw::Point MacWindow::screenOrigin() const
{
    const auto f = frame();
    return { f.x, f.y };
}

void MacWindow::movePointerTo (draw::Point p)
{
    const auto o = screenOrigin();
    CGWarpMouseCursorPosition (CGPointMake (p.x + o.x, p.y + o.y));
}

// The tip: beside the pointer, to its right and below unless
// past the screen's middle, kept on the screen. A window of its own that
// ignores the mouse and the keys, with the Mac's shadow, over the others.
void MacWindow::showTip (const String& words, draw::Point pointer)
{
    auto* look = ui::look();
    if (look == nullptr || words.isEmpty()) { hideTip(); return; }
    const auto size = look->tipSize (words);
    const auto o = screenOrigin();
    const float px = pointer.x + o.x, py = pointer.y + o.y;
    const float top = mainScreenHeight();
    NSScreen* on = [native->window screen] ?: [NSScreen mainScreen];
    for (NSScreen* s in [NSScreen screens])
        if (NSPointInRect (NSMakePoint (px, top - py), [s frame])) on = s;
    const NSRect sf = [on frame];
    const float sx = (float) sf.origin.x, sy = top - (float) (sf.origin.y + sf.size.height), sw = (float) sf.size.width, sh = (float) sf.size.height;
    float x = px > sx + sw / 2 ? px - (size.x + 12) : px + 24;
    float y = py > sy + sh / 2 ? py - (size.y + 6) : py + 6;
    x = std::clamp (x, sx, std::max (sx, sx + sw - size.x));
    y = std::clamp (y, sy, std::max (sy, sy + sh - size.y));
    const NSRect frame = NSMakeRect (x, top - y - size.y, size.x, size.y);
    if (native->tip == nil)
    {
        native->tip = [[NSPanel alloc] initWithContentRect: frame styleMask: NSWindowStyleMaskBorderless | NSWindowStyleMaskNonactivatingPanel
                                                   backing: NSBackingStoreBuffered defer: NO];
        [native->tip setReleasedWhenClosed: NO];
        [native->tip setOpaque: NO];
        [native->tip setBackgroundColor: [NSColor clearColor]];
        [native->tip setHasShadow: YES];
        [native->tip setIgnoresMouseEvents: YES];
        [native->tip setLevel: NSPopUpMenuWindowLevel];
        [native->tip setHidesOnDeactivate: YES];
        [native->tip setContentView: [[KalibreTipView alloc] initWithFrame: NSMakeRect (0, 0, size.x, size.y)]];
    }
    auto* view = (KalibreTipView*) [native->tip contentView];
    view->words = words;
    [native->tip setFrame: frame display: NO];
    [view setNeedsDisplay: YES];
    if (onScreen()) [native->tip orderFront: nil];
}

void MacWindow::hideTip()
{
    if (native->tip != nil) [native->tip orderOut: nil];
}

// Over this window's own view, as the Mac sees it: the window at the pointer this
// one (not a panel or another app's above it), and no native child of it there.
bool MacWindow::pointerHere() const
{
    NSWindow* w = native->window;
    KalibreOwnView* v = native->view;
    if (w == nil || v == nil || ! [w isVisible]) return true;   // not on screen: only what it's told
    const NSPoint at = [NSEvent mouseLocation];
    const NSInteger number = [NSWindow windowNumberAtPoint: at belowWindowWithWindowNumber: 0];
    if (native->tip != nil && number == [native->tip windowNumber]) return true;   // its own tip, the pointer under it
    if (number != [w windowNumber]) return false;
    NSView* above = [v superview];
    const NSPoint inWindow = [w convertPointFromScreen: at];
    NSView* hit = [v hitTest: above != nil ? [above convertPoint: inWindow fromView: nil] : inWindow];
    return hit == v;
}

void* MacWindow::tipWindow() const { return native->tip != nil ? (__bridge void*) native->tip : nullptr; }

// ---- the screen reader ----

void* MacWindow::accessibilityElementFor (View& v)
{
    auto& e = native->elements[&v];
    if (e == nil)
    {
        e = [[KalibreOwnElement alloc] init];
        e->view = &v;
        e->owner = this;
    }
    return (__bridge void*) e;
}

void MacWindow::viewGone (View& v)
{
    const auto it = native->elements.find (&v);
    if (it == native->elements.end()) return;
    KalibreOwnElement* e = it->second;
    e->view = nullptr;
    e->owner = nullptr;
    native->elements.erase (it);
    NSAccessibilityPostNotification (e, NSAccessibilityUIElementDestroyedNotification);
}

// What changed, told to the screen reader as the Mac's notification for it.
void MacWindow::heard (View& v, Heard what)
{
    id element = (__bridge id) accessibilityElementFor (v);
    switch (what)
    {
        case Heard::described: NSAccessibilityPostNotification (element, NSAccessibilityTitleChangedNotification); break;
        case Heard::value: case Heard::text: NSAccessibilityPostNotification (element, NSAccessibilityValueChangedNotification); break;
        case Heard::textChosen: NSAccessibilityPostNotification (element, NSAccessibilitySelectedTextChangedNotification); break;
        case Heard::rowsChosen: NSAccessibilityPostNotification (element, NSAccessibilitySelectedRowsChangedNotification); break;
        case Heard::structure: case Heard::shown: NSAccessibilityPostNotification ((__bridge id) nsView(), NSAccessibilityLayoutChangedNotification); break;
        case Heard::focus: NSAccessibilityPostNotification (element, NSAccessibilityFocusedUIElementChangedNotification); break;
    }
}
