/*
    AuHost - Kalibre's own Audio Unit hosting, on the Mac (decision 0192,
    layer 6; docs/framework/vst3-host.md, which covers both).

    Straight on Apple's AudioUnit calls (AudioToolbox), not through JUCE's
    hosting: the unit made from its component, its buses, parameters,
    factory presets, state, the song's position, MIDI in and out and its
    own window (its Cocoa view, an AUv3's view controller, or Apple's
    generic view), given as Kalibre's own device (DeviceInstance) as the
    VST3 and CLAP hosts are, and described in Kalibre's own words and
    description (no JUCE in it, 0199 layer 7, piece 5c).

    Where JUCE's hosting makes a choice the plug-in can hear or keep (its
    MIDI sent as it comes, a parameter set at once, the state as the unit's
    ClassInfo in a binary property list, its MIDI out at the block's start),
    this makes the same one: a song saved with either opens with the other,
    and a plug-in sounds the same with both, bit for bit
    (Tests/App/TestOwnHosting.cpp).

    Off the Mac there are no Audio Units: create says so.
*/
#pragma once

#include "PluginDescription.h"
#include "DeviceInstance.h"
#include "Files.h"

#include <optional>
#include <vector>

namespace kal::au
{
// The Audio Unit a description names ("AudioUnit:Effects/aufx,Sub ,Mkr ", or
// its .component), hosted by Kalibre's own code. Message thread.
std::unique_ptr<DeviceInstance> create (const kf::plugins::Description&, double sampleRate, int blockSize,
                                        kf::String& error);

// True for an instance made by create().
bool isOwn (DeviceInstance&);   // a device played by Kalibre's own hosting of this format

// Whether Kalibre opens Audio Units with this: always, unless a test asks for
// JUCE's to compare with (as vst3::chosen); a helper is told the choice.
bool chosen();
void choose (std::optional<bool>);

// An Audio Unit's .component made known to this program only, as if it were
// installed, without installing it (the tests' Kalibre Test Plugin). Its
// description, as JUCE's hosting would scan it, on success.
bool registerFile (const kf::File& component, kf::plugins::Description& found, kf::String& error);

// Finding them (stage 6, 0199 layer 4), as JUCE's scan does: every Audio Unit
// the Mac knows of, by identifier ("AudioUnit:Synths/aumu,Abcd,Mkr "), AUv3s
// only when `withAUv3`; each described by opening it, as JUCE's is (an AUv3
// not on the message thread, as JUCE's won't). Off the Mac: none. Message thread.
std::vector<kf::String> findIdentifiers (bool withAUv3);
bool mightBe (const kf::String& fileOrIdentifier);
kf::String nameOf (const kf::String& fileOrIdentifier);
std::vector<kf::plugins::Description> describe (const kf::String& fileOrIdentifier);
bool needsRescanning (const kf::plugins::Description&);   // its version changed, or it's gone
bool stillExists (const kf::plugins::Description&);
} // namespace kal::au
