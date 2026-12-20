// A window of Kalibre's own on the Mac (0197, layer 6): kf::ui::MacWindow, told
// of the Mac's own mouse and key events and the system's typing as AppKit tells
// a view, never shown (so nothing on the musician's screen moves or loses the keys).
// What JUCE gave is kept in Tests/App/References/mac-window/ (0199 layer 7, piece 8,
// step c), asked again while JUCE is here.

#include "Check.h"
#include "Messages.h"
#include "DrawMac.h"
#include "TextBox.h"
#include "Theme.h"
#include "TheLook.h"
#include "KeptUi.h"
#include "References.h"
#include "WindowMac.h"
#include "HeardRig.h"
#if KALIBRE_TESTS_ASK_JUCE
 #include "UiJuce.h"
 #include <juce_gui_basics/juce_gui_basics.h>
#endif

#import <AppKit/AppKit.h>

#include <string>
#include <vector>

namespace
{
struct Logged : kf::ui::View
{
    Logged (std::string n, std::vector<std::string>& l) : name (std::move (n)), log (l) {}
    std::string name;
    std::vector<std::string>& log;
    std::string at (const kf::ui::Mouse& m) { return name + " " + std::to_string ((int) std::lround (m.position.x)) + "," + std::to_string ((int) std::lround (m.position.y)); }
    void mouseDown (const kf::ui::Mouse& m) override { log.push_back ("down " + at (m) + (m.mods.isRightButtonDown() ? " right" : "") + (m.mods.isShiftDown() ? " shift" : "")); }
    void mouseDrag (const kf::ui::Mouse& m) override { log.push_back ("drag " + at (m)); }
    void mouseUp (const kf::ui::Mouse& m) override { log.push_back ("up " + at (m)); }
    void mouseWheel (const kf::ui::Mouse& m, const kf::ui::Wheel& w) override
    {
        log.push_back ("wheel " + at (m) + " " + std::to_string ((int) std::lround (w.deltaY * 256)));
    }
    void paint (kf::draw::Canvas& c) override { c.setColour (kf::draw::Colour (colour)); c.fillRect (localBounds()); }
    uint32_t colour = 0xff336699;
};

NSEvent* mouse (NSEventType type, NSWindow* w, float x, float yFromTop, NSEventModifierFlags flags = 0, double time = 1.0)
{
    const float h = (float) [[w contentView] frame].size.height;
    return [NSEvent mouseEventWithType: type location: NSMakePoint (x, h - yFromTop) modifierFlags: flags timestamp: time
                          windowNumber: [w windowNumber] context: nil eventNumber: 0 clickCount: 1 pressure: 1];
}

NSEvent* keyEvent (NSWindow* w, NSString* chars, NSString* plain, unsigned short code, NSEventModifierFlags flags = 0)
{
    return [NSEvent keyEventWithType: NSEventTypeKeyDown location: NSZeroPoint modifierFlags: flags timestamp: 1
                        windowNumber: [w windowNumber] context: nil characters: chars charactersIgnoringModifiers: plain
                           isARepeat: NO keyCode: code];
}
} // namespace

// What the Finder hands a view when files are dragged over it (a private
// pasteboard of the test's own, never the system's clipboard).
@interface KalibreTestDragging : NSObject <NSDraggingInfo>
{
@public
    NSPasteboard* board;
    NSPoint where;   // in the window
    NSWindow* window;
}
@end

@implementation KalibreTestDragging
- (NSWindow*) draggingDestinationWindow { return window; }
- (NSDragOperation) draggingSourceOperationMask { return NSDragOperationEvery; }
- (NSPoint) draggingLocation { return where; }
- (NSPoint) draggedImageLocation { return where; }
- (NSImage*) draggedImage { return nil; }
- (NSPasteboard*) draggingPasteboard { return board; }
- (id) draggingSource { return nil; }
- (NSInteger) draggingSequenceNumber { return 1; }
- (void) slideDraggedImageTo: (NSPoint) p { (void) p; }
- (NSArray<NSURL*>*) namesOfPromisedFilesDroppedAtDestination: (NSURL*) d { (void) d; return @[]; }
@synthesize draggingFormation;
@synthesize animatesToDestination;
@synthesize numberOfValidItemsForDrop;
@synthesize springLoadingHighlight;
- (void) enumerateDraggingItemsWithOptions: (NSDraggingItemEnumerationOptions) o forView: (NSView*) v classes: (NSArray<Class>*) c
                             searchOptions: (NSDictionary<NSPasteboardReadingOptionKey, id>*) s
                                usingBlock: (void (^) (NSDraggingItem*, NSInteger, BOOL*)) b { (void) o; (void) v; (void) c; (void) s; (void) b; }
