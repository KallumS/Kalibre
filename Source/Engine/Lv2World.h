/*
    Lv2World - a lilv world Kalibre's own LV2 hosting reads everything from,
    as JUCE's LV2 format has its own (Lv2Host.cpp makes it): one for each
    plug-in manager (PluginManager holds it from when it's made, as its
    format manager holds JUCE's LV2 format) and one for the scan's helper,
    made with LV2_PATH and the usual folders as they are then; shared by the
    plug-ins opened from it (Lv2Instance.cpp), which keep it while they're
    open, as JUCE's instances keep theirs.
    Inside the engine only: lilv's own types, for the two files that use them.
    Message thread.
*/
#pragma once
#include "PluginDescription.h"
#include "Files.h"

#include <juce_core/juce_core.h>   // the system's macros, for LV2's config (juce_lv2_config.h)
#include "juce_lv2_config.h"
extern "C"
{
#include "lilv/lilv/lilv.h"
}

#include <vector>

namespace kal::lv2
{
// Lilv's world of everything LV2 it has read (JUCE's LV2PluginFormat's Pimpl): every
// plug-in in the usual places loaded when it's made, then the standard's own descriptions.
class World
{
public:
    World();
    ~World();

    LilvWorld* get() const { return world; }
    const LilvPlugins* plugins() const { return lilv_world_get_all_plugins (world); }

    // The folders holding bundles, found all the way down, given to lilv to load.
    void loadAllFromPaths (const std::vector<kf::String>& paths);
    // The plug-in a URI names, if the world knows it (a bundle's path names none, as JUCE's).
    const LilvPlugin* byUri (const kf::String& uri) const;
    void loadBundle (const kf::File& bundle);
    std::vector<const LilvPlugin*> byBundle (const kf::File& bundle) const;
    // How the list knows it, as JUCE's getDescription says it (its time of reading now).
    kf::plugins::Description describe (const LilvPlugin*) const;

private:
    LilvWorld* world = nullptr;
    kf::File folder;
    World (const World&) = delete;
    World& operator= (const World&) = delete;
};
} // namespace kal::lv2
