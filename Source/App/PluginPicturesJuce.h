// The plug-in pictures' JUCE half (0199 layer 7, piece 6, step 11): a picture of
// what's on the screen where a JUCE component is, for the tests and the tools,
// whose views JUCE still carries until piece 8. Kalibre's own: PluginPictures.h.
#pragma once

#include "PluginPictures.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace kal::pictures
{
// What's on the screen where `c` is: a plug-in's window and every native view
// in it. Falls back to drawing `c` itself when the screen can't be read.
kf::draw::Image grab (juce::Component& c);
// The system's own reading of the screen: a null Image when it can't.
kf::draw::Image grabNative (juce::Component& c);
} // namespace kal::pictures
