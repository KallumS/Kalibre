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

#include "Clock.h"
#include "DeviceInstance.h"
#include "DevicePanel.h"
#include "OwnProcessor.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include "Messages.h"

#include <memory>

namespace kal::editors
{

// Closes a device's window: its device hears it's going (the panel tells it, as JUCE's
// editorBeingDeleted did).
inline void close (DevicePanel* e) { delete e; }
struct Closer { void operator() (DevicePanel* e) const { close (e); } };
using Owned = std::unique_ptr<DevicePanel, Closer>;

// A device with no window of its own: JUCE's generic list of its controls (made on JUCE's
// view of it), in a panel of Kalibre's own, until JUCE's view goes (0199 layer 7, piece
// 5c, step 5, part 4). Resizable, at the size JUCE's gives itself.
class GenericPanel final : public DevicePanel
{
public:
    explicit GenericPanel (DeviceInstance& d)
        : DevicePanel (d), inner (std::make_unique<juce::GenericAudioProcessorEditor> (d.juceFace()))
    {
        setOpaque (true);
        addAndMakeVisible (*inner);
        setResizable (true, false);
        setSize (inner->getWidth(), inner->getHeight());
    }
    void resized() override { inner->setBounds (getLocalBounds()); }
private:
    std::unique_ptr<juce::GenericAudioProcessorEditor> inner;
};

// A device's window, opened from the device (0199 layer 7, piece 5c, step 5): its own
// (a plug-in's, or its kind's panel), or a generic one if it has none. A window it still
// has open somewhere is closed first: a device has one at a time.
inline DevicePanel* open (DeviceInstance& d)
{
    if (auto* old = d.getActiveEditor()) close (old);
    DevicePanel* e = d.hasEditor() ? d.createEditorAndMakeActive() : nullptr;
    return e != nullptr ? e : new GenericPanel (d);
}

// JUCE's hosting's own windows, for the tests that compare Kalibre's with it (until piece 8):
// the plug-in told first, as JUCE 9 leaves to the host.
inline void close (juce::AudioProcessorEditor* e)
{
    if (e == nullptr) return;
    e->processor.editorBeingDeleted (e);
    delete e;
}
struct JuceCloser { void operator() (juce::AudioProcessorEditor* e) const { close (e); } };
using JuceOwned = std::unique_ptr<juce::AudioProcessorEditor, JuceCloser>;
inline juce::AudioProcessorEditor* open (juce::AudioProcessor& p)
{
    if (auto* old = p.getActiveEditor()) close (old);
    juce::AudioProcessorEditor* e = p.hasEditor() ? p.createEditorAndMakeActive() : nullptr;
    return e != nullptr ? e : new juce::GenericAudioProcessorEditor (p);
}

// Either kind, where a window holds whichever it's given (kal::PluginWindow, the theme's
// questions stepping plug-ins aside): a device's panel, or JUCE's hosting's editor.
inline bool isDeviceWindow (const juce::Component* c)
{
    return dynamic_cast<const DevicePanel*> (c) != nullptr || dynamic_cast<const juce::AudioProcessorEditor*> (c) != nullptr;
}
inline bool isResizable (const juce::Component& c)
{
    if (auto* p = dynamic_cast<const DevicePanel*> (&c)) return p->isResizable();
    if (auto* e = dynamic_cast<const juce::AudioProcessorEditor*> (&c)) return e->isResizable();
    return false;
}
inline juce::ComponentBoundsConstrainer* constrainerOf (juce::Component& c)
{
    if (auto* p = dynamic_cast<DevicePanel*> (&c)) return p->getConstrainer();
    if (auto* e = dynamic_cast<juce::AudioProcessorEditor*> (&c)) return e->getConstrainer();
    return nullptr;
}
inline void close (juce::Component* c)
{
    if (auto* p = dynamic_cast<DevicePanel*> (c)) close (p);
    else if (auto* e = dynamic_cast<juce::AudioProcessorEditor*> (c)) close (e);
    else delete c;
}
struct AnyCloser { void operator() (juce::Component* c) const { close (c); } };
using AnyOwned = std::unique_ptr<juce::Component, AnyCloser>;
inline void setScaleFactor (juce::Component& c, float s)
{
    if (auto* p = dynamic_cast<DevicePanel*> (&c)) p->setScaleFactor (s);
    else if (auto* e = dynamic_cast<juce::AudioProcessorEditor*> (&c)) e->setScaleFactor (s);
}

// JUCE's processor, or JUCE's face for a device of Kalibre's own (a plug-in apart's helper
// holds one, until part 4): whether it has a window, and opening it. The face opens none
// itself now: its device's is asked.
inline bool hasWindow (juce::AudioProcessor& p)
{
    if (auto* face = dynamic_cast<OwnProcessor*> (&p)) return face->device().hasEditor();
    return p.hasEditor();
}
inline juce::Component* openAny (juce::AudioProcessor& p)
{
    if (auto* face = dynamic_cast<OwnProcessor*> (&p)) return open (face->device());
    return open (p);
}

} // namespace kal::editors

