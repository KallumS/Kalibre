/*
    PluginClip - a window onto a plug-in's window: scaled to fit, and showing
    only the part inside it (decision 0058).

    On the Mac a plug-in's window is a native view. Nothing Kalibre draws can
    cover, clip or scale it: a tall plug-in hung out of the bottom of its
    panel, over the rack's scroll bar and the window's edge. Here it's put
    inside a native view that clips, and scales everything in it the same
    both ways (so it shrinks to fit, never stretched), even a plug-in that
    ignores being asked for another size. Elsewhere it's an ordinary
    component with a transform.

    Also: two-finger swipes sideways over an area (the device rack), even
    over the plug-ins' own windows, which would otherwise take them.
*/

#pragma once
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)

#include <juce_gui_basics/juce_gui_basics.h>

#include "Ui.h"

#include <optional>

#include <functional>
#include <memory>

namespace kal
{

class PluginClip : public juce::Component
{
public:
    PluginClip();
    ~PluginClip() override;

    // What's shown: a component holding the plug-in's window. Not owned; it
    // must outlive this, or be taken out first with setContent (nullptr).
    void setContent (juce::Component*);
    juce::Component* getContent() const { return content; }

    // Where the content's top left is, in this component's coordinates, and
    // how much it's scaled (1: its own size; 0.5: half as wide and as tall).
    void setContentPlacement (juce::Point<int>, float scale);
    // A point in this component, in the content's own units (a drop over the plug-in's window).
    juce::Point<float> toContent (juce::Point<float> p) const { return (p - position.toFloat()) / (scale > 0 ? scale : 1.0f); }

    void resized() override;
    // Put in a window or taken out, or what holds it was (JUCE's
    // parentHierarchyChanged): the rack's panel, a view of Kalibre's own, opens
    // its plug-in's window then if it waited for one (0197 layer 2).
    std::function<void()> onHierarchyChanged;
    void parentHierarchyChanged() override { if (onHierarchyChanged) onHierarchyChanged(); }
    // Whether the plug-in's window can be drawn now: false when it's scrolled out of
    // view or anything it's in is hidden (0142; tests).
    bool contentOnScreen() const;

    struct Native;

private:
    juce::Component* content = nullptr;
    juce::Point<int> position;
    float scale = 1.0f;
    void place();
    std::unique_ptr<Native> native;
};

// Calls `moved` with the distance in pixels (positive: the content should
// move right, as the fingers do) for each sideways two-finger swipe over
// `area`, wherever in it, plug-in windows included; it says whether it used
// it (false: the swipe goes on to whatever is under it). Sideways only: an
// up-and-down swipe goes where it went before. Watching stops when the
// returned handle goes. Nothing happens off the Mac, where the area's own
// mouseWheelMove sees the swipes.
std::shared_ptr<void> watchSidewaysSwipes (juce::Component& area, std::function<bool (float)> moved);
// The same over a view of Kalibre's own (the rack's, 0197 layer 2): wherever it's carried on screen.
std::shared_ptr<void> watchSidewaysSwipes (kf::ui::View& area, std::function<bool (float)> moved);

// A sideways swipe made over a plug-in apart (0192) is seen in its helper, which passes it
// here: given to the watch whose area holds `over`, in `moved`'s pixels. Whether one did and
// used it. `swipeWatched`: whether a watch's area holds `over` (the helper keeps the swipe then).
bool swipedOver (juce::Component& over, float px);
bool swipeWatched (juce::Component& over);
// The same over a view of Kalibre's own (a device's panel, 0199 layer 7, piece 6).
bool swipedOver (const kf::ui::View& over, float px);
bool swipeWatched (const kf::ui::View& over);
// Where a watched area is in the system's window: the system's view it's drawn
// in (an NSView on the Mac) and its place there, in points down from its top left.
struct SwipeArea { void* nativeView = nullptr; juce::Rectangle<float> area; };
// JUCE's part's, while it's on the screen.
std::optional<SwipeArea> swipeAreaOf (juce::Component&);
// Each system's own watch of the swipes it's given (SwipeWatch.cpp keeps the list).
// `area` is asked where to watch each time (none: not on screen now): in JUCE's
// window or in Kalibre's own (0197 layer 7).
std::shared_ptr<void> watchNativeSwipes (std::function<std::optional<SwipeArea>()> area, std::function<bool (float)> moved);

#if KF_LINUX
// X's errors (a plug-in's window gone, a size it can't take) noted and passed
// over: X's own handler ends the program (0139). Set as Kalibre starts, and
// again before Kalibre's own X calls, in case a plug-in left its own in place.
void keepXErrorsQuiet();
#endif

} // namespace kal
