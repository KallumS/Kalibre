// The Mac's watch of sideways swipes (SwipeWatch.h): seen before any view
// takes them, a plug-in's own included.
#include "Maths.h"
#include "SwipeWatch.h"

#import <AppKit/AppKit.h>

#include <cmath>

namespace kal
{
//==============================================================================
namespace
{
struct SwipeWatch
{
    std::function<std::optional<SwipeArea>()> area;
    std::function<bool (float)> moved;
    id monitor = nil;
    bool decided = false, sideways = false;
    CGFloat seenX = 0, seenY = 0;

    // Is this swipe, as a whole, sideways? Decided once at its start, so a
    // swipe up the screen that drifts a little doesn't move the rack.
    bool isSideways (NSEvent* e)
    {
        const auto phase = [e phase], momentum = [e momentumPhase];
        const CGFloat dx = [e scrollingDeltaX], dy = [e scrollingDeltaY];
        if (phase == NSEventPhaseNone && momentum == NSEventPhaseNone)
            return std::abs (dx) > std::abs (dy);   // a mouse's wheel, event by event
        if ((phase & (NSEventPhaseMayBegin | NSEventPhaseBegan)) != 0) { decided = false; seenX = seenY = 0; }
        if (! decided && momentum == NSEventPhaseNone)
        {
            seenX += std::abs (dx);
            seenY += std::abs (dy);
            if (seenX + seenY < 2.0) return false;
            decided = true;
            sideways = seenX > seenY;
        }
        return decided && sideways;
    }

    NSEvent* handle (NSEvent* e)
    {
        const auto place = area ? area() : std::nullopt;
        if (! place || place->nativeView == nullptr || ! moved) return e;
        NSView* view = (NSView*) place->nativeView;
        if ([e window] == nil || [e window] != [view window]) return e;
        const NSPoint p = [view convertPoint: [e locationInWindow] fromView: nil];   // JUCE's view and Kalibre's own count from the top left
        const auto& r = place->area;
        if (p.x < r.x || p.y < r.y || p.x >= r.x + r.w || p.y >= r.y + r.h) return e;
        if (! isSideways (e)) return e;
        // Trackpads give points; a wheel gives lines.
        const float px = (float) [e scrollingDeltaX] * ([e hasPreciseScrollingDeltas] ? 1.0f : 16.0f);
        return moved (px) ? nil : e;
    }
};
} // namespace

std::shared_ptr<void> watchNativeSwipes (std::function<std::optional<SwipeArea>()> area, std::function<bool (float)> moved)
{
    auto* w = new SwipeWatch();
    w->area = std::move (area);
    w->moved = std::move (moved);
    w->monitor = [NSEvent addLocalMonitorForEventsMatchingMask: NSEventMaskScrollWheel
                                                       handler: ^NSEvent* (NSEvent* e) { return w->handle (e); }];
    [w->monitor retain];
    return std::shared_ptr<void> (w, [] (void* p)
    {
        auto* sw = static_cast<SwipeWatch*> (p);
        if (sw->monitor != nil) { [NSEvent removeMonitor: sw->monitor]; [sw->monitor release]; }
        delete sw;
    });
}
} // namespace kal
