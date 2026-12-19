// The tests' JUCE images through the plug-in pictures, which are Kalibre's own since
// 0199 layer 7, piece 6, step 7 (an API move): what the tests make or compare as JUCE's
// images, passed as Kalibre's own pictures, and the pictures taken read as JUCE's images.
#pragma once
#include "DrawJuce.h"
#include "PluginPictures.h"
#include "PluginPicturesJuce.h"   // a JUCE component's picture (an API move)

namespace kal::pictures
{
inline bool looksBlank (const juce::Image& i) { return looksBlank (kfImageOf (i)); }
inline bool keep (const juce::Image& i, const kf::plugins::Description& d) { return keep (kfImageOf (i), d); }
} // namespace kal::pictures
