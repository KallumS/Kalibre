// The watches of sideways swipes (PluginClip.h): each system's own, and a list of them all, so a
// swipe seen in a plug-in's helper (0192) reaches the same watch as one seen in Kalibre's window.
#include "PluginClip.h"
#include "UiJuce.h"

#include <algorithm>
#include <vector>

namespace kal
{
namespace
{
struct Watch
{
    std::function<juce::Component*()> area;   // the JUCE part watched: asked each time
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
        if (auto* a = w->area ? w->area() : nullptr)
            if (a->isShowing() && (a == &over || a->isParentOf (&over))) return w;
    return nullptr;
}
} // namespace

static std::shared_ptr<void> watchArea (std::function<juce::Component*()> area, std::function<bool (float)> moved)
{
    auto* w = new Watch { area, moved, watchNativeSwipes (area, moved) };
    watches().push_back (w);
    return std::shared_ptr<void> (w, [] (void* p)
    {
        auto* sw = static_cast<Watch*> (p);
        auto& all = watches();
        all.erase (std::remove (all.begin(), all.end(), sw), all.end());
        delete sw;
    });
}

std::shared_ptr<void> watchSidewaysSwipes (juce::Component& area, std::function<bool (float)> moved)
{
    juce::Component::SafePointer<juce::Component> safe (&area);
    return watchArea ([safe] { return safe.getComponent(); }, std::move (moved));
}

// A view of Kalibre's own: the JUCE part carrying it on screen now (0197 layer 2).
std::shared_ptr<void> watchSidewaysSwipes (kf::ui::View& area, std::function<bool (float)> moved)
{
    return watchArea ([&area] { return uikf::componentOf (area); }, std::move (moved));
}

bool swipedOver (juce::Component& over, float px)
{
    auto* w = watching (over);
    return w != nullptr && w->moved && w->moved (px);
}

bool swipeWatched (juce::Component& over) { return watching (over) != nullptr; }
} // namespace kal
