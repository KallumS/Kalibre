/*
    PluginDescription - what Kalibre knows of one plug-in it has found
    (stage 6, 0199 layer 4), in place of JUCE's PluginDescription: its name,
    maker, format, file, version, channels and identifiers. Its identifier
    string and its saved XML are JUCE's to the letter, so the list Kalibre
    has kept of the plug-ins it scanned, and the songs that name them, read
    and write as before.
*/

#pragma once

#include "Text.h"
#include "XmlElement.h"

#include <cstdint>
#include <memory>

namespace kf::plugins
{

struct Description
{
    String name;
    String descriptiveName;         // a longer name; the same as `name` when it has none
    String pluginFormatName;        // "VST3", "AudioUnit", "CLAP", "LV2", "LADSPA", "Kalibre"
    String category;
    String manufacturerName;
    String version;
    String fileOrIdentifier;        // its file, or the format's own identifier
    std::int64_t lastFileModTime = 0;       // milliseconds since 1970
    std::int64_t lastInfoUpdateTime = 0;    // milliseconds since 1970
    int deprecatedUid = 0;
    int uniqueId = 0;
    bool isInstrument = false;
    int numInputChannels = 0, numOutputChannels = 0;
    bool hasSharedContainer = false;        // a shell holding several (Waves)
    bool hasARAExtension = false;

    // The same plug-in: the same file and identifiers.
    bool isDuplicateOf (const Description& other) const noexcept;
    // "VST3-Serum-1a2b3c-4d5e6f": how songs and the list name it.
    String createIdentifierString() const;
    bool matchesIdentifierString (const String& identifierString) const;

    std::unique_ptr<XmlElement> createXml() const;   // <PLUGIN …/>, as JUCE's
    bool loadFromXml (const XmlElement&);

    bool operator== (const Description&) const = default;
};

} // namespace kf::plugins
