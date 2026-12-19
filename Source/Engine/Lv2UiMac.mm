// Lv2Ui on the Mac (0199 layer 4): an LV2 plug-in's view, its size and a
// watch on it, as JUCE's LV2 hosting had them (NSViewFrameWatcher).
#include "Lv2Ui.h"

#import <AppKit/AppKit.h>

namespace kal::lv2::native
{
void frameSize (void* view, int& width, int& height)
{
    width = height = 0;
    if (view == nullptr) return;
    const NSRect frame = [(NSView*) view frame];
    width = (int) frame.size.width;
    height = (int) frame.size.height;
}

void setFrameSize (void* view, int width, int height)
{
    if (view != nullptr) [(NSView*) view setFrameSize: NSMakeSize (width, height)];
}

struct FrameWatcher::Impl
{
    id token = nil;
};

FrameWatcher::FrameWatcher (void* view, std::function<void()> changed) : impl (std::make_unique<Impl>())
{
    if (view == nullptr) return;
    // Told at once, on the thread that changed it (the message thread), as JUCE's observer was.
    impl->token = [[[NSNotificationCenter defaultCenter] addObserverForName: NSViewFrameDidChangeNotification
                                                                      object: (NSView*) view
                                                                       queue: nil
                                                                  usingBlock: ^(NSNotification*) { if (changed) changed(); }] retain];
}

FrameWatcher::~FrameWatcher()
{
    if (impl->token == nil) return;
    [[NSNotificationCenter defaultCenter] removeObserver: impl->token];
    [impl->token release];
    impl->token = nil;
}
} // namespace kal::lv2::native
