/*
    Lv2World - the one lilv world Kalibre's own LV2 hosting reads everything
    from (Lv2Host.cpp makes it, as JUCE's LV2 format makes its own), shared
    by the scan (Lv2Host.cpp) and the plug-ins it opens (Lv2Instance.cpp).
    Inside the engine only: lilv's own types, for the two files that use them.
    Message thread.
*/
#pragma once
#include "PluginDescription.h"

#include <juce_core/juce_core.h>   // the system's macros, for LV2's config (juce_lv2_config.h)
#include "juce_lv2_config.h"
extern "C"
{
#include "lilv/lilv/lilv.h"
}

namespace kal::lv2::world
{
// The world itself: every plug-in in the usual places, and the standard's own descriptions.
LilvWorld* get();
// The plug-in a URI names, if the world knows it (a bundle's path names none, as JUCE's).
const LilvPlugin* byUri (const kf::String& uri);
// How the list knows it, as JUCE's getDescription says it (its time of reading now).
kf::plugins::Description describe (const LilvPlugin*);
} // namespace kal::lv2::world
