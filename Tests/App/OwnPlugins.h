/*
    Where JUCE's plug-in description meets Kalibre's own (stage 6, 0199
    layer 4), while both are in use: each to the other, field for field.
*/

#pragma once

#include "PluginDescription.h"
#include "OwnTypesJuce.h"
#include "OwnTypes.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace kal
{

inline kf::plugins::Description own (const juce::PluginDescription& j)
{
    kf::plugins::Description d;
    d.name = own (j.name);
    d.descriptiveName = own (j.descriptiveName);
    d.pluginFormatName = own (j.pluginFormatName);
    d.category = own (j.category);
    d.manufacturerName = own (j.manufacturerName);
    d.version = own (j.version);
    d.fileOrIdentifier = own (j.fileOrIdentifier);
    d.lastFileModTime = j.lastFileModTime.toMilliseconds();
    d.lastInfoUpdateTime = j.lastInfoUpdateTime.toMilliseconds();
    d.deprecatedUid = j.deprecatedUid;
    d.uniqueId = j.uniqueId;
    d.isInstrument = j.isInstrument;
    d.numInputChannels = j.numInputChannels;
    d.numOutputChannels = j.numOutputChannels;
    d.hasSharedContainer = j.hasSharedContainer;
    d.hasARAExtension = j.hasARAExtension;
    return d;
}

inline juce::PluginDescription toJuce (const kf::plugins::Description& d)
{
    const auto s = [] (const kf::String& t) { return toJuce (t); };
    juce::PluginDescription j;
    j.name = s (d.name);
    j.descriptiveName = s (d.descriptiveName);
    j.pluginFormatName = s (d.pluginFormatName);
    j.category = s (d.category);
    j.manufacturerName = s (d.manufacturerName);
    j.version = s (d.version);
    j.fileOrIdentifier = s (d.fileOrIdentifier);
    j.lastFileModTime = juce::Time (d.lastFileModTime);
    j.lastInfoUpdateTime = juce::Time (d.lastInfoUpdateTime);
    j.deprecatedUid = d.deprecatedUid;
    j.uniqueId = d.uniqueId;
    j.isInstrument = d.isInstrument;
    j.numInputChannels = d.numInputChannels;
    j.numOutputChannels = d.numOutputChannels;
    j.hasSharedContainer = d.hasSharedContainer;
    j.hasARAExtension = d.hasARAExtension;
    return j;
}

} // namespace kal