- (void) resetSpringLoading {}
@end

TEST ("ui (0197, layer 6): a window of Kalibre's own on the Mac takes the Mac's mouse, wheel, keys and typing to its views, and draws them as the Mac's own drawing does")
{
    std::vector<std::string> log;
    Logged root ("root", log), a ("a", log);
    root.colour = 0xff202830;
    kf::ui::TextBox box;
    root.add (a);
    root.add (box);
    a.setBounds ({ 20, 30, 100, 40 });
    box.setBounds ({ 20, 100, 200, 24 });
    kf::ui::MacWindow::Options o;
    o.title = "Kalibre's own";
    o.frame = { 200, 200, 320, 160 };
    kf::ui::MacWindow mac (root, o);   // never shown
    auto* w = (__bridge NSWindow*) mac.nsWindow();
    auto* v = (__bridge NSView*) mac.nsView();
    CHECK (mac.window().width() == 320.0f && mac.window().height() == 160.0f);

    // The mouse: AppKit's places (from the bottom) become the view's (from its top left).
    [v mouseDown: mouse (NSEventTypeLeftMouseDown, w, 30, 40, NSEventModifierFlagShift, 1.0)];
    [v mouseDragged: mouse (NSEventTypeLeftMouseDragged, w, 60, 55, 0, 1.1)];
    [v mouseUp: mouse (NSEventTypeLeftMouseUp, w, 60, 55, 0, 1.2)];
    [v rightMouseDown: mouse (NSEventTypeRightMouseDown, w, 25, 35, 0, 2.0)];
    [v rightMouseUp: mouse (NSEventTypeRightMouseUp, w, 25, 35, 0, 2.1)];
    const std::vector<std::string> want { "down a 10,10 shift", "drag a 40,25", "up a 40,25", "down a 5,5 right", "up a 5,5" };
    CHECK_EQ (log.size(), want.size());
    for (size_t i = 0; i < std::min (log.size(), want.size()); ++i) CHECK_EQ (log[i], want[i]);

    // A wheel's notch, as JUCE sized it (10/256 a line).
    log.clear();
    CGEventRef cgWheel = CGEventCreateScrollWheelEvent (nullptr, kCGScrollEventUnitLine, 1, 1);
    // Not in a window: its place is the screen's, which AppKit gives as the window's.
    CGEventSetLocation (cgWheel, CGPointMake (30, (float) [[NSScreen screens][0] frame].size.height - 120));
    NSEvent* wheel = [NSEvent eventWithCGEvent: cgWheel];
    CFRelease (cgWheel);
    if (wheel != nil)
    {
        [v scrollWheel: wheel];
        CHECK (! log.empty());
        if (! log.empty()) std::printf ("    a wheel's notch: %s\n", log.back().c_str());
    }

    // The keys: a click on the text box gives it them; the system types into it.
    [v mouseDown: mouse (NSEventTypeLeftMouseDown, w, 30, 110, 0, 3.0)];
    [v mouseUp: mouse (NSEventTypeLeftMouseUp, w, 30, 110, 0, 3.05)];
    CHECK (mac.window().focused() == &box);
    CHECK (mac.window().typingTarget() == &box);
    for (NSString* ch in @[ @"C", @"e", @"l", @"l", @"o" ])
        [v keyDown: keyEvent (w, ch, [ch lowercaseString], 0)];
    kf::messages::runDispatchLoopUntil (20);
    CHECK_EQ (box.getText(), kf::String ("Cello"));
    // A key that types nothing goes to the box as a key: the caret left.
    [v keyDown: keyEvent (w, [NSString stringWithFormat: @"%C", (unichar) NSLeftArrowFunctionKey],
                          [NSString stringWithFormat: @"%C", (unichar) NSLeftArrowFunctionKey], 123)];
    CHECK_EQ (box.getCaretPosition(), 4);
    // Command-A: the views before the menu bar.
    CHECK ([v performKeyEquivalent: keyEvent (w, @"a", @"a", 0, NSEventModifierFlagCommand)]);
    CHECK (box.getHighlightedRegion() == (kf::ui::TextInput::Range { 0, 5 }));

    // Composed (Japanese input): typed in, chosen, underlined; then done, in its place.
    id<NSTextInputClient> client = (id<NSTextInputClient>) v;
    box.setCaretPosition (5);
    [client setMarkedText: @"か" selectedRange: NSMakeRange (1, 0) replacementRange: NSMakeRange (NSNotFound, 0)];
    CHECK ([client hasMarkedText]);
    CHECK_EQ (box.getText(), kf::String ("Celloか"));
    CHECK ([client markedRange].location == 5 && [client markedRange].length == 1);
    [client setMarkedText: @"かぞ" selectedRange: NSMakeRange (2, 0) replacementRange: NSMakeRange (NSNotFound, 0)];
    CHECK_EQ (box.getText(), kf::String ("Celloかぞ"));
    [client insertText: @"家族" replacementRange: NSMakeRange (NSNotFound, 0)];
    CHECK (! [client hasMarkedText]);
    CHECK_EQ (box.getText(), kf::String ("Cello家族"));
    CHECK_EQ (box.getCaretPosition(), 7);
    NSRange actual {};
    NSAttributedString* part = [client attributedSubstringForProposedRange: NSMakeRange (5, 2) actualRange: &actual];
    CHECK (part != nil && [[part string] isEqualToString: @"家族"]);
    // Where the caret is, on the screen, for the system's list of choices: inside the window.
    const NSRect caret = [client firstRectForCharacterRange: NSMakeRange (5, 0) actualRange: nullptr];
    const NSRect win = [w frame];
    CHECK (NSPointInRect (NSMakePoint (caret.origin.x, caret.origin.y + 1), win));

    // Drawn: the view's picture is the Mac's own drawing of the window, pixel for pixel.
    mac.window().content().repaint();
    NSBitmapImageRep* rep = [v bitmapImageRepForCachingDisplayInRect: [v bounds]];
    [v cacheDisplayInRect: [v bounds] toBitmapImageRep: rep];
    const int pw = (int) [rep pixelsWide], ph = (int) [rep pixelsHigh];
    const float scale = (float) pw / 320.0f;
    const auto want2 = kf::draw::macPicture (320, 160, scale, [&] (kf::draw::Canvas& c) { mac.window().paint (c, { 0, 0, 320, 160 }); });
    int apart = 0;
    for (int y = 0; y < ph; ++y)
        for (int x = 0; x < pw; ++x)
        {
            NSColor* c = [rep colorAtX: x y: y];   // the bytes as drawn (the cache keeps them unmatched)
            const auto p = want2[(size_t) y * (size_t) pw + (size_t) x];
            const int r = (int) std::lround ([c redComponent] * [c alphaComponent] * 255), g = (int) std::lround ([c greenComponent] * [c alphaComponent] * 255);
            // Within the colour matching from sRGB to the display's space (as JUCE's colours
            // are matched): on a wide-colour screen sRGB's 51, 102, 153 is 64, 101, 149.
            if (std::abs (r - (int) ((p >> 16) & 0xff)) > 20 || std::abs (g - (int) ((p >> 8) & 0xff)) > 20) ++apart;
        }
    std::printf ("    drawn %dx%d: %d pixels apart from the Mac's own drawing of the window\n", pw, ph, apart);
    CHECK (apart < pw * ph / 200);
}

