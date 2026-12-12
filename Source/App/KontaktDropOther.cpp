// Off the Mac, a file isn't yet handed to a plug-in's window as a drop (decision 0182):
// Wrap and the kept states work there; the drop is the Mac's (KontaktDropMac.mm).

#include "KontaktLoad.h"
#include "PluginApart.h"

namespace kal::kontakt
{

bool dropFile (juce::AudioProcessorEditor& editor, const juce::File& file, juce::Point<float> where, juce::String& said)
{
    if (auto* apart = dynamic_cast<PluginApartEditor*> (&editor)) return apart->dropFile (file, where, said);   // its helper says
    said = "a drop is only made on the Mac for now";
    return false;
}

} // namespace kal::kontakt
