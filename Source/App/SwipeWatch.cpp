// The watches of sideways swipes (PluginClip.h): each system's own, and a list of them all, so a
// swipe seen in a plug-in's helper (0192) reaches the same watch as one seen in Kalibre's window.
#include "PluginClip.h"

#include <algorithm>
#include <vector>

namespace kal
{
namespace
{
struct Watch
{
    juce::Component::SafePointer<juce::Component> area;
    std::function<bool (float)> moved;
    std::shared_ptr<void> native;
};

std::vector<Watch*>& watches()   // the message thread's only
{
    static std::vector<Watch*> all;
    return all;
}

Watch* watching (juce::Component& over)
{
    for (auto* w : watches())
        if (auto* a = w->area.getComponent())
            if (a->isShowing() && (a == &over || a->isParentOf (&over))) return w;
    return nullptr;
}
} // namespace

std::shared_ptr<void> watchSidewaysSwipes (juce::Component& area, std::function<bool (float)> moved)
{
    auto* w = new Watch { &area, moved, watchNativeSwipes (area, moved) };
    watches().push_back (w);
    return std::shared_ptr<void> (w, [] (void* p)
    {
        auto* sw = static_cast<Watch*> (p);
        auto& all = watches();
        all.erase (std::remove (all.begin(), all.end(), sw), all.end());
        delete sw;
    });
}

bool swipedOver (juce::Component& over, float px)
{
    auto* w = watching (over);
    return w != nullptr && w->moved && w->moved (px);
}

bool swipeWatched (juce::Component& over) { return watching (over) != nullptr; }
} // namespace kal