TEST ("ui (0197, layer 6): the tip in a window of Kalibre's own on the Mac: shown by the pointer after it rests, in the theme's look, gone on a press")
{
    kal::testing::TheLook the;
    auto& look = the.look;
    {
        std::vector<std::string> log;
        Logged root ("root", log), a ("a", log);
        root.add (a);
        a.setBounds ({ 20, 30, 100, 40 });
        a.setTooltip ("Plays from the start of the arrangement.");
        kf::ui::MacWindow::Options o;
        o.frame = { 200, 200, 320, 160 };
        kf::ui::MacWindow mac (root, o);   // never shown, so nor is its tip
        auto* w = (__bridge NSWindow*) mac.nsWindow();
        auto* v = (__bridge NSView*) mac.nsView();
        [v mouseMoved: mouse (NSEventTypeMouseMoved, w, 40, 50)];
        uint32_t t = 100000;
        mac.window().tipCheck (t);
        CHECK (mac.tipWindow() == nullptr);
        mac.window().tipCheck (t += 700);
        CHECK (mac.tipWindow() != nullptr);
        if (auto* tipWindow = (__bridge NSPanel*) mac.tipWindow())
        {
            CHECK (! [tipWindow isVisible]);
            CHECK ([tipWindow ignoresMouseEvents]);
            const auto size = look.tipSize ("Plays from the start of the arrangement.");
            const NSRect f = [tipWindow frame];
            CHECK_EQ ((float) f.size.width, size.x);
            CHECK_EQ ((float) f.size.height, size.y);
            // Beside the pointer as JUCE's getTooltipBounds puts it: 24 right, 6 below (the pointer's in the screen's top left half).
            const float top = (float) [[NSScreen screens][0] frame].size.height;
            CHECK_EQ ((float) f.origin.x, 200.0f + 40.0f + 24.0f);
            CHECK_EQ (top - (float) (f.origin.y + f.size.height), 200.0f + 50.0f + 6.0f);
            // Drawn as the look draws it, by the Mac's own drawing.
            NSView* tv = [tipWindow contentView];
            NSBitmapImageRep* rep = [tv bitmapImageRepForCachingDisplayInRect: [tv bounds]];
            [tv cacheDisplayInRect: [tv bounds] toBitmapImageRep: rep];
            const int pw = (int) [rep pixelsWide], ph = (int) [rep pixelsHigh];
            const float scale = (float) pw / size.x;
            const auto want = kf::draw::macPicture ((int) size.x, (int) size.y, scale, [&] (kf::draw::Canvas& c)
                                                    { look.drawTip (c, "Plays from the start of the arrangement.", { 0, 0, size.x, size.y }); });
            int apart = 0, inked = 0;
            for (int y = 0; y < ph; ++y)
                for (int x = 0; x < pw; ++x)
                {
                    NSColor* c = [rep colorAtX: x y: y];
                    const auto p = want[(size_t) y * (size_t) pw + (size_t) x];
                    const int r = (int) std::lround ([c redComponent] * [c alphaComponent] * 255);
                    if (std::abs (r - (int) ((p >> 16) & 0xff)) > 20) ++apart;
                    if (((p >> 16) & 0xff) > 0x80) ++inked;   // the words
                }
            std::printf ("    the tip %dx%d: %d pixels apart, %d in its words\n", pw, ph, apart, inked);
            CHECK (apart < pw * ph / 100);
            CHECK (inked > 50);
            // And as JUCE's TooltipWindow drew it (the theme's drawTooltip), its size the same: both
            // drawn at twice the size (a Retina screen's), whatever this screen's is.
            const kf::String tip ("Plays from the start of the arrangement.");
            std::vector<std::string> juceSize;
            kf::draw::Image juceLive;
           #if KALIBRE_TESTS_ASK_JUCE
            {
                const auto juceBounds = look.getTooltipBounds (kal::toJuce (tip), { 0, 0 }, { 0, 0, 4000, 4000 });
                juceSize.push_back (std::to_string (juceBounds.getWidth()) + " x " + std::to_string (juceBounds.getHeight()));
                juce::Image juceTip (juce::Image::ARGB, (int) size.x * 2, (int) size.y * 2, true);
                {
                    juce::Graphics g (juceTip);
                    g.addTransform (juce::AffineTransform::scale (2.0f));
                    look.drawTooltip (g, kal::toJuce (tip), (int) size.x, (int) size.y);
                }
                juceLive = kal::testing::keptUi::kfPicture (juceTip);
            }
           #endif
            const auto keptSize = kal::testing::references::juceWordsOnThisSystem ("mac-window/tip-size", juceSize);
            CHECK (keptSize == std::vector<std::string> { std::to_string ((int) size.x) + " x " + std::to_string ((int) size.y) });
            const auto theirs = kal::testing::keptUi::juceDrew ("mac-window/tip", juceLive);
            const auto ours = kf::draw::macPicture ((int) size.x, (int) size.y, 2.0f, [&] (kf::draw::Canvas& c) { look.drawTip (c, tip, { 0, 0, size.x, size.y }); });
            const int w2 = (int) size.x * 2, h2 = (int) size.y * 2;
            CHECK (theirs.getWidth() == w2 && theirs.getHeight() == h2);
            int far = 0;
            for (int y = 0; y < h2; ++y)
                for (int x = 0; x < w2; ++x)
                {
                    const auto a = theirs.pixel (x, y);
                    const auto b = ours[(size_t) y * (size_t) w2 + (size_t) x];
                    int most = 0;
                    for (int sh = 0; sh < 32; sh += 8) most = std::max (most, std::abs ((int) ((a >> sh) & 0xff) - (int) ((b >> sh) & 0xff)));
                    if (most > 96) ++far;
                }
            std::printf ("    against JUCE's tip: %d of %d pixels far apart\n", far, w2 * h2);
            CHECK (far < w2 * h2 / 100);
        }
        [v mouseDown: mouse (NSEventTypeLeftMouseDown, w, 40, 50, 0, 2.0)];
        mac.window().tipCheck (t += 123);
        CHECK (mac.window().tipShowing().isEmpty());
        [v mouseUp: mouse (NSEventTypeLeftMouseUp, w, 40, 50, 0, 2.1)];
    }
}

