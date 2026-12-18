// The watches of sideways swipes (SwipeWatch.h): each system's own, and a list of them all, so a
// swipe seen in a plug-in's helper (0192) reaches the same watch as one seen in Kalibre's window.
#include "SwipeWatch.h"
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
    std::function<bool (const kf::ui::View&)> holds;   // whether a view on screen is in its area
    std::function<bool (float)> moved;
    std::shared_ptr<void> native;
};

std::vector<Watch*>& watches()   // the message thread's only
{
    static std::vector<Watch*> all;
    return all;
}

Watch* watching (const kf::ui::View& over)
{
    for (auto* w : watches())
        if (w->holds && w->holds (over)) return w;
    return nullptr;
}
} // namespace

// Wherever the view's on screen now: in a window of Kalibre's own, or carried by JUCE
// (the tests', until the bridges go, 0199 layer 7, piece 6).
std::shared_ptr<void> watchSidewaysSwipes (kf::ui::View& area, std::function<bool (float)> moved)
{
    auto place = [&area]() -> std::optional<SwipeArea>
    {
        if (auto* comp = uikf::componentOf (area))
        {
            auto* peer = comp->isShowing() ? comp->getPeer() : nullptr;
            if (peer == nullptr) return std::nullopt;
            const auto r = peer->getAreaCoveredBy (*comp).toFloat();
            return SwipeArea { peer->getNativeHandle(), { r.getX(), r.getY(), r.getWidth(), r.getHeight() } };
        }
        if (auto* own = kf::ui::Window::holding (area))
        {
            auto* system = own->getSystem();
            if (system == nullptr || ! system->onScreen() || ! area.isShowing()) return std::nullopt;
            return SwipeArea { system->nativeParent(), own->areaOf (area) };
        }
        return std::nullopt;
    };
    auto holds = [&area] (const kf::ui::View& over)
    {
        if (! area.isShowing() || ! over.isShowing()) return false;
        for (auto* v = &over; v != nullptr; v = v->parent())
            if (v == &area) return true;
        return false;
    };
    auto* w = new Watch { std::move (holds), moved, watchNativeSwipes (place, moved) };
    watches().push_back (w);
    return std::shared_ptr<void> (w, [] (void* p)
    {
        auto* sw = static_cast<Watch*> (p);
        auto& all = watches();
        all.erase (std::remove (all.begin(), all.end(), sw), all.end());
        delete sw;
    });
}

bool swipedOver (const kf::ui::View& over, float px)
{
    auto* w = watching (over);
    return w != nullptr && w->moved && w->moved (px);
}

bool swipeWatched (const kf::ui::View& over) { return watching (over) != nullptr; }
} // namespace kal
