// A file handed to a plug-in's window as if dropped on it (decision 0182): the
// Mac's dragging calls made on the view that takes files, with a pasteboard
// holding the file, as Finder's drop would. Kontakt loads an .nki so, as
// the orchestral DAW has it do, and its window needn't be where the musician can see it.

#include "KontaktLoad.h"

#import <AppKit/AppKit.h>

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

NSView* firstTakingFiles (NSView* v)
{
    if (takesFiles (v)) return v;
    for (NSView* s in [v subviews])
        if (auto* f = firstTakingFiles (s)) return f;
    return nil;
}
} // namespace

bool dropFile (juce::AudioProcessorEditor& editor, const juce::File& file, juce::Point<float> where, juce::String& said)
{
    auto* peer = editor.getPeer();
    if (peer == nullptr) return false;
    auto* root = (NSView*) peer->getNativeHandle();
    if (root == nil || [root window] == nil) return false;

    // The point, in the window's view (JUCE's views count from the top left, as `root` does).
    auto& top = peer->getComponent();
    const auto local = top.getLocalPoint (&editor, juce::Point<float> (editor.getWidth() * where.x, editor.getHeight() * where.y));
    NSPoint inRoot = NSMakePoint (local.x, [root isFlipped] ? local.y : [root bounds].size.height - local.y);

    // The deepest view there that takes files, or failing that the first in the window that does.
    NSView* target = [root hitTest: [root convertPoint: inRoot toView: [root superview]]];
    while (target != nil && target != root && ! takesFiles (target)) target = [target superview];
    if (target == nil || ! takesFiles (target)) target = firstTakingFiles (root);
    if (target == nil) { said = "no view in its window takes files"; return false; }

    NSURL* url = [NSURL fileURLWithPath: [NSString stringWithUTF8String: file.getFullPathName().toRawUTF8()]];
    NSPasteboard* pb = [NSPasteboard pasteboardWithUniqueName];
    [pb clearContents];
    [pb writeObjects: @[ url ]];
    [pb setPropertyList: @[ [url path] ] forType: @"NSFilenamesPboardType"];

    KalibreDropInfo* info = [[KalibreDropInfo alloc] init];
    info->pasteboard = pb;
    info->window = [root window];
    info->location = [root convertPoint: inRoot toView: nil];
    info.numberOfValidItemsForDrop = 1;

    NSDragOperation op = NSDragOperationNone;
    BOOL performed = NO;
    if ([target respondsToSelector: @selector (draggingEntered:)]) op = [(id<NSDraggingDestination>) target draggingEntered: info];
    if ([target respondsToSelector: @selector (draggingUpdated:)]) op = [(id<NSDraggingDestination>) target draggingUpdated: info];
    BOOL ready = ! [target respondsToSelector: @selector (prepareForDragOperation:)] || [(id<NSDraggingDestination>) target prepareForDragOperation: info];
    if (ready && [target respondsToSelector: @selector (performDragOperation:)]) performed = [(id<NSDraggingDestination>) target performDragOperation: info];
    if ([target respondsToSelector: @selector (concludeDragOperation:)]) [(id<NSDraggingDestination>) target concludeDragOperation: info];
    [pb releaseGlobally];

    said = "dropped on " + juce::String::fromUTF8 ([NSStringFromClass ([target class]) UTF8String]) + (performed ? ", which took it" : ", which said no")
         + (op == NSDragOperationNone ? " (it offered no operation)" : "");
    return true;   // whether Kontakt loaded it is seen in its state, as the orchestral DAW finds
}

} // namespace kal::kontakt