TEST ("ui (0197, layer 6): files dragged from the Finder onto a window of Kalibre's own on the Mac go to the view that takes them, as JUCE's peer sent them")
{
    std::vector<std::string> log;
    struct Files : Logged, kf::ui::FileDropTarget
    {
        using Logged::Logged;
        bool interestedInFiles (const std::vector<kf::String>& f) override { return ! f.empty() && f[0].endsWithIgnoreCase (".wav"); }
        void fileDragEnter (const std::vector<kf::String>&, kf::draw::Point p) override { log.push_back ("enter " + std::to_string ((int) p.x) + "," + std::to_string ((int) p.y)); }
        void fileDragExit (const std::vector<kf::String>&) override { log.push_back ("left"); }
        void filesDropped (const std::vector<kf::String>& f, kf::draw::Point p) override
        {
            log.push_back ("dropped " + f[0].toStdString() + " " + std::to_string ((int) p.x) + "," + std::to_string ((int) p.y));
        }
    };
    Logged root ("root", log);
    Files lane ("lane", log);
    root.add (lane);
    lane.setBounds ({ 20, 30, 200, 60 });
    kf::ui::MacWindow::Options o;
    o.frame = { 200, 200, 320, 160 };
    kf::ui::MacWindow mac (root, o);   // never shown
    auto* w = (__bridge NSWindow*) mac.nsWindow();
    id<NSDraggingDestination> v = (id<NSDraggingDestination>) (__bridge NSView*) mac.nsView();
    CHECK ([[(__bridge NSView*) mac.nsView() registeredDraggedTypes] containsObject: NSPasteboardTypeFileURL]);

    NSPasteboard* board = [NSPasteboard pasteboardWithUniqueName];
    [board clearContents];
    [board writeObjects: @[[NSURL fileURLWithPath: @"/Volumes/Music/kick.wav"]]];
    KalibreTestDragging* drag = [[KalibreTestDragging alloc] init];
    drag->board = board;
    drag->window = w;
    drag->where = NSMakePoint (50, 160 - 50);   // the window's places are from its bottom
    CHECK ([v draggingEntered: drag] == NSDragOperationGeneric);
    drag->where = NSMakePoint (300, 160 - 150);   // past the lane: nothing takes it
    CHECK ([v draggingUpdated: drag] == NSDragOperationNone);
    drag->where = NSMakePoint (60, 160 - 55);
    CHECK ([v draggingUpdated: drag] == NSDragOperationGeneric);
    CHECK ([v performDragOperation: drag]);
    kf::messages::runDispatchLoopUntil (20);
    const std::vector<std::string> want { "enter 30,20", "left", "enter 40,25", "dropped /Volumes/Music/kick.wav 40,25" };
    CHECK_EQ (log.size(), want.size());
    for (size_t i = 0; i < std::min (log.size(), want.size()); ++i) CHECK_EQ (log[i], want[i]);
    // Not a sound: refused.
    log.clear();
    [board clearContents];
    [board writeObjects: @[[NSURL fileURLWithPath: @"/Volumes/Music/notes.txt"]]];
    CHECK ([v draggingEntered: drag] == NSDragOperationNone);
    CHECK (log.empty());
    [board releaseGlobally];
}

