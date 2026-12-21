/*
    PluginList - the plug-ins Kalibre has found, and the files it has turned
    off (stage 6, 0199 layer 4), in place of JUCE's KnownPluginList. Its order
    and its saved XML are JUCE's to the letter: a plug-in added goes first,
    one already there (the same file and identifiers) is replaced where it
    is, and a list read back from its XML is in the order JUCE's would be.
    Whoever watches it is told of changes later, on the message thread,
    once for several (ChangeBroadcaster).
*/

#pragma once

#include "Messages.h"
#include "PluginDescription.h"

#include <memory>
#include <mutex>
#include <vector>

namespace kf::plugins
{

class List : public ChangeBroadcaster
{
public:
    List() = default;

    void clear();
    int getNumTypes() const;
    std::vector<Description> getTypes() const;   // a copy: safe from any thread
    std::unique_ptr<Description> getTypeForFile (const String& fileOrIdentifier) const;
    std::unique_ptr<Description> getTypeForIdentifierString (const String&) const;

    // True when it's new; false when it replaced one already there.
    bool addType (const Description&);
    void removeType (const Description&);   // and any duplicate of it

    // Whether every plug-in from this file is listed and needs no new look
    // (`needsRescanning` asks its format, as JUCE's asked the format).
    template <typename NeedsRescanning>
    bool isListingUpToDate (const String& fileOrIdentifier, NeedsRescanning needsRescanning) const
    {
        if (getTypeForFile (fileOrIdentifier) == nullptr) return false;
        const std::lock_guard<std::recursive_mutex> hold (lock);
        for (auto& d : types)
            if (d.fileOrIdentifier == fileOrIdentifier && needsRescanning (d)) return false;
        return true;
    }

    // Files turned off (a plug-in that crashed, or by hand).
    const std::vector<String>& getBlacklistedFiles() const { return blacklist; }
    bool isBlacklisted (const String& file) const;
    void addToBlacklist (const String& file);
    void removeFromBlacklist (const String& file);
    void clearBlacklistedFiles();

    std::unique_ptr<XmlElement> createXml() const;   // <KNOWNPLUGINS>, as JUCE's
    void recreateFromXml (const XmlElement&);

private:
    mutable std::recursive_mutex lock;
    std::vector<Description> types;
    std::vector<String> blacklist;   // the message thread's
};

} // namespace kf::plugins
