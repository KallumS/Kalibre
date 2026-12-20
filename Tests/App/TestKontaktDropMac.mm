// The .nki dropped on the plug-in's own view (decision 0190), on the Mac. Kontakt 8's window, as
// seen on the musician's Mac: NI's view, taking files but offering nothing, holding a Qt view
// that loads the file (and answers no). Around them, Kalibre's own views, which take files too.
// Touches nothing on disk: windows and views only.
#include "Check.h"
#include "Messages.h"

#include "BuiltinInstruments.h"
#include "DeviceInstance.h"
#include "DevicePanel.h"
#include "Files.h"
#include "Held.h"   // a view in a window of Kalibre's own on the screen (0199 layer 7, piece 8)
#include "KontaktLoad.h"
#include "NativeChild.h"

#import <AppKit/AppKit.h>

using namespace kal;
using kf::String;

@interface KalibreTestNiView : NSView
@property int entered;
@end
@implementation KalibreTestNiView
- (NSDragOperation) draggingEntered: (id<NSDraggingInfo>) info { (void) info; ++self.entered; return NSDragOperationNone; }
- (BOOL) performDragOperation: (id<NSDraggingInfo>) info { (void) info; ++self.entered; return NO; }
@end

@interface KalibreTestQtView : NSView
@property (copy) NSString* got;
@property NSPoint at;
@end
@implementation KalibreTestQtView
- (NSDragOperation) draggingEntered: (id<NSDraggingInfo>) info { self.at = [self convertPoint: [info draggingLocation] fromView: nil]; return NSDragOperationCopy; }
- (NSDragOperation) draggingUpdated: (id<NSDraggingInfo>) info { (void) info; return NSDragOperationCopy; }
- (BOOL) performDragOperation: (id<NSDraggingInfo>) info
{
    NSArray* urls = [[info draggingPasteboard] readObjectsForClasses: @[ [NSURL class] ] options: nil];
    if ([urls count]) self.got = [[urls firstObject] path];
    return NO;   // as Kontakt answers, loading it all the same
}
@end

namespace
{
// A plug-in's window as Kalibre hosts a VST3's: the plug-in's views in a native view of the
// panel's (kf::ui::NativeChild, where JUCE's editor had an NSViewComponent, 0199 layer 7, piece 6).
struct NativeEditor : DevicePanel
{
    kf::ui::NativeChild holder;
    KalibreTestNiView* ni = nil;
    KalibreTestQtView* qt = nil;

    NativeEditor (DeviceInstance& d, int w, int h) : DevicePanel (d)
    {
        NSView* own = [[NSView alloc] initWithFrame: NSMakeRect (0, 0, w, h)];
        // Kontakt sizes its own views however big the window around them is, 0×0 too.
        ni = [[KalibreTestNiView alloc] initWithFrame: NSMakeRect (0, 0, 400, 300)];
        qt = [[KalibreTestQtView alloc] initWithFrame: NSMakeRect (0, 0, 400, 300)];
        [ni registerForDraggedTypes: @[ NSPasteboardTypeFileURL ]];
        [qt registerForDraggedTypes: @[ NSPasteboardTypeFileURL, NSPasteboardTypeString ]];
        [ni addSubview: qt];
        [own addSubview: ni];
        [(__bridge NSView*) holder.handle() addSubview: own];
        add (holder);
        setSize (w, h);
    }
    ~NativeEditor() override { remove (holder); }
    void resized() override { holder.setBounds (localBounds()); }
};
} // namespace

TEST ("patches: a Kontakt .nki is dropped on Kontakt's own view, not Kalibre's, however big its window is (0190)")
{
    DeviceInstance processor (std::make_unique<KalibreSynth>());   // as the engine holds it (stage 6)
    const kf::File nki ("/Volumes/Music/Strings/Test Strings.nki");   // only its path is handed on
    for (const int size : { 400, 0 })   // Build 489: Kontakt's hidden window was 0×0
    {
        // In a window of Kalibre's own on the screen, off where it's seen (JUCE's window before, an API move).
        const int high = size == 0 ? 0 : 300;
        testing::OnScreen<NativeEditor> editor ({ -30000.0f, -30000.0f, (float) size, (float) high }, processor, size, high);
        kf::messages::runDispatchLoopUntil (50);

        kf::String said;
        CHECK (kontakt::dropFile (*editor, nki, { 0.75f, 0.5f }, said));
        CHECK (editor->qt.got != nil && String::fromUTF8 ([editor->qt.got UTF8String]) == nki.getFullPathName());
        CHECK_EQ (editor->ni.entered, 0);
        CHECK (said.contains ("KalibreTestQtView"));
        // Across and down Kontakt's view, wherever the window is.
        CHECK (std::abs (editor->qt.at.x - 300.0) < 1.0 && std::abs (editor->qt.at.y - 150.0) < 1.0);
    }
}