namespace
{
#if KALIBRE_TESTS_ASK_JUCE
// A stand-in for the system's window under JUCE (never shown, never taking the
// keys), with a view of its own so JUCE's screen reader side has a window to hang on.
struct HeardPeer : juce::ComponentPeer
{
    HeardPeer (juce::Component& c) : ComponentPeer (c, 0), handle ([[NSView alloc] initWithFrame: NSMakeRect (0, 0, 400, 300)]) {}
    NSView* handle;
    juce::Rectangle<int> area;
    void* getNativeHandle() const override { return (__bridge void*) handle; }
    void setVisible (bool) override {}
    void setTitle (const juce::String&) override {}
    void setBounds (const juce::Rectangle<int>& b, bool) override { area = b; handleMovedOrResized(); }
    juce::Rectangle<int> getBounds() const override { return area; }
    juce::Point<float> localToGlobal (juce::Point<float> p) override { return p + area.getPosition().toFloat(); }
    juce::Point<float> globalToLocal (juce::Point<float> p) override { return p - area.getPosition().toFloat(); }
    using ComponentPeer::localToGlobal;
    using ComponentPeer::globalToLocal;
    void setMinimised (bool) override {}
    bool isMinimised() const override { return false; }
    bool isShowing() const override { return true; }
    void setFullScreen (bool) override {}
    bool isFullScreen() const override { return false; }
    void setIcon (const juce::Image&) override {}
    bool contains (juce::Point<int> p, bool) const override { return area.withZeroOrigin().contains (p); }
    juce::ComponentPeer::OptionalBorderSize getFrameSizeIfPresent() const override { return {}; }
    juce::BorderSize<int> getFrameSize() const override { return {}; }
    bool setAlwaysOnTop (bool) override { return true; }
    void toFront (bool) override {}
    void toBehind (ComponentPeer*) override {}
    bool isFocused() const override { return true; }
    void grabFocus() override {}
    void textInputRequired (juce::Point<int>, juce::TextInputTarget&) override {}
    void repaint (const juce::Rectangle<int>&) override {}
    void performAnyPendingRepaintsNow() override {}
    void setAlpha (float) override {}
    juce::StringArray getAvailableRenderingEngines() override { return { "Software" }; }
};

struct HeardWindow : juce::Component
{
    juce::ComponentPeer* createNewPeer (const juce::DesktopWindowOptions&) override { return new HeardPeer (*this); }
};
#endif

std::string said (id x)
{
    if (x == nil) return "nil";
    return [[x description] UTF8String];
}

std::string allowed (id e)
{
    std::string s;
    for (auto [sel, name] : std::initializer_list<std::pair<SEL, const char*>> {
             { @selector (accessibilityValue), "value" }, { @selector (setAccessibilityValue:), "set" },
             { @selector (accessibilityPerformPress), "press" }, { @selector (accessibilityPerformShowMenu), "menu" },
             { @selector (accessibilityPerformIncrement), "up" }, { @selector (accessibilityNumberOfCharacters), "text" } })
        if ([e isAccessibilitySelectorAllowed: sel]) s += std::string (" ") + name;
    return s;
}

std::vector<std::string> describeAll (NSArray* elements)
{
    std::vector<std::string> out;
    for (id e in elements)
        out.push_back (said ([e accessibilityRole]) + " / " + said ([e accessibilitySubrole]) + " | title " + said ([e accessibilityTitle])
                       + " | label " + said ([e accessibilityLabel]) + " | help " + said ([e accessibilityHelp])
                       + " | value " + ([e isAccessibilitySelectorAllowed: @selector (accessibilityValue)] ? said ([e accessibilityValue]) : "-")
                       + " | " + ([e isAccessibilityElement] ? "element" : "not") + ([e isAccessibilityEnabled] ? " enabled" : " greyed")
                       + " |" + allowed (e)
                       + ([e isAccessibilitySelectorAllowed: @selector (accessibilityRowCount)]
                              ? " | rows " + std::to_string ([e accessibilityRowCount]) + " chosen " + std::to_string ([[e accessibilitySelectedRows] count])
                                    + " shown " + std::to_string ([[e accessibilityRows] count])
                              : "")
                       + ([e isAccessibilitySelectorAllowed: @selector (accessibilityIndex)] ? " | row " + std::to_string ([e accessibilityIndex]) : "")
                       + ([e isAccessibilitySelected] ? " | chosen" : ""));
    return out;
}
} // namespace

