// Kalibre's own Audio Unit hosting off the Mac: there are no Audio Units
// there (the Mac's is AuHost.mm).
#include "AuHost.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)

#if ! KF_MAC
namespace kal::au
{
std::unique_ptr<DeviceInstance> create (const juce::PluginDescription& d, double, int, juce::String& error)
{
    error = d.name + ": Audio Units are only on the Mac.";
    return nullptr;
}
bool isOwn (const juce::AudioPluginInstance&) { return false; }
bool isOwn (DeviceInstance&) { return false; }
bool chosen() { return false; }
void choose (std::optional<bool>) {}
bool registerFile (const juce::File&, juce::PluginDescription&, juce::String& error)
{
    error = "Audio Units are only on the Mac.";
    return false;
}
std::vector<kf::String> findIdentifiers (bool) { return {}; }
bool mightBe (const kf::String&) { return false; }
kf::String nameOf (const kf::String& id) { return id; }
std::vector<kf::plugins::Description> describe (const kf::String&) { return {}; }
bool needsRescanning (const kf::plugins::Description&) { return true; }
bool stillExists (const kf::plugins::Description&) { return false; }
} // namespace kal::au
#endif
