// A file handed to a plug-in's window as if dropped on it (decision 0182): the
// Mac's dragging calls made on the view that takes files, with a pasteboard
// holding the file, as Finder's drop would. Kontakt loads an .nki so, as
// the orchestral DAW has it do, and its window needn't be where the musician can see it.

#include "KontaktLoad.h"
#include "PluginApart.h"

#include "DevicePanel.h"
#include "NativeChild.h"
#include "UiJuce.h"
#include "Window.h"

#import <AppKit/AppKit.h>
#include <functional>

@interface KalibreDropInfo : NSObject <NSDraggingInfo>
{
@public
    NSPasteboard* pasteboard;
    NSPoint location;
    NSWindow* window;
}
@property NSDraggingFormation draggingFormation;
@property BOOL animatesToDestination;
@property NSInteger numberOfValidItemsForDrop;
@property (readonly) NSSpringLoadingHighlight springLoadingHighlight;
@end

@implementation KalibreDropInfo
@synthesize draggingFormation, animatesToDestination, numberOfValidItemsForDrop;
- (NSSpringLoadingHighlight) springLoadingHighlight { return NSSpringLoadingHighlightNone; }
- (NSWindow*) draggingDestinationWindow { return window; }
- (NSDragOperation) draggingSourceOperationMask { return NSDragOperationCopy | NSDragOperationGeneric | NSDragOperationLink; }
- (NSPoint) draggingLocation { return location; }
- (NSPoint) draggedImageLocation { return location; }
- (NSImage*) draggedImage { return nil; }
- (NSPasteboard*) draggingPasteboard { return pasteboard; }
- (id) draggingSource { return nil; }
- (NSInteger) draggingSequenceNumber { return 4242; }
- (void) slideDraggedImageTo: (NSPoint) p { (void) p; }
- (NSArray<NSString*>*) namesOfPromisedFilesDroppedAtDestination: (NSURL*) u { (void) u; return nil; }
- (void) resetSpringLoading {}
- (void) enumerateDraggingItemsWithOptions: (NSDraggingItemEnumerationOptions) options
                                   forView: (NSView*) view
                                   classes: (NSArray<Class>*) classes
                             searchOptions: (NSDictionary<NSPasteboardReadingOptionKey, id>*) searchOptions
                                usingBlock: (void (^) (NSDraggingItem*, NSInteger, BOOL*)) block
{
    (void) options; (void) view;
    NSArray* objects = [pasteboard readObjectsForClasses: classes options: searchOptions];
    BOOL stop = NO;
    NSInteger i = 0;
    for (id o in objects)
    {
        NSDraggingItem* item = [[NSDraggingItem alloc] initWithPasteboardWriter: o];
        block (item, i++, &stop);
        if (stop) break;
    }
}
@end