TEST ("ui (0197, layer 6): the Mac's screen reader finds a window of Kalibre's own as it found JUCE's, control for control: roles, names, values, what it can do")
{
    kal::testing::TheLook look;
    Heard viaOwn;
    kf::ui::MacWindow::Options o;
    o.frame = { 200, 200, 400, 300 };
    kf::ui::MacWindow mac (viaOwn.root, o);   // never shown
    // What a screen reader does: the same done to both.
    auto find = [] (NSArray* all, NSString* role, NSString* title) -> id
    {
        for (id e in all)
            if ([[e accessibilityRole] isEqual: role] && (title == nil || [[e accessibilityTitle] isEqual: title])) return e;
        return nil;
    };
    auto heard = [&] (std::function<NSArray*()> children)
    {
        std::vector<std::string> lines;
        auto add = [&] (const char* when) { for (auto& l : describeAll (children())) lines.push_back (std::string (when) + ": " + l); };
        add ("at first");
        [find (children(), NSAccessibilityButtonRole, @"Loop") accessibilityPerformPress];
        [find (children(), NSAccessibilitySliderRole, nil) accessibilityPerformIncrement];
        [find (children(), NSAccessibilityTextAreaRole, nil) setAccessibilityValue: @"Viola"];
        {
            id outline = find (children(), NSAccessibilityOutlineRole, nil);
            NSArray* rows = [outline accessibilityRows];
            [outline setAccessibilitySelectedRows: @[rows[5]]];
        }
        kf::messages::runDispatchLoopUntil (20);
        add ("after pressing, stepping, typing");
        return lines;
    };
    std::vector<std::string> theirs;
   #if KALIBRE_TESTS_ASK_JUCE
    Heard viaJuce;
    HeardWindow top;
    top.setBounds (0, 0, 400, 300);
    kal::uikf::JuceView carrier (viaJuce.root);
    top.addAndMakeVisible (carrier);
    carrier.setBounds (0, 0, 400, 300);
    top.addToDesktop (0);
    auto* handler = top.getAccessibilityHandler();
    CHECK (handler != nullptr);
    if (handler != nullptr)
    {
        id juceTop = (__bridge id) handler->getNativeImplementation();
        theirs = heard ([&] { return [juceTop accessibilityChildren]; });
        CHECK_EQ (viaJuce.list2.getSelectedRow(), 5);
    }
    top.removeFromDesktop();
   #endif
    const auto ours = heard ([&] { return [(__bridge NSView*) mac.nsView() accessibilityChildren]; });
    std::printf ("    %d lines heard through Kalibre's own\n", (int) ours.size());
    CHECK_EQ (kal::testing::keptUi::linesApart ("mac-window/heard", ours, theirs), 0);
    CHECK (! viaOwn.loop.getToggleState());
    CHECK_EQ (viaOwn.fader.getValue(), -11.5);
    CHECK_EQ (viaOwn.search.getText(), kf::String ("Viola"));
    CHECK_EQ (viaOwn.list2.getSelectedRow(), 5);
}