#include <juce_gui_basics/juce_gui_basics.h>
#include <vector>

namespace kal::editors
{
// A window that closes is emptied and hidden at once, and deleted some seconds
// later (decision 0115): macOS goes on sending a two-finger scroll's glide to the
// window it began over, and Kalibre crashed there when that window had been
// freed (-[NSWindow _latchViewForScrollEvent:]). Empty first: whatever it showed
// (a plug-in's window) is closed by its owner as usual; only the window waits.
class Retired : private kf::Timer, private juce::DeletedAtShutdown
{
public:
    static inline int delayMs = 10000;   // tests shorten it
    static void add (std::unique_ptr<juce::Component> window, int afterMs = -1)
    {
        if (window == nullptr) return;
        window->setVisible (false);
        add (std::shared_ptr<void> (std::move (window)), afterMs);
    }
    // Any window (one of Kalibre's own, 0197 layer 7), hidden already.
    static void add (std::shared_ptr<void> window, int afterMs = -1)
    {
        if (window == nullptr) return;
        if (afterMs < 0) afterMs = delayMs;
        auto& r = get();
        r.list.push_back ({ std::move (window), kf::time::msCounter() + (juce::uint32) afterMs });
        r.startTimer (250);
    }
    static size_t waiting() { return instance != nullptr ? instance->list.size() : 0; }   // tests

private:
    struct Entry { std::shared_ptr<void> window; juce::uint32 at; };
    std::vector<Entry> list;
    static inline Retired* instance = nullptr;
    static Retired& get() { if (instance == nullptr) instance = new Retired(); return *instance; }
    ~Retired() override { stopTimer(); list.clear(); instance = nullptr; }
    void timerCallback() override
    {
        const auto now = kf::time::msCounter();
        list.erase (std::remove_if (list.begin(), list.end(), [now] (const Entry& e) { return (juce::int32) (now - e.at) >= 0; }), list.end());
        if (list.empty()) stopTimer();
    }
};

inline void retire (std::unique_ptr<juce::Component> window, int afterMs = -1) { Retired::add (std::move (window), afterMs); }
// One of Kalibre's own (0197 layer 7): hidden, then kept as JUCE's are.
template <typename W>
inline void retireOwn (std::unique_ptr<W> window, int afterMs = -1)
{
    if (window == nullptr) return;
    window->setVisible (false);
    Retired::add (std::shared_ptr<void> (std::move (window)), afterMs);
}

// Empties a window showing a plug-in's window (0186). The plug-in's window is closed
// while it's still in its window, as VST3 asks: the plug-in is told it's going
// (IPlugView::removed) and lets go of its view while the view it was put in is still
// there. Taken out of the window first, as it was, its view was already off the screen
// when the plug-in tore it down, and Kontakt 8 crashed doing so (a crash report, 10 December).
// Its size rules go first: they're the plug-in window's (0115).
inline void empty (juce::ResizableWindow& window, Owned& content)
{
    window.setConstrainer (nullptr);
    content.reset();
    window.clearContentComponent();
}
} // namespace kal::editors
