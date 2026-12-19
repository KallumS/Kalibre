// Off the Mac, a file isn't yet handed to a plug-in's window as a drop (decision 0182):
// Wrap and the kept states work there; the drop is the Mac's (KontaktDropMac.mm).

#include "KontaktLoad.h"
#include "PluginApart.h"

namespace kal::kontakt
{

bool dropFile (DevicePanel& editor, const kf::File& file, kf::draw::Point where, kf::String& said)
{
    if (auto* apart = dynamic_cast<PluginApartEditor*> (&editor))   // its helper says
        return apart->dropFile (file, where, said);
    said = "a drop is only made on the Mac for now";
    return false;
}

} // namespace kal::kontakt
