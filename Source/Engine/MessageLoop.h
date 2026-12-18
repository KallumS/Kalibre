// kf's messages and timers on JUCE's message loop (decision 0194, layer 4 of stage 3):
// until Kalibre has a window of its own, JUCE's loop is the message loop, and this
// hands it to kf (Source/Framework/Messages.h), so the framework needs no JUCE.
// Call once JUCE has started (each program's main, and the app's initialise).
#pragma once
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)

#include <functional>

namespace kal
{
void useJuceMessageLoop();

#if KF_LINUX || KF_BSD
// A file (a plug-in's window's, a VST3's IRunLoop) watched on the message thread: `ready`
// called there when it can be read. JUCE's loop's until 0199 layer 7, piece 7.
void watchFile (int descriptor, std::function<void (int)> ready);
void unwatchFile (int descriptor);
#endif
}
