// Off the Mac, a file isn't yet handed to a plug-in's window as a drop (decision 0182):
// Wrap and the kept states work there; the drop is the Mac's (KontaktDropMac.mm).

#include "KontaktLoad.h"
#include "PluginApart.h"

namespace kal::kontakt
{

bool dropFile (juce::AudioProcessorEditor& editor, const kf::File& file, juce::Point<float> where, kf::String& said)
{
    if (auto* apart = dynamic_cast<PluginApartEditor*> (&editor))   // its helper says
    {
        juce::String heard;   // the engine's editor is JUCE's
        const bool ok = apart->dropFile (toJuce (file), where, heard);
        said = own (heard);
        return ok;
    }
    said = "a drop is only made on the Mac for now";
    return false;
}

} // namespace kal::kontakt
