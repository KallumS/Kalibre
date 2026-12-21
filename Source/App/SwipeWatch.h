/*
    SwipeWatch - two-finger swipes sideways over an area (the device rack),
    even over the plug-ins' own windows, which would otherwise take them; and
    on Linux, X's errors kept from ending Kalibre.

    (The rack's PluginClip, decision 0058, which held a plug-in's window cut
    and shrunk, went in 0199 layer 7, piece 6: Kalibre's own window cuts and
    shrinks it now, kf::ui::Hosted::cutTo.)
*/

#pragma once
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "Draw.h"
#include "Ui.h"

#include <functional>
#include <memory>
#include <optional>

namespace kal
{

// Calls `moved` with the distance in pixels (positive: the content should
// move right, as the fingers do) for each sideways two-finger swipe over
// `area`, wherever in it, plug-in windows included; it says whether it used
// it (false: the swipe goes on to whatever is under it). Sideways only: an
// up-and-down swipe goes where it went before. Watching stops when the
// returned handle goes. Nothing happens off the Mac, where the area's own
// mouseWheel sees the swipes. The area is a view of Kalibre's own, wherever
// it's on the screen (in a window of Kalibre's own, or carried by JUCE in the tests).
std::shared_ptr<void> watchSidewaysSwipes (kf::ui::View& area, std::function<bool (float)> moved);

// A sideways swipe made over a plug-in apart (0192) is seen in its helper, which passes it
// here: given to the watch whose area holds `over`, in `moved`'s pixels. Whether one did and
// used it. `swipeWatched`: whether a watch's area holds `over` (the helper keeps the swipe then).
bool swipedOver (const kf::ui::View& over, float px);
bool swipeWatched (const kf::ui::View& over);
// Where a watched area is in the system's window: the system's view it's drawn
// in (an NSView on the Mac) and its place there, in points down from its top left.
struct SwipeArea { void* nativeView = nullptr; kf::draw::Rect area; };
// Each system's own watch of the swipes it's given (SwipeWatch.cpp keeps the list).
// `area` is asked where to watch each time (none: not on screen now).
std::shared_ptr<void> watchNativeSwipes (std::function<std::optional<SwipeArea>()> area, std::function<bool (float)> moved);

#if KF_LINUX
// X's errors (a plug-in's window gone, a size it can't take) noted and passed
// over: X's own handler ends the program (0139). Set as Kalibre starts, and
// again before Kalibre's own X calls, in case a plug-in left its own in place.
void keepXErrorsQuiet();
#endif

} // namespace kal
