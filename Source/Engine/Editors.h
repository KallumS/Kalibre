/*
    Editors - opening and closing plug-ins' windows (decision 0056).

    JUCE 9 leaves it to the host to tell a plug-in its window is going
    (editorBeingDeleted) before deleting it. Kalibre didn't, so the plug-in
    went on thinking its old window was open: asked for a new one it gave
    nothing, and a bare generic panel stood in (the "blank" plug-ins when
    another device was added), with a pointer left to a deleted window.
    Every window of a plug-in is opened and closed through here.
*/

#pragma once

#include "Base64.h"
#include "Clock.h"
#include "DeviceInstance.h"
#include "DevicePanel.h"
#include "GenericPanel.h"
#include "Messages.h"

#include <functional>
#include <memory>
#include <optional>

namespace kal::editors
{

// Closes a device's window: its device hears it's going (the panel tells it, as JUCE's
// editorBeingDeleted did).
inline void close (DevicePanel* e) { if (e != nullptr) e->closing(); delete e; }
struct Closer { void operator() (DevicePanel* e) const { close (e); } };
using Owned = std::unique_ptr<DevicePanel, Closer>;

// A device's window, opened from the device (0199 layer 7, piece 5c, step 5): its own
// (a plug-in's, or its kind's panel), or a generic one if it has none. A window it still
// has open somewhere is closed first: a device has one at a time.
inline DevicePanel* open (DeviceInstance& d)
{
    if (auto* old = d.getActiveEditor()) close (old);
    // Not asked first whether it has one: a VST3 can only answer by making its whole window,
    // which Kontakt 8 takes seconds over (UAT 23 December).
    DevicePanel* e = d.createEditorAndMakeActive();
    return e != nullptr ? e : new GenericPanel (d);
}
// The same, but only its own: nullptr if it has none.
inline DevicePanel* openOwn (DeviceInstance& d)
{
    if (auto* old = d.getActiveEditor()) close (old);
    return d.createEditorAndMakeActive();
}

// Whether a device's settings are already these (as text, blockToText's).
inline bool setAlready (DeviceInstance& d, const kf::String& state)
{
    const auto now = d.getStateInformation();
    return kf::base64::blockToText (now.data(), now.size()) == state;
}

// Size limits, whoever's they are (a panel's BoundsConstrainer, the tests' JUCE editor's).
struct Limits
{
    int minWidth = 0, minHeight = 0, maxWidth = 0x3fffffff, maxHeight = 0x3fffffff;
    double aspect = 0;
};

inline std::optional<Limits> limitsOf (DevicePanel& p)
{
    auto* k = p.getConstrainer();
    if (k == nullptr) return std::nullopt;
    return Limits { k->getMinimumWidth(), k->getMinimumHeight(), k->getMaximumWidth(), k->getMaximumHeight(), k->getFixedAspectRatio() };
}
// `want` kept to its limits as its bottom right is dragged (JUCE's checkBounds, no edges to keep it in).
inline void checkSize (DevicePanel& p, kf::draw::IntRect& want)
{
    if (auto* k = p.getConstrainer())
        k->checkBounds (want, p.getBounds(), { 0, 0, 100000, 100000 }, false, false, true, true);
}

} // namespace kal::editors

#include <vector>

namespace kal::editors
{
// A window that closes is emptied and hidden at once, and deleted some seconds
// later (decision 0115): macOS goes on sending a two-finger scroll's glide to the
// window it began over, and Kalibre crashed there when that window had been
// freed (-[NSWindow _latchViewForScrollEvent:]). Empty first: whatever it showed
// (a plug-in's window) is closed by its owner as usual; only the window waits.
// What still waits goes when Kalibre quits (letGoOfAll, as JUCE's DeletedAtShutdown
// did): the app's shutdown and the test program's end call it.
class Retired : private kf::Timer
{
public:
    static inline int delayMs = 10000;   // tests shorten it
    // Any window (one of Kalibre's own, 0197 layer 7), hidden already.
    static void add (std::shared_ptr<void> window, int afterMs = -1)
    {
        if (window == nullptr) return;
        if (afterMs < 0) afterMs = delayMs;
        auto& r = get();
        r.list.push_back ({ std::move (window), kf::time::msCounter() + (std::uint32_t) afterMs });
        r.startTimer (250);
    }
    static size_t waiting() { return instance != nullptr ? instance->list.size() : 0; }   // tests
    // Every window still waiting deleted now, and the list with them (Kalibre quitting).
    static void letGoOfAll() { delete instance; }

private:
    struct Entry { std::shared_ptr<void> window; std::uint32_t at; };
    std::vector<Entry> list;
    static inline Retired* instance = nullptr;
    static Retired& get() { if (instance == nullptr) instance = new Retired(); return *instance; }
    ~Retired() override { stopTimer(); list.clear(); instance = nullptr; }
    void timerCallback() override
    {
        const auto now = kf::time::msCounter();
        list.erase (std::remove_if (list.begin(), list.end(), [now] (const Entry& e) { return (std::int32_t) (now - e.at) >= 0; }), list.end());
        if (list.empty()) stopTimer();
    }
};

// One of Kalibre's own (0197 layer 7): hidden, then kept as JUCE's are.
template <typename W>
inline void retireOwn (std::unique_ptr<W> window, int afterMs = -1)
{
    if (window == nullptr) return;
    window->setVisible (false);
    Retired::add (std::shared_ptr<void> (std::move (window)), afterMs);
}

} // namespace kal::editors
