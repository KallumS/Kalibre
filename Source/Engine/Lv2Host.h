/*
    Lv2Host - Kalibre's own LV2 hosting (stage 6, decision 0199 layer 4;
    docs/framework/lv2-host.md), Linux's open plug-in standard.
    Straight on lilv, LV2's own library for reading what a plug-in says of
    itself (ISC licensed, the copy that comes with JUCE), not through JUCE's
    hosting. Every choice JUCE's LV2 hosting makes, this makes the same, so a
    song saved with either opens with the other (Tests/App/TestOwnLv2.cpp).
    Built on the Mac and Linux (the tests hold it against JUCE's on both);
    Kalibre lists LV2 plug-ins on Linux only, as before.
    Finding them and how the list knows them (Lv2Host.cpp); opening and
    playing them: sound, MIDI, knobs, programs, state, and their windows
    (Lv2Instance.cpp, with Lv2Ui.h for what the system's views need).
*/
#pragma once
#include "PluginDescription.h"
#include "DeviceInstance.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <memory>
#include <optional>
#include <vector>

namespace kal::lv2
{
// Lilv's world (Lv2World.h): everything LV2 it has read. One for each plug-in manager, as
// JUCE's LV2 format reads its own once, as it's made: LV2_PATH and the usual folders as
// they are then, so a manager made after LV2_PATH changes finds what's there now, and none
// knows what another loaded. The plug-ins opened from it keep it.
class World;
std::shared_ptr<World> newWorld();

// Kalibre finds LV2 plug-ins with this (JUCE's scan gone, 0199 layer 7, piece 5c).
//
// Finding them, as JUCE's: the folders holding bundles (".lv2") in LV2_PATH and the
// usual folders, searched all the way down, loaded; then every plug-in known, its
// bundle's folder (a bundle with two plug-ins is there twice). Message thread.
std::vector<kf::String> findFiles (World&);
// A URI (a plug-in's own name for itself) or a bundle.
bool mightBe (const kf::String& fileOrIdentifier);
// The plug-in a URI names, or every one in a bundle (loaded into the world): how the list knows it.
std::vector<kf::plugins::Description> describe (World&, const kf::String& fileOrIdentifier);
bool needsRescanning (const kf::plugins::Description&);   // always, as JUCE's
bool stillExists (World&, const kf::plugins::Description&);   // its URI known to the world

// Whether Kalibre hosts LV2 plug-ins with this: always, unless a test asks for
// JUCE's to compare with (as vst3::chosen).
bool chosen();
void choose (std::optional<bool>);

// The plug-in a description's URI names in the world, opened as JUCE's LV2 hosting opens it
// (the error, if it can't be, in JUCE's words); it keeps the world. Message thread.
std::unique_ptr<DeviceInstance> create (std::shared_ptr<World>, const kf::plugins::Description&, double sampleRate,
                                                   int blockSize, kf::String& error);
// True for an instance made by create().
bool isOwn (const juce::AudioPluginInstance&);
bool isOwn (DeviceInstance&);   // a device played by Kalibre's own hosting of this format
} // namespace kal::lv2
