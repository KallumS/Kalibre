// Kalibre's own Audio Unit hosting off the Mac: there are no Audio Units
// there (the Mac's is AuHost.mm).
#include "AuHost.h"

#if ! JUCE_MAC
namespace kal::au
{
std::unique_ptr<juce::AudioPluginInstance> create (const juce::PluginDescription& d, double, int, juce::String& error)
{
    error = d.name + ": Audio Units are only on the Mac.";
    return nullptr;
}
bool isOwn (const juce::AudioPluginInstance&) { return false; }
bool chosen() { return false; }
void choose (bool) {}
bool registerFile (const juce::File&, juce::PluginDescription&, juce::String& error)
{
    error = "Audio Units are only on the Mac.";
    return false;
}
} // namespace kal::au
#endif