TEST ("ui (0197, layer 7): a window of Kalibre's own on the Mac can be kept in front of the others, as JUCE's setAlwaysOnTop (a plug-in's picture being taken)")
{
    std::vector<std::string> log;
    Logged root ("root", log), other ("other", log);
    kf::ui::MacWindow::Options o;
    o.frame = { 200, 200, 320, 160 };
    kf::ui::MacWindow usual (root, o);   // never shown
    o.inFront = true;
    kf::ui::MacWindow inFront (other, o);
    CHECK ([[(__bridge NSView*) usual.nsView() window] level] == NSNormalWindowLevel);
    CHECK ([[(__bridge NSView*) inFront.nsView() window] level] == NSFloatingWindowLevel);   // JUCE's level for it
}

TEST ("window (0199, from CI's Mac): a window of Kalibre's own is kept to the screen by the Mac's own rule, as JUCE's is: a frame too tall, its top above the screen, made the same by both (CI's older macOS shrank JUCE's settings windows, not Kalibre's)")
{
    // JUCE's window is the Mac's own of its kind (its style kept, 0199 layer 7, piece 8): a
    // plain window of that style stands in for it, held to JUCE's own while it's here.
    std::vector<std::string> juceStyle;
   #if KALIBRE_TESTS_ASK_JUCE
    // JUCE's window, resizable as the settings windows and Battle Pass are; never shown.
    juce::Component theirContent;
    theirContent.setSize (400, 300);
    juce::DocumentWindow theirs ("Kept", juce::Colours::black, juce::DocumentWindow::closeButton, false);
    theirs.setUsingNativeTitleBar (true);
    theirs.setResizable (true, false);
    theirs.setResizeLimits (100, 100, 10000, 10000);
    theirs.setContentNonOwned (&theirContent, true);
    theirs.addToDesktop();
    NSWindow* theirWindow = [(__bridge NSView*) theirs.getPeer()->getNativeHandle() window];
    juceStyle.push_back ("style " + std::to_string ((unsigned long long) [theirWindow styleMask]));
   #endif
    const auto kept = kal::testing::references::juceWordsOnThisSystem ("mac-window/kept-to-screen", juceStyle);
    CHECK_EQ ((int) kept.size(), 1);
    if (kept.size() != 1) return;
    const auto style = (NSWindowStyleMask) std::stoull (kept[0].substr (6));
    NSWindow* standIn = [[NSWindow alloc] initWithContentRect: NSMakeRect (200, 200, 400, 300) styleMask: style backing: NSBackingStoreBuffered defer: YES];
    [standIn setReleasedWhenClosed: NO];

    std::vector<std::string> log;
    Logged root ("root", log);
    kf::ui::MacWindow::Options o;
    o.title = "Kept";
    o.frame = { 200, 200, 400, 300 };
    kf::ui::MacWindow mine (root, o);   // never shown
    NSWindow* myWindow = [(__bridge NSView*) mine.nsView() window];

    // Taller than the screen, its title bar above it.
    NSScreen* screen = [NSScreen mainScreen];
    const NSRect s = [screen frame];
    const NSRect tooTall = NSMakeRect (s.origin.x + 40, s.origin.y - 200, 600, s.size.height + 400);
    const NSRect a = [standIn constrainFrameRect: tooTall toScreen: screen];
    const NSRect b = [myWindow constrainFrameRect: tooTall toScreen: screen];
    std::printf ("    JUCE's kind %g,%g %g x %g; Kalibre's %g,%g %g x %g\n", a.origin.x, a.origin.y, a.size.width, a.size.height,
                 b.origin.x, b.origin.y, b.size.width, b.size.height);
    CHECK (! NSEqualRects (a, tooTall));   // the Mac's rule kept it to the screen
    CHECK (NSEqualRects (a, b));
   #if KALIBRE_TESTS_ASK_JUCE
    CHECK (NSEqualRects ([theirWindow constrainFrameRect: tooTall toScreen: screen], a));   // the stand-in is JUCE's
    theirs.removeFromDesktop();
   #endif
    [standIn close];
}

