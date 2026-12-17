/*
    PluginFormats - the kinds of plug-in Kalibre hosts, each finding,
    describing and opening its own (stage 6, decision 0199 layer 7, piece 5c).

    In place of JUCE's AudioPluginFormat and its format manager: the plug-in
    manager keeps a list of these, in JUCE's default order (Audio Units on
    the Mac, VST3, LADSPA and LV2 on Linux, then CLAP), and the scan's helper
    makes the same list. Each is Kalibre's own host underneath (AuHost,
    Vst3Host, LadspaHost, Lv2Host, ClapFormat). Tests add made-up ones.

    Message thread.
*/
#pragma once

#include "PluginDescription.h"
#include "DeviceInstance.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>
#include <vector>

namespace kal
{
namespace lv2 { class World; }   // Lv2Host.h

class PluginFormat
{
public:
    virtual ~PluginFormat() = default;

    // "AudioUnit", "VST3", "LADSPA", "LV2", "CLAP": what descriptions and songs say.
    virtual kf::String getName() const = 0;
    // Every plug-in file (or, for an Audio Unit, identifier) in the usual places.
    virtual std::vector<kf::String> findAll() = 0;
    // What one file holds: nothing if it holds none (or can't be read).
    virtual std::vector<kf::plugins::Description> describe (const kf::String& fileOrIdentifier) = 0;
    // Whether one known needs looking at again (its file changed), and whether it's still there.
    virtual bool needsRescanning (const kf::plugins::Description&) { return false; }
    virtual bool stillExists (const kf::plugins::Description&) = 0;
    // What to call one in messages, from its file or identifier.
    virtual kf::String nameOf (const kf::String& fileOrIdentifier);
    // One opened, ready at this rate and block size; null, with why, if it won't open.
    virtual std::unique_ptr<DeviceInstance> create (const kf::plugins::Description&, double sampleRate,
                                                               int blockSize, kf::String& error) = 0;
};

using PluginFormats = std::vector<std::unique_ptr<PluginFormat>>;

// Kalibre's own, in JUCE's default order for this system. LV2's uses the world it's
// handed (made, when it's empty, as the first one is opened).
PluginFormats makePluginFormats (std::shared_ptr<lv2::World>& lv2World);

// The one of this name, or null.
PluginFormat* findFormat (const PluginFormats&, const kf::String& name);

} // namespace kal
