/*
    AuHost - Kalibre's own Audio Unit hosting, on the Mac (decision 0192,
    layer 6; docs/framework/vst3-host.md, which covers both).

    Straight on Apple's AudioUnit calls (AudioToolbox), not through JUCE's
    hosting: the unit made from its component, its buses, parameters,
    factory presets, state, the song's position, MIDI in and out and its
    own window (its Cocoa view, an AUv3's view controller, or Apple's
    generic view), given as a juce::AudioPluginInstance as the VST3 and
    CLAP hosts are.

    Where JUCE's hosting makes a choice the plug-in can hear or keep (its
    MIDI sent as it comes, a parameter set at once, the state as the unit's
    ClassInfo in a binary property list, its MIDI out at the block's start),
    this makes the same one: a song saved with either opens with the other,
    and a plug-in sounds the same with both, bit for bit
    (Tests/App/TestOwnHosting.cpp).

    Off the Mac there are no Audio Units: create says so.
*/
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace kal::au
{
// The Audio Unit a description names ("AudioUnit:Effects/aufx,Sub ,Mkr ", or
// its .component), hosted by Kalibre's own code. Message thread.
std::unique_ptr<juce::AudioPluginInstance> create (const juce::PluginDescription&, double sampleRate, int blockSize,
                                                   juce::String& error);

// True for an instance made by create().
bool isOwn (const juce::AudioPluginInstance&);

// Whether Kalibre opens Audio Units with this, not with JUCE's hosting. Not
// yet by default (its parity list isn't all green); on with
// KALIBRE_OWN_HOSTING=au, or by a test; a helper is told Kalibre's choice.
bool chosen();
void choose (bool);

// An Audio Unit's .component made known to this program only, as if it were
// installed, without installing it (the tests' Kalibre Test Plugin). Its
// description, as JUCE's hosting would scan it, on success.
bool registerFile (const juce::File& component, juce::PluginDescription& found, juce::String& error);
} // namespace kal::au
