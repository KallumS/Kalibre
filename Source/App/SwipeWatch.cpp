// The watches of sideways swipes (PluginClip.h): each system's own, and a list of them all, so a
// swipe seen in a plug-in's helper (0192) reaches the same watch as one seen in Kalibre's window.
#include "PluginClip.h"
#include "UiJuce.h"
#include "Window.h"

#include <algorithm>
#include <vector>

namespace kal
{
namespace
{
struct Watch
{
    std::function<std::optional<SwipeArea>()> place;   // where it is now, asked each time
    std::function<bool (juce::Component&)> holds;       // whether a JUCE part on screen is in it
    std::function<bool (const kf::ui::View&)> holdsView;   // whether a view of Kalibre's own on screen is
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
        if (w->holds && w->holds (over)) return w;
    return nullptr;
}

// Whether a JUCE part is held within a view, in a uikf::Foreign under it (a
// plug-in's window in the rack, in Kalibre's own window, 0197 layer 7).
bool heldIn (const kf::ui::View& v, juce::Component& over)
{
    if (! v.isVisible()) return false;
    if (auto* f = dynamic_cast<const uikf::Foreign*> (&v))
        return &f->component == &over || f->component.isParentOf (&over);
    for (auto* k : v.children())
        if (heldIn (*k, over)) return true;
    return false;
}
} // namespace

std::optional<SwipeArea> swipeAreaOf (juce::Component& c)
{
    if (! c.isShowing()) return std::nullopt;
    auto* peer = c.getPeer();
    if (peer == nullptr) return std::nullopt;
    return SwipeArea { peer->getNativeHandle(), peer->getAreaCoveredBy (c).toFloat() };
}

static std::shared_ptr<void> watchArea (std::function<std::optional<SwipeArea>()> place, std::function<bool (juce::Component&)> holds,
                                        std::function<bool (float)> moved)
{
    auto* w = new Watch { place, std::move (holds), {}, moved, watchNativeSwipes (place, moved) };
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
    return watchArea ([safe]() -> std::optional<SwipeArea> { return safe != nullptr ? swipeAreaOf (*safe) : std::nullopt; },
                      [safe] (juce::Component& over) { return safe != nullptr && safe->isShowing() && (safe == &over || safe->isParentOf (&over)); },
                      std::move (moved));
}

// A view of Kalibre's own (0197 layer 2): wherever it's on screen now, in JUCE's
// window (its carrier) or in Kalibre's own (layer 7).
std::shared_ptr<void> watchSidewaysSwipes (kf::ui::View& area, std::function<bool (float)> moved)
{
    auto place = [&area]() -> std::optional<SwipeArea>
    {
        if (auto* comp = uikf::componentOf (area)) return swipeAreaOf (*comp);
        if (auto* own = kf::ui::Window::holding (area))
        {
            auto* system = own->getSystem();
            if (system == nullptr || ! system->onScreen() || ! area.isShowing()) return std::nullopt;
            const auto r = own->areaOf (area);
            return SwipeArea { system->nativeParent(), { r.x, r.y, r.w, r.h } };
        }
        return std::nullopt;
    };
    auto holds = [&area] (juce::Component& over)
    {
        if (auto* comp = uikf::componentOf (area)) return comp->isShowing() && (comp == &over || comp->isParentOf (&over));
        return kf::ui::Window::holding (area) != nullptr && area.isShowing() && heldIn (area, over);
    };
    auto made = watchArea (place, holds, std::move (moved));
    static_cast<Watch*> (made.get())->holdsView = [&area] (const kf::ui::View& over)
    {
        if (! area.isShowing() || ! over.isShowing()) return false;
        for (auto* v = &over; v != nullptr; v = v->parent())
            if (v == &area) return true;
        return false;
    };
    return made;
}

bool swipedOver (juce::Component& over, float px)
{
    auto* w = watching (over);
    return w != nullptr && w->moved && w->moved (px);
}

bool swipeWatched (juce::Component& over) { return watching (over) != nullptr; }

namespace
{
Watch* watchingView (const kf::ui::View& over)
{
    // Carried by JUCE: the JUCE part's watch; else a view's whose area holds it.
    if (auto* comp = uikf::componentOf (over)) return watching (*comp);
    for (auto* w : watches())
        if (w->holdsView && w->holdsView (over)) return w;
    return nullptr;
}
} // namespace

bool swipedOver (const kf::ui::View& over, float px)
{
    auto* w = watchingView (over);
    return w != nullptr && w->moved && w->moved (px);
}

bool swipeWatched (const kf::ui::View& over) { return watchingView (over) != nullptr; }
} // namespace kal
