/*
    A device made for a test (0199 layer 7, piece 5c, step 4, part 3): Kalibre's own,
    which formats and the plug-in manager now give, driven through JUCE's view of it
    (OwnProcessor, the tests' own since step 5's part 4d took it out of the app) as the
    tests drove JUCE's processor while JUCE is there (an API move: what they check is
    unchanged), until piece 8 moves the tests onto the device. `Made p = pm.create (...)` in place of `auto p = ...`; and
    `testing::create (pm, ...)` where a test may have asked for JUCE's hosting to compare
    with (vst3::choose (false), ...), which holds JUCE's processor itself.
*/

#pragma once

#include "DeviceInstance.h"
#include "JucePlayed.h"    // JUCE's hosting, the tests' own (until piece 8)
#include "JuceEditors.h"   // Kalibre's, and JUCE's editors for the tests (until piece 8)
#include "JsfxDevice.h"
#include "LuaTool/LuaTool.h"
#include "OwnProcessor.h"
#include "PluginManager.h"
#include "OwnPlugins.h"
#include "Vst3Host.h"
#include "AuHost.h"
#include "LadspaHost.h"
#include "BuiltFor.h"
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
        if (device == nullptr) return;
        face = std::make_unique<OwnProcessor> (*device, OwnProcessor::Borrowed {});
        face->setRateAndBufferSizeDetails (device->getSampleRate(), device->getBlockSize());
    }
    Made (std::unique_ptr<juce::AudioPluginInstance> j) : byJuce (std::move (j)) {}
    Made (Made&&) = default;
    Made& operator= (Made&& o)
    {
        reset();
        device = std::move (o.device);
        face = std::move (o.face);
        byJuce = std::move (o.byJuce);
        return *this;
    }
    ~Made() { reset(); }

    juce::AudioPluginInstance* get() const
    {
        if (byJuce != nullptr) return byJuce.get();
        return face.get();
    }
    juce::AudioPluginInstance* operator->() const { return get(); }
    juce::AudioPluginInstance& operator*() const { return *get(); }
    explicit operator bool() const { return get() != nullptr; }
    friend bool operator== (const Made& m, std::nullptr_t) { return m.get() == nullptr; }
    // The device taken away to be held elsewhere (by a TimedPlugin, as the graph holds
    // one): its view lets go of it first, and goes, so nothing here points at it after.
    std::unique_ptr<DeviceInstance> take()
    {
        if (face != nullptr) face->letGo();
        face.reset();
        return std::move (device);
    }

    // The view lets go first (its stand-ins while the parameters are there), and stays
    // while the device goes; then it goes.
    void reset()
    {
        byJuce.reset();
        if (face != nullptr) face->letGo();
        device.reset();
        face.reset();
    }

    std::unique_ptr<DeviceInstance> device;
    std::unique_ptr<OwnProcessor> face;                   // JUCE's view of it, the tests' own
    std::unique_ptr<juce::AudioPluginInstance> byJuce;   // JUCE's hosting, when a test asked for it
};

// Made as Kalibre makes it, or by JUCE's hosting if the test asked for JUCE's for its format.
inline Made create (PluginManager& pm, const PluginRef& ref, double rate, int block, kf::String& error)
{
    if (pm.juceAskedFor (ref)) return Made (testing::juceIfAsked (pm, ref, rate, block, error));   // JUCE's answer, nothing included
    return Made (pm.create (ref, rate, block, error));
}
inline Made create (PluginManager& pm, const PluginRef& ref, double rate, int block, juce::String& error)
{
    kf::String why;
    auto made = create (pm, ref, rate, block, why);
    error = juce::String::fromUTF8 (why.toStdString().c_str());
    return made;
}

