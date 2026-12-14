/*
    Lv2Host - Kalibre's own LV2 hosting (stage 6, decision 0199 layer 4;
    docs/framework/lv2-host.md), Linux's open plug-in standard.
    Straight on lilv, LV2's own library for reading what a plug-in says of
    itself (ISC licensed, the copy that comes with JUCE), not through JUCE's
    hosting. Every choice JUCE's LV2 hosting makes, this makes the same, so a
    song saved with either opens with the other (Tests/App/TestOwnLv2.cpp).
    Built on the Mac and Linux (the tests hold it against JUCE's on both);
    Kalibre lists LV2 plug-ins on Linux only, as before.
    So far: finding them and how the list knows them. Next: opening and
    playing them (sound, MIDI, knobs, state), then their windows.
*/
#pragma once
#include "PluginDescription.h"
#include <optional>
#include <vector>

namespace kal::lv2
{
// Whether Kalibre finds LV2 plug-ins with this, not JUCE's scan (by default; JUCE's
// with KALIBRE_JUCE_SCAN=on, which the plug-in manager reads).
//
// Finding them, as JUCE's: the folders holding bundles (".lv2") in LV2_PATH and the
// usual folders, searched all the way down, loaded; then every plug-in known, its
// bundle's folder (a bundle with two plug-ins is there twice). Message thread.
std::vector<kf::String> findFiles();
// A URI (a plug-in's own name for itself) or a bundle.
bool mightBe (const kf::String& fileOrIdentifier);
// The plug-in a URI names, or every one in a bundle: how the list knows it.
std::vector<kf::plugins::Description> describe (const kf::String& fileOrIdentifier);
bool needsRescanning (const kf::plugins::Description&);   // always, as JUCE's
bool stillExists (const kf::plugins::Description&);       // its URI still known
} // namespace kal::lv2
