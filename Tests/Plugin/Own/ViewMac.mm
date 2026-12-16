// Kalibre Test Plugin's window on the Mac (View.h): an NSView of its own.
#include "View.h"

#import <AppKit/AppKit.h>

#ifndef KT_VIEW_CLASS
 #define KT_VIEW_CLASS KalibreTestPluginView
#endif

@interface KT_VIEW_CLASS : NSView
@property (nonatomic) kaltest::TestPlugin* plugin;
@end

@implementation KT_VIEW_CLASS
- (BOOL) isFlipped { return YES; }
- (BOOL) isOpaque { return YES; }

- (void) drawRect: (NSRect) dirty
{
    (void) dirty;
    const NSRect all = self.bounds;
    auto colour = [] (unsigned rgb) { return [NSColor colorWithSRGBRed: ((rgb >> 16) & 0xff) / 255.0 green: ((rgb >> 8) & 0xff) / 255.0 blue: (rgb & 0xff) / 255.0 alpha: 1.0]; };
    [colour (0x2b5f8a) setFill];
    NSRectFill (all);
    [colour (0xe8b04a) setFill];
    NSRectFill (NSMakeRect (0, 0, all.size.width, 40));
    // The frame, 3 wide, inside the edges.
    NSRectFill (NSMakeRect (0, 0, all.size.width, 3));
    NSRectFill (NSMakeRect (0, all.size.height - 3, all.size.width, 3));
    NSRectFill (NSMakeRect (0, 0, 3, all.size.height));
    NSRectFill (NSMakeRect (all.size.width - 3, 0, 3, all.size.height));
    NSMutableParagraphStyle* centred = [[NSMutableParagraphStyle alloc] init];
    centred.alignment = NSTextAlignmentCenter;
    NSDictionary* words = @{ NSFontAttributeName: [NSFont systemFontOfSize: 15], NSForegroundColorAttributeName: NSColor.whiteColor, NSParagraphStyleAttributeName: centred };
    auto line = [&] (NSString* s, NSRect area)
    {
        const NSSize size = [s sizeWithAttributes: words];
        [s drawInRect: NSMakeRect (area.origin.x, area.origin.y + (area.size.height - size.height) / 2, area.size.width, size.height) withAttributes: words];
    };
    line (@"Kalibre Test Plugin", all);
    line ([NSString stringWithFormat: @"%d x %d", (int) all.size.width, (int) all.size.height], NSMakeRect (0, all.size.height - 40, all.size.width, 40));
}

- (NSDragOperation) draggingEntered: (id<NSDraggingInfo>) info { (void) info; return NSDragOperationCopy; }
- (NSDragOperation) draggingUpdated: (id<NSDraggingInfo>) info { (void) info; return NSDragOperationCopy; }
- (BOOL) prepareForDragOperation: (id<NSDraggingInfo>) info { (void) info; return YES; }
- (BOOL) performDragOperation: (id<NSDraggingInfo>) info
{
    NSArray<NSURL*>* urls = [[info draggingPasteboard] readObjectsForClasses: @[ NSURL.class ] options: @{ NSPasteboardURLReadingFileURLsOnlyKey: @YES }];
    if (urls.count == 0 || self.plugin == nullptr) return NO;
    auto* plugin = self.plugin;
    std::string path = urls.firstObject.path.UTF8String;
    kaltest::later ([plugin, path] { plugin->dropped = path; });
    return YES;
}
@end

namespace kaltest
{
namespace
{
struct MacView final : NativeView
{
    KT_VIEW_CLASS* view = nil;
    MacView (NSView* parent, int w, int h, TestPlugin& p)
    {
        view = [[KT_VIEW_CLASS alloc] initWithFrame: NSMakeRect (0, 0, w, h)];
        view.plugin = &p;
        [view registerForDraggedTypes: @[ NSPasteboardTypeFileURL ]];
        [parent addSubview: view];
    }
    ~MacView() override
    {
        view.plugin = nullptr;
        [view unregisterDraggedTypes];
        [view removeFromSuperview];
        view = nil;
    }
    void setSize (int w, int h) override
    {
        [view setFrameSize: NSMakeSize (w, h)];
        [view setNeedsDisplay: YES];
    }
};
} // namespace

std::unique_ptr<NativeView> makeNativeView (void* parent, int width, int height, TestPlugin& p)
{
    return std::make_unique<MacView> ((__bridge NSView*) parent, width, height, p);
}
} // namespace kaltest
