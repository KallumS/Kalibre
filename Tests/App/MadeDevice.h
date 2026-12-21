/*
    A device made for a test (0199 layer 7, piece 5c, step 4, part 3): Kalibre's own,
    which formats and the plug-in manager now give, driven through JUCE's view of it
    (OwnProcessor, the tests' own since step 5's part 4d took it out of the app) as the
    tests drove JUCE's processor while JUCE is there (an API move: what they check is
    unchanged), until piece 8 moves the tests onto the device. `Made p = pm.create (...)` in place of `auto p = ...`; and
    `testing::create (pm, ...)` where a test may have asked for JUCE's hosting to compare
    with (vst3::choose (false), ...), which holds JUCE's processor itself.
*/

// Piece 8, step d: the tests drive the device itself (`made->`, Kalibre's own types); JUCE's
// face for it, JUCE's hosting and the windows JUCE carries only while JUCE is here (juce()).

#pragma once

#include "References.h"   // JUCE's answers, kept (0199 layer 7, pieces 8 and 9)
#include "DeviceInstance.h"
#include "Editors.h"
#include "JsfxDevice.h"
#include "LuaTool/LuaTool.h"
#include "PluginManager.h"
#include "Vst3Host.h"
#include "AuHost.h"
#include "LadspaHost.h"
#include "BuiltFor.h"
#include "Held.h"
#include "Image.h"
#include "Window.h"
#if ! KF_WINDOWS
 #include "Lv2Host.h"
#endif

#include <cstddef>
#include <memory>

namespace kal::testing
{

class Made
{
public:
    Made() = default;
    Made (std::nullptr_t) {}
    Made (std::unique_ptr<DeviceInstance> d) : device (std::move (d))
    {
    }
    Made (Made&&) = default;
    Made& operator= (Made&& o)
    {
        reset();
        device = std::move (o.device);
        return *this;
    }
    ~Made() { reset(); }

    // The device itself (0199 layer 7, piece 8, step d: the tests drive Kalibre's own
    // device, not JUCE's face for it); none when JUCE's hosting made it (juce()).
    DeviceInstance* get() const { return device.get(); }
    DeviceInstance* operator->() const { return get(); }
    DeviceInstance& operator*() const { return *get(); }
    bool byJuceHosting() const { return false; }
    explicit operator bool() const { return device != nullptr; }
    friend bool operator== (const Made& m, std::nullptr_t) { return ! m; }
    // The device taken away to be held elsewhere (by a TimedPlugin, as the graph holds
    // one): its view lets go of it first, and goes, so nothing here points at it after.
    std::unique_ptr<DeviceInstance> take()
    {
        return std::move (device);
    }

    // The view lets go first (its stand-ins while the parameters are there), and stays
    // while the device goes; then it goes.
    void reset()
    {
        device.reset();
    }

    std::unique_ptr<DeviceInstance> device;
};

// Made as Kalibre makes it, or by JUCE's hosting if the test asked for JUCE's for its format.
inline Made create (PluginManager& pm, const PluginRef& ref, double rate, int block, kf::String& error)
{
    return Made (pm.create (ref, rate, block, error));
}

inline bool generic (const DevicePanel* p) { return dynamic_cast<const editors::GenericPanel*> (p) != nullptr; }
inline bool hasWindow (DeviceInstance& d) { return d.hasEditor(); }
// Which window is open (JUCE's getActiveEditor): the device's panel.
inline const DevicePanel* activeWindow (DeviceInstance& d) { return d.getActiveEditor(); }

// A device's window as Kalibre shows it, with no JUCE (0199 layer 7, piece 8, step c): its
// panel, made and not made active (createEditor), held in a window of Kalibre's own put on
// no screen, closed as it goes. In place of makeWindow's JUCE carrier (an API move). Gone
// with its panel if another deletes it (a plug-in's own window closed with it, 0056).
struct PanelHeld : private kf::ui::View::Watcher
{
    explicit PanelHeld (DevicePanel* p) : held (p)
    {
        if (held == nullptr) return;
        window = std::make_unique<kf::ui::Window> (*held);
        window->setSize ((float) held->getWidth(), (float) held->getHeight());
        held->addWatcher (this);
    }
    ~PanelHeld() override
    {
        if (held == nullptr) return;
        held->removeWatcher (this);
        letGo();
        held.reset();   // closed: its device hears it's going
    }
    // Put on the screen, in a window of Kalibre's own there (for what's only so on the screen:
    // a menu, a plug-in's own view shown), at its size; hidden as it goes.
    void showOnScreen (kf::draw::Point at = { 100, 100 })
    {
        if (held == nullptr || shown != nullptr) return;
        const auto w = (float) held->getWidth(), h = (float) held->getHeight();
        window.reset();
        shown = std::make_unique<SystemWindow> (*held, screenOptions ({ at.x, at.y, w, h }));
        shown->show (false);
    }
    kf::ui::Window& in() { return shown != nullptr ? shown->window() : *window; }
    PanelHeld (const PanelHeld&) = delete;
    PanelHeld& operator= (const PanelHeld&) = delete;
    explicit operator bool() const { return held != nullptr; }
    DevicePanel* operator->() const { return held.get(); }
    DevicePanel& operator*() const { return *held; }
    DevicePanel* get() const { return held.get(); }
    void setSize (int w, int h) { if (held) in().setSize ((float) w, (float) h); }
    // What it shows, drawn off the screen as its window draws it (JUCE's createComponentSnapshot).
    kf::draw::Image snapshot (float scale = 1.0f)
    {
        if (! held) return {};
        return kf::draw::Image::drawn (held->getWidth(), held->getHeight(), scale, [this] (kf::draw::Canvas& g) { in().paint (g, held->localBounds()); });
    }

    editors::Owned held;
    std::unique_ptr<kf::ui::Window> window;
    std::unique_ptr<SystemWindow> shown;

private:
    void letGo() { if (shown) shown->hide(); shown.reset(); window.reset(); }
    void viewMovedOrResized (kf::ui::View&, bool, bool) override {}
    void viewBeingDeleted (kf::ui::View&) override { letGo(); (void) held.release(); }
};
inline std::unique_ptr<PanelHeld> heldWindow (DeviceInstance& d) { return std::make_unique<PanelHeld> (d.createEditor()); }
// The same, opened as Kalibre opens a device's window (made active, its own or a generic
// one: editors::open), in place of openWindow's JUCE carrier for Kalibre's own devices.
inline std::unique_ptr<PanelHeld> openedWindow (DeviceInstance& d) { return std::make_unique<PanelHeld> (editors::open (d)); }

} // namespace kal::testing

