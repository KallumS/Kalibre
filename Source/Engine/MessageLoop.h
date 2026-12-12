// kf's messages and timers on JUCE's message loop (decision 0194, layer 4 of stage 3):
// until Kalibre has a window of its own, JUCE's loop is the message loop, and this
// hands it to kf (Source/Framework/Messages.h), so the framework needs no JUCE.
// Call once JUCE has started (each program's main, and the app's initialise).
#pragma once

namespace kal
{
void useJuceMessageLoop();
}
