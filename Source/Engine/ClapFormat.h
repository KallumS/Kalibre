/*
    ClapFormat - CLAP plug-ins, hosted by Kalibre itself (decision 0021; a
    format of Kalibre's own, PluginFormats.h, since 0199 layer 7, piece 5c).

    The engine, the device rack and the scanner treat it as every other
    format. It speaks CLAP's C API directly (the SDK
    is headers only, MIT licensed).

    Supported: audio in and out (the main stereo ports), notes and MIDI in
    and out, parameters (shown, automated, modulated), state, latency (so
    plug-in delay compensation includes CLAP), transport, the plug-in's own
    window embedded in the lower zone (Cocoa on the Mac, X11 on Linux) with
    resizing and scaling, and timers. Not yet: note expressions, voice info,
    surround layouts.

    A plug-in's id (com.maker.thing) is kept by hashing it into the
    description's uniqueId; the file holds the bundle.
*/

#pragma once


#include "PluginDescription.h"
#include "DeviceInstance.h"

#include <memory>
#include <vector>

namespace kal::clap
{

// Kalibre's own (0199 layer 7, piece 5c), as the plug-in manager asks every format:
// the .clap files in the usual places and CLAP_PATH (a folder walked as JUCE's
// RangedDirectoryIterator walks it), each one's plug-ins, whether one's still there,
// and one opened. The same answers the JUCE format below gave.
std::vector<kf::String> findFiles();
bool mightBe (const kf::String& file);
std::vector<kf::plugins::Description> describe (const kf::String& file);
bool stillExists (const kf::plugins::Description&);
std::unique_ptr<DeviceInstance> create (const kf::plugins::Description&, double sampleRate, int blockSize,
                                                   kf::String& error);

// The number a CLAP plug-in is known by in the plug-in list and songs (its uniqueId),
// from its id: as JUCE's String hashed it, so the lists and songs made before still
// find it (0199 layer 7, piece 5c).
int idNumber (const char* clapId);
// That id itself, from its file (0225, a DAWproject's); empty if it can't be asked.
kf::String idOf (const kf::plugins::Description&);


} // namespace kal::clap
