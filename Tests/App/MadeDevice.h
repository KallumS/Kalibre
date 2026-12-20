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

#include "References.h"   // KALIBRE_TESTS_ASK_JUCE
#include "DeviceInstance.h"
#include "Editors.h"
#if KALIBRE_TESTS_ASK_JUCE
 #include "EditorsJuce.h"
 #include "JucePlayed.h"    // JUCE's hosting, the tests' own (until piece 8)
 #include "JuceEditors.h"   // Kalibre's, and JUCE's editors for the tests (until piece 8)
 #include "OwnProcessor.h"
 #include "OwnPlugins.h"
#endif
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
       #if KALIBRE_TESTS_ASK_JUCE
        if (device == nullptr) return;
        face = std::make_unique<OwnProcessor> (*device, OwnProcessor::Borrowed {});
        face->setRateAndBufferSizeDetails (device->getSampleRate(), device->getBlockSize());
       #endif
    }
   #if KALIBRE_TESTS_ASK_JUCE
    Made (std::unique_ptr<juce::AudioPluginInstance> j) : byJuce (std::move (j)) {}
   #endif
    Made (Made&&) = default;
    Made& operator= (Made&& o)
    {
        reset();
        device = std::move (o.device);
       #if KALIBRE_TESTS_ASK_JUCE
        face = std::move (o.face);
        byJuce = std::move (o.byJuce);
       #endif
        return *this;
    }
    ~Made() { reset(); }

    // The device itself (0199 layer 7, piece 8, step d: the tests drive Kalibre's own
    // device, not JUCE's face for it); none when JUCE's hosting made it (juce()).
    DeviceInstance* get() const { return device.get(); }
    DeviceInstance* operator->() const { return get(); }
    DeviceInstance& operator*() const { return *get(); }
   #if KALIBRE_TESTS_ASK_JUCE
    // JUCE's: its hosting's plug-in when a test asked for it, else its face for the device.
    juce::AudioPluginInstance* juce() const
    {
        if (byJuce != nullptr) return byJuce.get();
        return face.get();
    }
    bool byJuceHosting() const { return byJuce != nullptr; }
    explicit operator bool() const { return device != nullptr || byJuce != nullptr; }
   #else
    bool byJuceHosting() const { return false; }
    explicit operator bool() const { return device != nullptr; }
   #endif
    friend bool operator== (const Made& m, std::nullptr_t) { return ! m; }
    // The device taken away to be held elsewhere (by a TimedPlugin, as the graph holds
    // one): its view lets go of it first, and goes, so nothing here points at it after.
    std::unique_ptr<DeviceInstance> take()
    {
       #if KALIBRE_TESTS_ASK_JUCE
        if (face != nullptr) face->letGo();
        face.reset();
       #endif
        return std::move (device);
    }

    // The view lets go first (its stand-ins while the parameters are there), and stays
    // while the device goes; then it goes.
    void reset()
    {
       #if KALIBRE_TESTS_ASK_JUCE
        byJuce.reset();
        if (face != nullptr) face->letGo();
        device.reset();
        face.reset();
       #else
        device.reset();
       #endif
    }

    std::unique_ptr<DeviceInstance> device;
   #if KALIBRE_TESTS_ASK_JUCE
    std::unique_ptr<OwnProcessor> face;                   // JUCE's view of it, the tests' own
    std::unique_ptr<juce::AudioPluginInstance> byJuce;   // JUCE's hosting, when a test asked for it
   #endif
};

// Made as Kalibre makes it, or by JUCE's hosting if the test asked for JUCE's for its format.
inline Made create (PluginManager& pm, const PluginRef& ref, double rate, int block, kf::String& error)
{
   #if KALIBRE_TESTS_ASK_JUCE
    if (pm.juceAskedFor (ref)) return Made (testing::juceIfAsked (pm, ref, rate, block, error));   // JUCE's answer, nothing included
   #endif
    return Made (pm.create (ref, rate, block, error));
}
#if KALIBRE_TESTS_ASK_JUCE
inline Made create (PluginManager& pm, const PluginRef& ref, double rate, int block, juce::String& error)
{
    kf::String why;
    auto made = create (pm, ref, rate, block, why);
    error = juce::String::fromUTF8 (why.toStdString().c_str());
    return made;
}
#endif