TEST ("ui (0197, layer 6): a window of Kalibre's own that has gone ignores the Mac's late events: the pointer entering, moving, leaving or pressing, the wheel, a key, a file dragged (a question's window crashed so as it closed)")
{
    std::vector<std::string> log;
    Logged root ("root", log);
    NSView* view = nil;
    NSWindow* win = nil;
    {
        kf::ui::MacWindow::Options o;
        o.title = "Gone";
        o.frame = { 200, 200, 200, 100 };
        kf::ui::MacWindow mac (root, o);   // never shown
        view = (__bridge NSView*) mac.nsView();
        win = (__bridge NSWindow*) mac.nsWindow();
    }
    // AppKit keeps both a moment longer than Kalibre's window (its tracking areas'
    // events already on their way): each is told, and nothing happens.
    CHECK (view != nil);
    if (view == nil) return;
    [view mouseEntered: mouse (NSEventTypeMouseMoved, win, 30, 30)];
    [view mouseMoved: mouse (NSEventTypeMouseMoved, win, 40, 30)];
    [view mouseExited: mouse (NSEventTypeMouseMoved, win, 50, 30)];
    [view mouseDown: mouse (NSEventTypeLeftMouseDown, win, 40, 30)];
    [view mouseDragged: mouse (NSEventTypeLeftMouseDragged, win, 45, 30)];
    [view mouseUp: mouse (NSEventTypeLeftMouseUp, win, 45, 30)];
    [view rightMouseDown: mouse (NSEventTypeRightMouseDown, win, 40, 30)];
    [view keyDown: keyEvent (win, @"m", @"m", 46)];
    (void) [view performKeyEquivalent: keyEvent (win, @"a", @"a", 0, NSEventModifierFlagCommand)];
    CHECK (log.empty());
}

TEST ("stage 6 (0199, layer 7, piece 6): a bare window of Kalibre's own on the Mac is the panel a plug-in apart's helper made: no frame or shadow, see-through, at the usual level, taking the keys but never making its app the active one, on every Space")
{
    std::vector<std::string> log;
    Logged root ("root", log);
    kf::ui::MacWindow::Options o;
    o.frame = { 200, 200, 320, 160 };
    o.bare = true;
    kf::ui::MacWindow bare (root, o);   // never shown
    auto* w = (__bridge NSWindow*) bare.nsWindow();
    CHECK ([w isKindOfClass: [NSPanel class]]);
    CHECK (([w styleMask] & NSWindowStyleMaskNonactivatingPanel) != 0);
    CHECK (([w styleMask] & (NSWindowStyleMaskTitled | NSWindowStyleMaskResizable | NSWindowStyleMaskClosable)) == 0);
    CHECK ([w canBecomeKeyWindow]);
    CHECK (! [w canBecomeMainWindow]);
    CHECK (! [w hasShadow]);
    CHECK (! [w isOpaque]);
    CHECK (! [w hidesOnDeactivate]);
    CHECK ([w level] == NSNormalWindowLevel);
    const auto all = NSWindowCollectionBehaviorCanJoinAllSpaces | NSWindowCollectionBehaviorFullScreenAuxiliary | NSWindowCollectionBehaviorIgnoresCycle;
    CHECK (([w collectionBehavior] & all) == all);
    // The usual window is none of that.
    kf::ui::MacWindow::Options usualOptions;
    usualOptions.frame = o.frame;
    Logged other ("other", log);
    kf::ui::MacWindow usual (other, usualOptions);
    CHECK (! [(__bridge NSWindow*) usual.nsWindow() isKindOfClass: [NSPanel class]]);
}

