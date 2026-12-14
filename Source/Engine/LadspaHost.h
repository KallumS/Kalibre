/*
    LadspaHost - Kalibre's own LADSPA hosting (stage 6, decision 0199 layer 4;
    docs/framework/ladspa-host.md), Linux's simplest plug-ins.
    Straight on the standard's interface (LadspaAbi.h), not through JUCE's
    hosting: the library loaded by hand (kept open while any of its plug-ins
    is), each of its plug-ins described, opened and played as a plug-in of
    Kalibre's own (kf::plugins::Plugin), held for JUCE's graph as the CLAP
    host's are (OwnProcessor).
    Every choice JUCE's LADSPA hosting makes, this makes the same: how it's
    found and named in the list (a library's plug-ins numbered by their place
    in it), its parameters (each control port, by its port number, the
    standard's hints read as JUCE reads them), its channels (each audio port),
    its state (each parameter's 0..1, as floats), how it plays (in place, or
    through run_adding), and what JUCE's leaves as it is: the plug-in started
    at 44.1 kHz whatever the song's rate, and the list's channels for all of
    a library's plug-ins its first's. A song saved with either opens with the
    other, and sounds the same, bit for bit (Tests/App/TestOwnLadspa.cpp).
    Built on the Mac and Linux (the tests run it on both); Kalibre lists
    LADSPA plug-ins on Linux only, as JUCE's.
    No JUCE but the holder.
*/
#pragma once
#include "PluginDescription.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <optional>
#include <vector>

namespace kal::ladspa
{
// Whether Kalibre hosts and finds LADSPA plug-ins with this, not with JUCE's: by
// default; JUCE's with KALIBRE_JUCE_HOSTING=on (or naming it: ladspa). A test chooses.
bool chosen();
void choose (std::optional<bool>);

// The plug-in a description names (its library, its place in it), opened as JUCE's
// LADSPA hosting opens it. Message thread.
std::unique_ptr<juce::AudioPluginInstance> create (const kf::plugins::Description&, double sampleRate, int blockSize,
                                                   kf::String& error);
// True for an instance made by create().
bool isOwn (const juce::AudioPluginInstance&);

// Finding them, as JUCE's: the .so files in LADSPA_PATH, ~/.ladspa,
// /usr/local/lib/ladspa and /usr/lib/ladspa, each library's plug-ins described.
std::vector<kf::String> findFiles();
bool mightBe (const kf::String& file);
std::vector<kf::plugins::Description> describe (const kf::String& file);
bool needsRescanning (const kf::plugins::Description&);
bool stillExists (const kf::plugins::Description&);
} // namespace kal::ladspa
