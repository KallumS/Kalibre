// Instant Virtual Instrument as a built-in instrument (decision 0067): Kalibre's
// own copy of it (Source/Engine/Ivi, 0199 layer 4), its sound, settings and
// window the original's (ThirdParty/InstantVirtualInstrument, which the tests
// still build to check it against).
#include "OwnProcessor.h"
#include "DevicePanel.h"
#include "DeviceInstance.h"
#include "Ivi/IviPanel.h"
#include "Ivi/IviProcessor.h"

namespace kal
{
std::unique_ptr<DeviceInstance> makeInstantVirtualInstrument()
{
    // Its window, by kind (OwnProcessor asks for it), once.
    static const bool panel = (DeviceInstance::setPanel<ivi::IviDevice> ([] (DeviceInstance& held, ivi::IviDevice& d) { return ivi::makeIviEditor (held, d); }), true);
    (void) panel;
    return std::make_unique<DeviceInstance> (std::make_unique<ivi::IviDevice>());
}

bool loadInstantVirtualInstrumentDemo (juce::AudioPluginInstance& instance)
{
    auto* ivi = kfOf<ivi::IviDevice> (&instance);
    if (ivi == nullptr) return false;
    ivi->loadDemo();
    return true;
}
} // namespace kal