namespace kal::kontakt
{
namespace
{
bool takesFiles (NSView* v)
{
    for (NSPasteboardType t in [v registeredDraggedTypes])
        if ([t isEqualToString: NSPasteboardTypeFileURL] || [t isEqualToString: @"NSFilenamesPboardType"]
            || [t isEqualToString: NSPasteboardTypeURL])
            return true;
    return false;
}

// The plug-in's innermost view that takes files, under `v`, never `v` itself: the window's own
// view is Kalibre's (JUCE's), which takes files too. Kontakt 8's is a Qt view inside NI's own
// (tried on the musician's Mac: dropped on NI's, Kontakt offered nothing; on Qt's, it loaded).
NSView* innermostTakingFiles (NSView* v)
{
    for (NSView* s in [v subviews])
    {
        if ([s isHidden]) continue;
        if (auto* deeper = innermostTakingFiles (s)) return deeper;
        if (takesFiles (s)) return s;
    }
    return nil;
}
} // namespace

bool dropFile (DevicePanel& editor, const kf::File& file, juce::Point<float> where, kf::String& said)
{
    // A plug-in apart (0192): its own view is in its helper, which drops it there, this same way.
    if (auto* apart = dynamic_cast<PluginApartEditor*> (&editor))
    {
        juce::String heard;   // the engine's editor is JUCE's
        const bool ok = apart->dropFile (toJuce (file), where, heard);
        said = own (heard);
        return ok;
    }
    // The plug-in's own view that takes files, inside this editor's (the window may be Kalibre's
    // main one, with other plug-ins' views in it); the point `where` across and down it.
    // That's the native view in the panel (as JUCE's NSViewComponent was), the plug-in's views in it.
    NSView* pluginsView = nil;
    std::function<void (kf::ui::View&)> find = [&] (kf::ui::View& v)
    {
        for (auto* ch : v.children())
        {
            if (pluginsView != nil) return;
            if (auto* nc = dynamic_cast<kf::ui::NativeChild*> (ch); nc != nullptr && nc->handle() != nullptr) pluginsView = (__bridge NSView*) nc->handle();
            else find (*ch);
        }
    };
    find (editor);
    // Else the window it's in: Kalibre's own, or JUCE's where JUCE carries it (until step 5).
    NSView* root = pluginsView;
    if (root == nil)
    {
        if (auto* w = kf::ui::Window::holding (editor); w != nullptr && w->getSystem() != nullptr)
            root = (__bridge NSView*) w->getSystem()->nativeParent();
        else if (auto* carrier = uikf::componentOf (editor); carrier != nullptr && carrier->getPeer() != nullptr)
            root = (__bridge NSView*) carrier->getPeer()->getNativeHandle();
    }
    if (root == nil || [root window] == nil) return false;
    NSView* target = innermostTakingFiles (root);
    if (target == nil) { said = "no view in its window takes files"; return false; }
    const NSRect b = [target bounds];
    const NSPoint inTarget = NSMakePoint (b.origin.x + b.size.width * where.x,
                                          b.origin.y + b.size.height * ([target isFlipped] ? where.y : 1.0f - where.y));

    NSURL* url = [NSURL fileURLWithPath: [NSString stringWithUTF8String: file.getFullPathName().toRawUTF8()]];
    NSPasteboard* pb = [NSPasteboard pasteboardWithUniqueName];
    [pb clearContents];
    [pb writeObjects: @[ url ]];
    [pb setPropertyList: @[ [url path] ] forType: @"NSFilenamesPboardType"];

    KalibreDropInfo* info = [[KalibreDropInfo alloc] init];
    info->pasteboard = pb;
    info->window = [root window];
    info->location = [target convertPoint: inTarget toView: nil];
    info.numberOfValidItemsForDrop = 1;

    NSDragOperation op = NSDragOperationNone;
    BOOL performed = NO;
    if ([target respondsToSelector: @selector (draggingEntered:)]) op = [(id<NSDraggingDestination>) target draggingEntered: info];
    if ([target respondsToSelector: @selector (draggingUpdated:)]) op = [(id<NSDraggingDestination>) target draggingUpdated: info];
    BOOL ready = ! [target respondsToSelector: @selector (prepareForDragOperation:)] || [(id<NSDraggingDestination>) target prepareForDragOperation: info];
    if (ready && [target respondsToSelector: @selector (performDragOperation:)]) performed = [(id<NSDraggingDestination>) target performDragOperation: info];
    if ([target respondsToSelector: @selector (concludeDragOperation:)]) [(id<NSDraggingDestination>) target concludeDragOperation: info];
    [pb releaseGlobally];

    said = "dropped on " + kf::String::fromUTF8 ([NSStringFromClass ([target class]) UTF8String]) + (performed ? ", which took it" : ", which said no")
         + (op == NSDragOperationNone ? " (it offered no operation)" : "");
    return true;   // whether Kontakt loaded it is seen in its state, as the orchestral DAW finds
}

} // namespace kal::kontakt
