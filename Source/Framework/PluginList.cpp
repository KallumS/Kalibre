#include "PluginList.h"

#include <algorithm>

namespace kf::plugins
{

using Hold = std::lock_guard<std::recursive_mutex>;

void List::clear()
{
    bool was = false;
    {
        const Hold hold (lock);
        was = ! types.empty();
        types.clear();
    }
    if (was) sendChangeMessage();
}

int List::getNumTypes() const
{
    const Hold hold (lock);
    return (int) types.size();
}

std::vector<Description> List::getTypes() const
{
    const Hold hold (lock);
    return types;
}

std::unique_ptr<Description> List::getTypeForFile (const String& file) const
{
    const Hold hold (lock);
    for (auto& d : types)
        if (d.fileOrIdentifier == file) return std::make_unique<Description> (d);
    return {};
}

std::unique_ptr<Description> List::getTypeForIdentifierString (const String& id) const
{
    const Hold hold (lock);
    for (auto& d : types)
        if (d.matchesIdentifierString (id)) return std::make_unique<Description> (d);
    return {};
}

bool List::addType (const Description& type)
{
    {
        const Hold hold (lock);
        for (auto& d : types)
            if (d.isDuplicateOf (type))
            {
                d = type;   // replaced where it is, and nobody told (as JUCE's)
                return false;
            }
        types.insert (types.begin(), type);
    }
    sendChangeMessage();
    return true;
}

void List::removeType (const Description& type)
{
    {
        const Hold hold (lock);
        for (int i = (int) types.size(); --i >= 0;)
            if (types[(size_t) i].isDuplicateOf (type)) types.erase (types.begin() + i);
    }
    sendChangeMessage();
}

bool List::isBlacklisted (const String& file) const
{
    return std::find (blacklist.begin(), blacklist.end(), file) != blacklist.end();
}

void List::addToBlacklist (const String& file)
{
    if (isBlacklisted (file)) return;
    blacklist.push_back (file);
    sendChangeMessage();
}

void List::removeFromBlacklist (const String& file)
{
    auto it = std::find (blacklist.begin(), blacklist.end(), file);
    if (it == blacklist.end()) return;
    blacklist.erase (it);
    sendChangeMessage();
}

void List::clearBlacklistedFiles()
{
    if (blacklist.empty()) return;
    blacklist.clear();
    sendChangeMessage();
}

std::unique_ptr<XmlElement> List::createXml() const
{
    auto e = std::make_unique<XmlElement> ("KNOWNPLUGINS");
    {
        const Hold hold (lock);
        for (auto& d : types) e->addChildElement (d.createXml().release());
    }
    for (auto& b : blacklist)
        e->createNewChildElement ("BLACKLISTED")->setAttribute ("id", b);
    return e;
}

void List::recreateFromXml (const XmlElement& xml)
{
    clear();
    clearBlacklistedFiles();
    if (! xml.hasTagName ("KNOWNPLUGINS")) return;
    for (auto* e : xml.getChildIterator())
    {
        Description d;
        if (e->hasTagName ("BLACKLISTED"))
            blacklist.push_back (e->getStringAttribute ("id"));
        else if (d.loadFromXml (*e))
            addType (d);   // each to the front: the order as JUCE's reads it
    }
}

} // namespace kf::plugins
