/*
    Lv2Host - Kalibre's own LV2 hosting (stage 6, decision 0199 layer 4;
    docs/framework/lv2-host.md), Linux's open plug-in standard, on lilv,
    LV2's own library for reading what a plug-in says of itself (ISC
    licensed, ThirdParty/lv2). Songs saved before open with it as they
    did (Tests/App/TestOwnLv2.cpp).
    Built on the Mac and Linux (the tests run it on both); Kalibre lists
    LV2 plug-ins on Linux only.
    Finding them and how the list knows them (Lv2Host.cpp); opening and
    playing them: sound, MIDI, knobs, programs, state, and their windows
    (Lv2Instance.cpp, with Lv2Ui.h for what the system's views need).
*/
#pragma once
#include "PluginDescription.h"
#include "DeviceInstance.h"
#include <memory>
#include <optional>
#include <vector>

namespace kal::lv2
{
// Lilv's world (Lv2World.h): everything LV2 it has read. One for each plug-in manager,
// read once, as it's made: LV2_PATH and the usual folders as they are then, so a manager
// made after LV2_PATH changes finds what's there now, and none knows what another loaded.
// The plug-ins opened from it keep it.
class World;
std::shared_ptr<World> newWorld();

// Finding them: the folders holding bundles (".lv2") in LV2_PATH and the
// usual folders, searched all the way down, loaded; then every plug-in known, its
// bundle's folder (a bundle with two plug-ins is there twice). Message thread.
std::vector<kf::String> findFiles (World&);
// A URI (a plug-in's own name for itself) or a bundle.
bool mightBe (const kf::String& fileOrIdentifier);
// The plug-in a URI names, or every one in a bundle (loaded into the world): how the list knows it.
std::vector<kf::plugins::Description> describe (World&, const kf::String& fileOrIdentifier);
bool needsRescanning (const kf::plugins::Description&);   // always
bool stillExists (World&, const kf::plugins::Description&);   // its URI known to the world

// Whether Kalibre hosts LV2 plug-ins with this: always, unless a test says
// otherwise (as vst3::chosen).
bool chosen();
void choose (std::optional<bool>);

// The plug-in a description's URI names in the world, opened and set up (the error, if it
// can't be, in the words Kalibre has always given); it keeps the world. Message thread.
std::unique_ptr<DeviceInstance> create (std::shared_ptr<World>, const kf::plugins::Description&, double sampleRate,
                                                   int blockSize, kf::String& error);
// True for an instance made by create().
bool isOwn (DeviceInstance&);   // a device played by Kalibre's own hosting of this format
} // namespace kal::lv2