// A device's window (0199 layer 7, piece 5c, step 5): its device's own panel when Kalibre
// made it (JUCE's face for it opens none now), JUCE's editor when JUCE's hosting did, as
// the tests opened either on the processor before (an API move). Either is a JUCE
// component, asked whether it resizes through editors::isResizable.
inline juce::Component* openRaw (juce::AudioProcessor& p)
{
    if (auto* face = dynamic_cast<OwnProcessor*> (&p)) return editors::open (face->device());
    return editors::open (p);
}
// Whether it has a window (JUCE's hasEditor): the device's answer, not its face's.
inline bool hasWindow (juce::AudioProcessor& p)
{
    if (auto* face = dynamic_cast<OwnProcessor*> (&p)) return face->device().hasEditor();
    return p.hasEditor();
}
// The one open (JUCE's getActiveEditor), and one made but not made active (createEditor).
inline juce::Component* activeWindow (juce::AudioProcessor& p)
{
    if (auto* face = dynamic_cast<OwnProcessor*> (&p)) return face->device().getActiveEditor();
    return p.getActiveEditor();
}
inline std::unique_ptr<juce::Component> makeWindow (juce::AudioProcessor& p)
{
    if (auto* face = dynamic_cast<OwnProcessor*> (&p)) return std::unique_ptr<juce::Component> (face->device().createEditor());
    return std::unique_ptr<juce::Component> (p.createEditorIfNeeded());
}
struct Shown : editors::AnyOwned
{
    using editors::AnyOwned::AnyOwned;
    Shown() = default;
    bool isResizable() const { return get() != nullptr && editors::isResizable (*get()); }
    juce::ComponentBoundsConstrainer* getConstrainer() const { return get() != nullptr ? editors::constrainerOf (*get()) : nullptr; }
};
inline Shown openWindow (juce::AudioPluginInstance& p) { return Shown (openRaw (p)); }
// A generic list of controls standing in for a window of its own, Kalibre's or JUCE's.
inline bool generic (const juce::Component* c)
{
    return dynamic_cast<const editors::GenericPanel*> (c) != nullptr || dynamic_cast<const juce::GenericAudioProcessorEditor*> (c) != nullptr;
}
inline Shown openWindow (const Made& m) { return openWindow (*m); }
// The same for a device the engine holds (its window is its own).
inline juce::Component* openRaw (DeviceInstance& d) { return editors::open (d); }
inline bool hasWindow (DeviceInstance& d) { return d.hasEditor(); }
inline juce::Component* activeWindow (DeviceInstance& d) { return d.getActiveEditor(); }
inline std::unique_ptr<juce::Component> makeWindow (DeviceInstance& d) { return std::unique_ptr<juce::Component> (d.createEditor()); }
inline Shown openWindow (DeviceInstance& d) { return Shown (openRaw (d)); }

} // namespace kal::testing

namespace kal
{
// The device behind a test's processor (an API move, 0199 layer 7, piece 5c, step 5, part 4):
// the helpers that look inside a JSFX, a Lua tool or Instant Virtual Instrument take the
// device now, and a test's made device is still driven through JUCE's face for it.
inline DeviceInstance& deviceBehind (juce::AudioPluginInstance& p) { return dynamic_cast<OwnProcessor&> (p).device(); }
inline juce::String jsfxIdOf (juce::AudioPluginInstance& p) { return jsfxIdOf (deviceBehind (p)); }
inline void setJsfxPlacement (juce::AudioPluginInstance& p, int track, int chain) { setJsfxPlacement (deviceBehind (p), track, chain); }
inline int jsfxPlacement (juce::AudioPluginInstance& p) { return jsfxPlacement (deviceBehind (p)); }
inline juce::String jsfxLoadError (juce::AudioPluginInstance& p) { return jsfxLoadError (deviceBehind (p)); }
inline double jsfxVariable (juce::AudioPluginInstance& p, const char* name) { return jsfxVariable (deviceBehind (p), name); }
inline double jsfxMemory (juce::AudioPluginInstance& p, unsigned int address) { return jsfxMemory (deviceBehind (p), address); }
inline bool loadInstantVirtualInstrumentDemo (juce::AudioPluginInstance& p) { return loadInstantVirtualInstrumentDemo (deviceBehind (p)); }
inline juce::String luaToolError (juce::AudioPluginInstance& p) { return luaToolError (deviceBehind (p)); }
inline juce::String luaToolRun (juce::AudioPluginInstance& p, const juce::String& lua) { return luaToolRun (deviceBehind (p), lua); }
inline int luaToolFrames (juce::AudioPluginInstance& p) { return luaToolFrames (deviceBehind (p)); }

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
