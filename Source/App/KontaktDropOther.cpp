// Off the Mac, a file isn't yet handed to a plug-in's window as a drop (decision 0182):
// Wrap and the kept states work there; the drop is the Mac's (KontaktDropMac.mm).

#include "KontaktLoad.h"

namespace kal::kontakt
{

bool dropFile (juce::AudioProcessorEditor&, const juce::File&, juce::Point<float>, juce::String& said)
{
    said = "a drop is only made on the Mac for now";
    return false;
}

} // namespace kal::kontakt
