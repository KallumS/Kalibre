// Kalibre Test Plugin's window on the Mac (View.h): an NSView of its own.
#include "View.h"

#import <AppKit/AppKit.h>

#ifndef KT_VIEW_CLASS
 #define KT_VIEW_CLASS KalibreTestPluginView
#endif

@interface KT_VIEW_CLASS : NSView
@property (nonatomic) kaltest::TestPlugin* plugin;
@property (nonatomic, copy) void (^stretched) (int, int);
@end

@implementation KT_VIEW_CLASS
- (instancetype) initWithFrame: (NSRect) frame
{
    if ((self = [super initWithFrame: frame]) != nil)
    {
        self.wantsLayer = YES;   // a layer of its own
        self.layerContentsRedrawPolicy = NSViewLayerContentsRedrawOnSetNeedsDisplay;
    }
    return self;
}
- (BOOL) isFlipped { return YES; }
- (BOOL) isOpaque { return YES; }
- (BOOL) wantsUpdateLayer { return YES; }
// Drawn again when it's put in a window and when that window's sharpness changes.
- (void) viewDidMoveToWindow { [super viewDidMoveToWindow]; [self setNeedsDisplay: YES]; }
- (void) viewDidChangeBackingProperties { [super viewDidChangeBackingProperties]; [self setNeedsDisplay: YES]; }
- (void) setFrameSize: (NSSize) size
{
    const bool other = ! NSEqualSizes (size, self.frame.size);
    [super setFrameSize: size];
    [self setNeedsDisplay: YES];
    if (other && self.stretched != nil) self.stretched ((int) size.width, (int) size.height);
}

// Its picture painted pixel for pixel at the window's sharpness and given to its layer whole:
// the same pixels every time, wherever it's drawn.
- (void) updateLayer
{
    const NSRect all = self.bounds;
    const CGFloat scale = self.window != nil ? self.window.backingScaleFactor : 2.0;
    const size_t w = (size_t) std::max<CGFloat> (1, std::round (all.size.width * scale)), h = (size_t) std::max<CGFloat> (1, std::round (all.size.height * scale));
    CGColorSpaceRef space = CGColorSpaceCreateWithName (kCGColorSpaceSRGB);
    CGContextRef cg = CGBitmapContextCreate (nullptr, w, h, 8, 0, space, kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Host);
    // Counted from the top left, in points, as the view is.
    CGContextTranslateCTM (cg, 0, (CGFloat) h);
    CGContextScaleCTM (cg, scale, -scale);
    auto fill = [&] (unsigned rgb, CGRect r)
    {
        CGContextSetRGBFillColor (cg, ((rgb >> 16) & 0xff) / 255.0, ((rgb >> 8) & 0xff) / 255.0, (rgb & 0xff) / 255.0, 1.0);
        CGContextFillRect (cg, r);
    };
    const CGFloat W = all.size.width, H = all.size.height;
    fill (0x2b5f8a, CGRectMake (0, 0, W, H));
    fill (0xe8b04a, CGRectMake (0, 0, W, 40));
    // The frame, 3 wide, inside the edges.
    fill (0xe8b04a, CGRectMake (0, 0, W, 3));
    fill (0xe8b04a, CGRectMake (0, H - 3, W, 3));
    fill (0xe8b04a, CGRectMake (0, 0, 3, H));
    fill (0xe8b04a, CGRectMake (W - 3, 0, 3, H));
    NSGraphicsContext* was = NSGraphicsContext.currentContext;
    NSGraphicsContext.currentContext = [NSGraphicsContext graphicsContextWithCGContext: cg flipped: YES];
    NSMutableParagraphStyle* centred = [[NSMutableParagraphStyle alloc] init];
    centred.alignment = NSTextAlignmentCenter;
    NSDictionary* words = @{ NSFontAttributeName: [NSFont systemFontOfSize: 15], NSForegroundColorAttributeName: NSColor.whiteColor, NSParagraphStyleAttributeName: centred };
    auto line = [&] (NSString* text, CGRect area)
    {
        const NSSize size = [text sizeWithAttributes: words];
        [text drawInRect: NSMakeRect (area.origin.x, area.origin.y + std::round ((area.size.height - size.height) / 2), area.size.width, size.height) withAttributes: words];
    };
    line (@"Kalibre Test Plugin", CGRectMake (0, 0, W, H));
    line ([NSString stringWithFormat: @"%d x %d", (int) W, (int) H], CGRectMake (0, H - 40, W, 40));
    NSGraphicsContext.currentContext = was;
    CGImageRef image = CGBitmapContextCreateImage (cg);
    self.layer.contentsScale = scale;
    self.layer.contents = (__bridge id) image;
    CGImageRelease (image);
    CGContextRelease (cg);
    CGColorSpaceRelease (space);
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
        view.stretched = nil;
        [view unregisterDraggedTypes];
        [view removeFromSuperview];
        view = nil;
    }
    void* handle() const override { return (__bridge void*) view; }
    bool inWindow() const override { return view.window != nil; }
    void stretch (std::function<void (int, int)> f) override
    {
        view.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
        view.stretched = ^(int w, int h) { f (w, h); };
    }
    void setSize (int w, int h) override
    {
        [view setFrameSize: NSMakeSize (w, h)];
        [view setNeedsDisplay: YES];
    }
};
} // namespace

NSView* makeTestPluginView (int width, int height, TestPlugin& p)
{
    KT_VIEW_CLASS* view = [[KT_VIEW_CLASS alloc] initWithFrame: NSMakeRect (0, 0, width, height)];
    view.plugin = &p;
    [view registerForDraggedTypes: @[ NSPasteboardTypeFileURL ]];
    return view;
}

void forgetTestPluginView (NSView* v)
{
    if ([v isKindOfClass: KT_VIEW_CLASS.class]) ((KT_VIEW_CLASS*) v).plugin = nullptr;
}

std::unique_ptr<NativeView> makeNativeView (void* parent, int width, int height, TestPlugin& p)
{
    return std::make_unique<MacView> ((__bridge NSView*) parent, width, height, p);
}
} // namespace kaltest
