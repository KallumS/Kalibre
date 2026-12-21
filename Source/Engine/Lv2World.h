/*
    Lv2World - the lilv world Kalibre's own LV2 hosting reads everything
    from (Lv2Host.cpp makes it). There's one for each plug-in manager
    (PluginManager holds it from when it's made) and one for the scan's
    helper, made with LV2_PATH and the usual folders as they are then. The
    plug-ins opened from it (Lv2Instance.cpp) share it, and keep it while
    they're open.
    Inside the engine only: lilv's own types, for the two files that use them.
    Message thread.
*/
#pragma once
#include "PluginDescription.h"
#include "Files.h"

#include "lv2_settings.h"   // how LV2's libraries are built (ThirdParty/lv2, 0199 layer 7)
extern "C"
{
#include "lilv/lilv/lilv.h"
}

#include <vector>

namespace kal::lv2
{
// Lilv's world of everything LV2 it has read: every plug-in in the usual places loaded
// when it's made, then the standard's own descriptions.
class World
{
public:
    World();
    ~World();

    LilvWorld* get() const { return world; }
    const LilvPlugins* plugins() const { return lilv_world_get_all_plugins (world); }

    // The folders holding bundles, found all the way down, given to lilv to load.
    void loadAllFromPaths (const std::vector<kf::String>& paths);
    // The plug-in a URI names, if the world knows it (a bundle's path names none).
    const LilvPlugin* byUri (const kf::String& uri) const;
    void loadBundle (const kf::File& bundle);
    std::vector<const LilvPlugin*> byBundle (const kf::File& bundle) const;
    // How the list knows it (its time of reading now).
    kf::plugins::Description describe (const LilvPlugin*) const;

private:
    LilvWorld* world = nullptr;
    kf::File standards;   // the standard's own descriptions, written out
    World (const World&) = delete;
    World& operator= (const World&) = delete;
};
} // namespace kal::lv2
