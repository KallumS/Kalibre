#include "PluginDescription.h"

#include <tuple>

namespace kf::plugins
{

namespace
{
// JUCE writes an int as hex of its unsigned bits ("ffffffff" for -1).
String hex32 (int v) { return String::toHexString ((long long) (std::uint32_t) v); }
String hex64 (std::int64_t v) { return String::toHexString ((long long) v); }

String suffix (const Description& d, int uid)
{
    return "-" + hex32 (d.fileOrIdentifier.hashCode()) + "-" + hex32 (uid);
}
} // namespace

bool Description::isDuplicateOf (const Description& o) const noexcept
{
    return std::tie (fileOrIdentifier, deprecatedUid, uniqueId) == std::tie (o.fileOrIdentifier, o.deprecatedUid, o.uniqueId);
}

bool Description::matchesIdentifierString (const String& s) const
{
    return s.endsWithIgnoreCase (suffix (*this, uniqueId)) || s.endsWithIgnoreCase (suffix (*this, deprecatedUid));
}

String Description::createIdentifierString() const
{
    return pluginFormatName + "-" + name + suffix (*this, uniqueId != 0 ? uniqueId : deprecatedUid);
}

std::unique_ptr<XmlElement> Description::createXml() const
{
    auto e = std::make_unique<XmlElement> ("PLUGIN");
    e->setAttribute ("name", name);
    if (descriptiveName != name)
        e->setAttribute ("descriptiveName", descriptiveName);
    e->setAttribute ("format", pluginFormatName);
    e->setAttribute ("category", category);
    e->setAttribute ("manufacturer", manufacturerName);
    e->setAttribute ("version", version);
    e->setAttribute ("file", fileOrIdentifier);
    e->setAttribute ("uniqueId", hex32 (uniqueId));
    e->setAttribute ("isInstrument", isInstrument ? 1 : 0);
    e->setAttribute ("fileTime", hex64 (lastFileModTime));
    e->setAttribute ("infoUpdateTime", hex64 (lastInfoUpdateTime));
    e->setAttribute ("numInputs", numInputChannels);
    e->setAttribute ("numOutputs", numOutputChannels);
    e->setAttribute ("isShell", hasSharedContainer ? 1 : 0);
    e->setAttribute ("hasARAExtension", hasARAExtension ? 1 : 0);
    e->setAttribute ("uid", hex32 (deprecatedUid));
    return e;
}

bool Description::loadFromXml (const XmlElement& xml)
{
    if (! xml.hasTagName ("PLUGIN")) return false;
    name                = xml.getStringAttribute ("name");
    descriptiveName     = xml.getStringAttribute ("descriptiveName", name);
    pluginFormatName    = xml.getStringAttribute ("format");
    category            = xml.getStringAttribute ("category");
    manufacturerName    = xml.getStringAttribute ("manufacturer");
    version             = xml.getStringAttribute ("version");
    fileOrIdentifier    = xml.getStringAttribute ("file");
    isInstrument        = xml.getBoolAttribute ("isInstrument", false);
    lastFileModTime     = xml.getStringAttribute ("fileTime").getHexValue64();
    lastInfoUpdateTime  = xml.getStringAttribute ("infoUpdateTime").getHexValue64();
    numInputChannels    = xml.getIntAttribute ("numInputs");
    numOutputChannels   = xml.getIntAttribute ("numOutputs");
    hasSharedContainer  = xml.getBoolAttribute ("isShell", false);
    hasARAExtension     = xml.getBoolAttribute ("hasARAExtension", false);
    deprecatedUid       = xml.getStringAttribute ("uid").getHexValue32();
    uniqueId            = xml.getStringAttribute ("uniqueId", "0").getHexValue32();
    return true;
}

} // namespace kf::plugins
