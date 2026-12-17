/*
    A device made for a test (0199 layer 7, piece 5c, step 4, part 3): Kalibre's own,
    which formats and the plug-in manager now give, driven through JUCE's face for it
    as the tests drove JUCE's processor while JUCE is there (an API move: what they
    check is unchanged). `Made p = pm.create (...)` in place of `auto p = ...`; and
    `testing::create (pm, ...)` where a test may have asked for JUCE's hosting to compare
    with (vst3::choose (false), ...), which holds JUCE's processor itself.
*/

#pragma once

#include "DeviceInstance.h"
#include "OwnProcessor.h"
#include "PluginManager.h"

#include <cstddef>
#include <memory>

namespace kal::testing
{

class Made
{
public:
    Made() = default;
    Made (std::nullptr_t) {}
    Made (std::unique_ptr<DeviceInstance> d) : device (std::move (d)) {}

    Made (std::unique_ptr<juce::AudioPluginInstance> j) : byJuce (std::move (j)) {}

    juce::AudioPluginInstance* get() const
    {
        if (byJuce != nullptr) return byJuce.get();
        return device != nullptr ? &device->juceFace() : nullptr;
    }
    juce::AudioPluginInstance* operator->() const { return get(); }
    juce::AudioPluginInstance& operator*() const { return *get(); }
    explicit operator bool() const { return get() != nullptr; }
    friend bool operator== (const Made& m, std::nullptr_t) { return m.get() == nullptr; }
    void reset() { byJuce.reset(); device.reset(); }

    std::unique_ptr<DeviceInstance> device;
    std::unique_ptr<juce::AudioPluginInstance> byJuce;   // JUCE's hosting, when a test asked for it
};

// Made as Kalibre makes it, or by JUCE's hosting if the test asked for JUCE's for its format.
inline Made create (PluginManager& pm, const PluginRef& ref, double rate, int block, kf::String& error)
{
    if (pm.juceAskedFor (ref)) return Made (pm.createByJuceIfAsked (ref, rate, block, error));   // JUCE's answer, nothing included
    return Made (pm.create (ref, rate, block, error));
}
inline Made create (PluginManager& pm, const PluginRef& ref, double rate, int block, juce::String& error)
{
    kf::String why;
    auto made = create (pm, ref, rate, block, why);
    error = juce::String::fromUTF8 (why.toStdString().c_str());
    return made;
}

} // namespace kal::testing