#if KALIBRE_TESTS_ASK_JUCE
// A device's window (0199 layer 7, piece 5c, step 5): its device's own panel when Kalibre
// made it (JUCE's face for it opens none now), JUCE's editor when JUCE's hosting did, as
// the tests opened either on the processor before (an API move). Either is a JUCE
// component, asked whether it resizes through editors::isResizable. A device's panel is
// a view of Kalibre's own since piece 6, step 4: carried for the tests by JUCE's
// component (editors::carry), which closes it as it goes (another API move).
inline juce::Component* openRaw (juce::AudioProcessor& p)
{
    if (auto* face = dynamic_cast<OwnProcessor*> (&p)) return editors::carry (editors::open (face->device()));
    return editors::open (p);
}
// Whether it has a window (JUCE's hasEditor): the device's answer, not its face's.
inline bool hasWindow (juce::AudioProcessor& p)
{
    if (auto* face = dynamic_cast<OwnProcessor*> (&p)) return face->device().hasEditor();
    return p.hasEditor();
}
// Which window is open (JUCE's getActiveEditor), to compare with one a test opened:
// a device's panel, whether it's carried for the tests or shown in a window of Kalibre's own.
struct OpenWindow
{
    const void* which = nullptr;
    static const void* of (const juce::Component* c)
    {
        if (auto* p = editors::panelOf (c)) return p;
        return c;
    }
    bool operator== (std::nullptr_t) const { return which == nullptr; }
    bool operator== (const juce::Component* c) const { return which == of (c); }
    bool operator== (const DevicePanel* p) const { return which == p; }
};
inline OpenWindow activeWindow (juce::AudioProcessor& p)
{
    if (auto* face = dynamic_cast<OwnProcessor*> (&p)) return { face->device().getActiveEditor() };
    return { OpenWindow::of (p.getActiveEditor()) };
}
// One made but not made active (createEditor), carried for the tests.
inline std::unique_ptr<juce::Component> makeWindow (juce::AudioProcessor& p)
{
    if (auto* face = dynamic_cast<OwnProcessor*> (&p)) return std::unique_ptr<juce::Component> (editors::carry (face->device().createEditor()));
    return std::unique_ptr<juce::Component> (p.createEditorIfNeeded());
}
struct Shown : editors::AnyOwned
{
    using editors::AnyOwned::AnyOwned;
    Shown() = default;
    bool isResizable() const { return get() != nullptr && editors::isResizable (*get()); }
    std::optional<editors::Limits> limits() const { return get() != nullptr ? editors::limitsOf (*get()) : std::nullopt; }
    DevicePanel* panel() const { return editors::panelOf (get()); }
};
inline Shown openWindow (juce::AudioPluginInstance& p) { return Shown (openRaw (p)); }
// A generic list of controls standing in for a window of its own, Kalibre's or JUCE's.
inline bool generic (const juce::Component* c)
{
    return dynamic_cast<const editors::GenericPanel*> (editors::panelOf (c)) != nullptr || dynamic_cast<const juce::GenericAudioProcessorEditor*> (c) != nullptr;
}
inline Shown openWindow (DeviceInstance& d);
inline Shown openWindow (const Made& m) { return m.get() != nullptr ? openWindow (*m) : openWindow (*m.juce()); }
// The same for a device the engine holds (its window is its own).
inline juce::Component* openRaw (DeviceInstance& d) { return editors::carry (editors::open (d)); }
inline std::unique_ptr<juce::Component> makeWindow (DeviceInstance& d) { return std::unique_ptr<juce::Component> (editors::carry (d.createEditor())); }
inline Shown openWindow (DeviceInstance& d) { return Shown (openRaw (d)); }

#endif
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
#if KALIBRE_TESTS_ASK_JUCE
inline std::unique_ptr<PanelHeld> heldWindow (juce::AudioProcessor& p)
{
    auto* face = dynamic_cast<OwnProcessor*> (&p);
    return std::make_unique<PanelHeld> (face != nullptr ? face->device().createEditor() : nullptr);
}
#endif
// The same, opened as Kalibre opens a device's window (made active, its own or a generic
// one: editors::open), in place of openWindow's JUCE carrier for Kalibre's own devices.
inline std::unique_ptr<PanelHeld> openedWindow (DeviceInstance& d) { return std::make_unique<PanelHeld> (editors::open (d)); }
#if KALIBRE_TESTS_ASK_JUCE
inline std::unique_ptr<PanelHeld> openedWindow (juce::AudioProcessor& p)
{
    auto* face = dynamic_cast<OwnProcessor*> (&p);
    return std::make_unique<PanelHeld> (face != nullptr ? editors::open (face->device()) : nullptr);
}
#endif

} // namespace kal::testing

