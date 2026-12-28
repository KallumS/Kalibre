/*
    Vst3Host - Kalibre's own VST3 hosting (decision 0192, layer 6;
    docs/framework/vst3-host.md).

    Straight on the VST3 standard's interfaces (the SDK's headers, MIT
    licensed, Kalibre's copy in ThirdParty/), not through JUCE's hosting: the
    module loaded by hand on each system, the component and its controller
    made, joined and kept in step, and the plug-in given as Kalibre's own
    device (DeviceInstance), as the CLAP and AU hosts are, so the engine and
    the stand-in treat it as any other. No JUCE in it but its window's frame
    (DevicePanel, until the windows are Kalibre's own); the message thread
    held as JUCE's hosting holds it (kf::messages::MessageThreadLock).

    Where JUCE's hosting makes a choice the plug-in can hear (MIDI turned into
    events and controller changes, parameters sent at the block's start, the
    song's position, how the state is kept), this makes the same one: a song
    saved with either opens with the other, and a plug-in sounds the same
    with both, bit for bit (Tests/App/TestOwnHosting.cpp).

    Not yet: its window (layer 6, later), 64-bit processing, note expression,
    surround layouts beyond mono and stereo.
*/
#pragma once

#include "PluginDescription.h"
#include "DeviceInstance.h"

#include <optional>
#include <vector>

namespace kal::vst3
{
// The plug-in a description names (a .vst3 file, the class by its name),
// hosted by Kalibre's own code. Message thread.
std::unique_ptr<DeviceInstance> create (const kf::plugins::Description&, double sampleRate, int blockSize,
                                        kf::String& error);

// True for an instance made by create().
bool isOwn (DeviceInstance&);   // a device played by Kalibre's own hosting of this format

// Whether Kalibre opens VST3 plug-ins with this: always, unless a test asks for
// JUCE's to compare with (the test program's own, Tests/App/JucePlayed.h; nothing: back to
// Kalibre's); a helper is told the choice when it opens its plug-in.
// KALIBRE_JUCE_HOSTING is gone (0199 layer 7, piece 5c).
bool chosen();
void choose (std::optional<bool>);

// Finding them (stage 6, 0199 layer 4), as JUCE's VST3 scan finds and describes
// them, to the letter: the .vst3 files in VST3_PATH and the usual folders;
// each one's plug-ins, from its moduleinfo.json when it has one, else by
// loading it and asking (`readInfoFile` false: always by loading, for the
// tests). A plug-in's identifiers, names, kind and channels as JUCE's are,
// so the list and songs know it either way. Message thread.
std::vector<kf::String> findFiles();
bool mightBe (const kf::String& fileOrIdentifier);
std::vector<kf::plugins::Description> describe (const kf::String& file, bool readInfoFile = true);
// From its moduleinfo.json alone: empty if it has none (nothing is loaded).
std::vector<kf::plugins::Description> describeFromInfoFile (const kf::String& file);
bool needsRescanning (const kf::plugins::Description&);   // its file changed since
bool stillExists (const kf::plugins::Description&);

// As other programs know a VST3 (0225, a DAWproject's): its class id, 32 letters and digits,
// from its moduleinfo.json or else its file, loaded and asked (none if it can't be); and its
// settings as the standard's preset file (.vstpreset), from the state songs keep and back.
kf::String classId (const kf::plugins::Description&);
// The number the plug-in list knows it by (its uniqueId), from its class id; 0 when that isn't one (0241).
int uidOf (const kf::String& classId);
std::string presetFromState (const std::string& state, const kf::String& classId);
std::string stateFromPreset (const std::string& preset);

// As the program ends, once every plug-in's gone: each file loaded told so (the
// standard's bundleExit, ExitDll, ModuleExit), as it was told it was loaded. Never told,
// Kontakt 8 cleaned up after everything else had, and crashed Kalibre as it quit (UAT 22
// December). The files stay loaded (0199); one asked for again starts again. Nothing is
// done while a plug-in of any of them is still open (false). Message thread.
bool endFiles();
} // namespace kal::vst3