#if KALIBRE_TESTS_ASK_JUCE
namespace kal
{
// The device behind a test's processor (an API move, 0199 layer 7, piece 5c, step 5, part 4):
// the helpers that look inside a JSFX, a Lua tool or Instant Virtual Instrument take the
// device now, and a test's made device is still driven through JUCE's face for it.
inline DeviceInstance& deviceBehind (juce::AudioPluginInstance& p) { return dynamic_cast<OwnProcessor&> (p).device(); }
inline juce::String jsfxIdOf (juce::AudioPluginInstance& p) { return toJuce (jsfxIdOf (deviceBehind (p))); }
inline void setJsfxPlacement (juce::AudioPluginInstance& p, int track, int chain) { setJsfxPlacement (deviceBehind (p), track, chain); }
inline int jsfxPlacement (juce::AudioPluginInstance& p) { return jsfxPlacement (deviceBehind (p)); }
inline juce::String jsfxLoadError (juce::AudioPluginInstance& p) { return toJuce (jsfxLoadError (deviceBehind (p))); }
inline double jsfxVariable (juce::AudioPluginInstance& p, const char* name) { return jsfxVariable (deviceBehind (p), name); }
inline ysfx_s* jsfxEffect (juce::AudioPluginInstance& p) { return jsfxEffect (deviceBehind (p)); }
inline double jsfxMemory (juce::AudioPluginInstance& p, unsigned int address) { return jsfxMemory (deviceBehind (p), address); }
inline bool loadInstantVirtualInstrumentDemo (juce::AudioPluginInstance& p) { return loadInstantVirtualInstrumentDemo (deviceBehind (p)); }
inline juce::String luaToolError (juce::AudioPluginInstance& p) { return toJuce (luaToolError (deviceBehind (p))); }
inline juce::String luaToolRun (juce::AudioPluginInstance& p, const juce::String& lua) { return toJuce (luaToolRun (deviceBehind (p), own (lua))); }
inline int luaToolFrames (juce::AudioPluginInstance& p) { return luaToolFrames (deviceBehind (p)); }
inline kf::draw::Image luaToolFrame (juce::AudioPluginInstance& p, int w, int h, double scale) { return luaToolFrame (deviceBehind (p), w, h, scale); }

// Whether a test's processor is Kalibre's own hosting of a format (an API move): JUCE's view
// of a device asks the device; JUCE's hosting's plug-in isn't.
template <typename Ask>
bool ownBy (const juce::AudioPluginInstance& p, Ask ask)
{
    auto* face = dynamic_cast<OwnProcessor*> (const_cast<juce::AudioPluginInstance*> (&p));
    return face != nullptr && ask (face->device());
}
namespace vst3 { inline bool isOwn (const juce::AudioPluginInstance& p) { return ownBy (p, [] (DeviceInstance& d) { return isOwn (d); }); } }
namespace au { inline bool isOwn (const juce::AudioPluginInstance& p) { return ownBy (p, [] (DeviceInstance& d) { return isOwn (d); }); } }
namespace ladspa { inline bool isOwn (const juce::AudioPluginInstance& p) { return ownBy (p, [] (DeviceInstance& d) { return isOwn (d); }); } }
#if ! KF_WINDOWS
namespace lv2 { inline bool isOwn (const juce::AudioPluginInstance& p) { return ownBy (p, [] (DeviceInstance& d) { return isOwn (d); }); } }
#endif

// The hosts take Kalibre's own description and words (0199 layer 7, piece 5c, step 6); the
// tests, which give JUCE's hosting the same plug-in, keep JUCE's (an API move, until piece 8).
namespace vst3
{
inline std::unique_ptr<DeviceInstance> create (const juce::PluginDescription& d, double rate, int block, juce::String& error)
{
    kf::String why;
    auto made = create (own (d), rate, block, why);
    error = toJuce (why);
    return made;
}
}
namespace au
{
inline std::unique_ptr<DeviceInstance> create (const juce::PluginDescription& d, double rate, int block, juce::String& error)
{
    kf::String why;
    auto made = create (own (d), rate, block, why);
    error = toJuce (why);
    return made;
}
inline bool registerFile (const juce::File& component, juce::PluginDescription& found, juce::String& error)
{
    kf::plugins::Description mine;
    kf::String why;
    const bool ok = registerFile (kf::File (component), mine, why);
    if (ok) found = toJuce (mine);
    error = toJuce (why);
    return ok;
}
}
} // namespace kal
#endif
