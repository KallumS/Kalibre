#include "Lv2Host.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "Lv2World.h"
#include "Files.h"
#include "System.h"
#include "Clock.h"

extern "C"
{
#include "lv2/core/lv2.h"
#include "serd/serd/serd.h"
}
// The LV2 standard's own descriptions of itself (its .ttl files, as JUCE's hosting
// carries them): what plug-in kinds are called, which are kinds of which.
#include <juce_audio_processors_headless/format_types/juce_LV2Resources.h>

#include <climits>
#include <cstdlib>
#include <functional>
#include <memory>
#include <set>

namespace kal::lv2
{
namespace
{

kf::String toString (const LilvNode* n) { return n != nullptr ? kf::String (lilv_node_as_string (n)) : kf::String(); }

struct Node
{
    LilvNode* node = nullptr;
    explicit Node (LilvNode* n) : node (n) {}
    Node (const Node&) = delete;
    ~Node() { if (node != nullptr) lilv_node_free (node); }
    const LilvNode* get() const { return node; }
};

// A file's path from a file: URI, as lilv reads it (JUCE's bundlePathFromUri).
kf::File fileOfUri (const char* uri)
{
    char* path = lilv_file_uri_parse (uri, nullptr);
    kf::File f (path != nullptr ? kf::String (path) : kf::String());
    lilv_free (path);
    return f;
}

kf::File expanded (kf::String path)
{
    path = path.trim().unquoted();
    if (path.startsWith ("~"))
        path = kf::File::getSpecialLocation (kf::File::userHomeDirectory).getFullPathName() + path.substring (1);
    return kf::File (path);
}

// JUCE's FileSearchPath: split at each ';', trimmed, the empty left out.
std::vector<kf::String> pathsIn (const kf::String& list)
{
    std::vector<kf::String> out;
    kf::String part;
    auto take = [&] { if (part.trim().isNotEmpty()) out.push_back (part.trim().unquoted()); part = {}; };
    for (auto c : list.characters())
    {
        if (c == ';') take();
        else part += c;
    }
    take();
    return out;
}

// LV2_PATH, then each system's usual folders not already there (JUCE's getDefaultLocationsToSearch).
std::vector<kf::String> defaultLocations()
{
    auto all = pathsIn (kf::system::environment ("LV2_PATH").replace (":", ";"));
   #if KF_MAC
    const kf::String usual = "~/Library/Audio/Plug-Ins/LV2;~/.lv2;/Library/Audio/Plug-Ins/LV2;/usr/local/lib/lv2;/usr/lib/lv2;";
   #else
    kf::String usual = "~/.lv2;/usr/local/lib/lv2;/usr/lib/lv2";
    if (sizeof (void*) == 8 && (kf::File ("/usr/lib64/lv2").exists() || kf::File ("/usr/local/lib64/lv2").exists()))
        usual = "~/.lv2;/usr/local/lib64/lv2;/usr/lib64/lv2";
   #endif
    for (auto& p : pathsIn (usual))
    {
        bool there = false;
        for (auto& q : all) there = there || expanded (q) == expanded (p);
        if (! there) all.push_back (p);
    }
    return all;
}

bool hasUriScheme (const kf::String& s)
{
    // A Windows drive letter and its colon is a scheme to serd too (JUCE's words).
    return ! kf::File::isAbsolutePath (s) && serd_uri_string_has_scheme (reinterpret_cast<const uint8_t*> (s.toRawUTF8()));
}

} // namespace

//==============================================================================
// Lilv's world (JUCE's LV2PluginFormat's Pimpl): every plug-in in the usual places loaded
// as it's made, then the standard's own descriptions, written to a folder of its own.
World::World() : world (lilv_world_new())
{
    loadAllFromPaths (defaultLocations());
    folder = kf::File::getSpecialLocation (kf::File::tempDirectory)
                 .getChildFile ("kalibre_lv2_" + kf::String ((int) kf::Time::now().toMilliseconds() & 0x7fffffff)
                                + "_" + kf::String ((int) std::rand()));
    if (folder.createDirectory().wasOk())
        for (const auto& bundle : juce::lv2::Bundle::getAllBundles())
        {
            const auto path = folder.getChildFile (kf::String (bundle.name) + ".lv2");
            if (! path.createDirectory().wasOk()) continue;
            for (const auto& resource : bundle.contents)
                path.getChildFile (resource.name).replaceWithText (resource.contents);
            Node uri (lilv_new_file_uri (world, nullptr, kf::File::addTrailingSeparator (path.getFullPathName()).toRawUTF8()));
            lilv_world_load_bundle (world, uri.get());
        }
}

World::~World()
{
    folder.deleteRecursively();
    lilv_world_free (world);
}

void World::loadAllFromPaths (const std::vector<kf::String>& paths)
{
    std::set<kf::String> found;   // sorted, as JUCE's std::set of Strings
    std::function<void (const kf::File&)> search = [&] (const kf::File& dir)
    {
        for (auto& f : dir.findChildFiles (kf::File::findFilesAndDirectories, false))
        {
            if (mightBe (f.getFullPathName())) found.insert (f.getParentDirectory().getFullPathName());
            else if (f.isDirectory()) search (f);
        }
    };
    for (auto& p : paths) search (expanded (p));
    kf::String joined;
    for (auto it = found.begin(); it != found.end(); ++it)
    {
        if (it != found.begin()) joined += LILV_PATH_SEP;
        joined += *it;
    }
    Node path (lilv_new_string (world, joined.toRawUTF8()));
    lilv_world_set_option (world, LILV_OPTION_LV2_PATH, path.get());
    lilv_world_load_all (world);
}

const LilvPlugin* World::byUri (const kf::String& s) const
{
    // A bundle's path made a URI makes sord complain on stderr (JUCE's words): only real URIs.
    if (! hasUriScheme (s)) return nullptr;
    Node uri (lilv_new_uri (world, s.toRawUTF8()));
    return uri.get() != nullptr ? lilv_plugins_get_by_uri (plugins(), uri.get()) : nullptr;
}

void World::loadBundle (const kf::File& bundle)
{
    Node uri (lilv_new_file_uri (world, nullptr, kf::File::addTrailingSeparator (bundle.getFullPathName()).toRawUTF8()));
    lilv_world_load_bundle (world, uri.get());
}

std::vector<const LilvPlugin*> World::byBundle (const kf::File& bundle) const
{
    std::vector<const LilvPlugin*> out;
    LILV_FOREACH (plugins, i, plugins())
    {
        const auto* p = lilv_plugins_get (plugins(), i);
        if (fileOfUri (lilv_node_as_uri (lilv_plugin_get_bundle_uri (p))) == bundle) out.push_back (p);
    }
    return out;
}

kf::plugins::Description World::describe (const LilvPlugin* plugin) const
{
    kf::plugins::Description d;
    if (plugin == nullptr) return d;
    const auto bundleFile = fileOfUri (lilv_node_as_uri (lilv_plugin_get_bundle_uri (plugin)));
    Node audio (lilv_new_uri (world, LV2_CORE__AudioPort)), in (lilv_new_uri (world, LV2_CORE__InputPort)),
         out (lilv_new_uri (world, LV2_CORE__OutputPort));
    LilvNode* name = lilv_plugin_get_name (plugin);
    d.name = d.descriptiveName = toString (name);
    lilv_node_free (name);
    d.lastFileModTime = bundleFile.getLastModificationTime();
    d.lastInfoUpdateTime = kf::Time::now().toMilliseconds();
    LilvNode* author = lilv_plugin_get_author_name (plugin);
    d.manufacturerName = toString (author);
    lilv_node_free (author);
    d.pluginFormatName = "LV2";
    d.numInputChannels = (int) lilv_plugin_get_num_ports_of_class (plugin, audio.get(), in.get(), nullptr);
    d.numOutputChannels = (int) lilv_plugin_get_num_ports_of_class (plugin, audio.get(), out.get(), nullptr);

    auto firstValue = [&] (const char* property)
    {
        Node predicate (lilv_new_uri (world, property));
        LilvNodes* values = lilv_plugin_get_value (plugin, predicate.get());
        kf::String v;
        LILV_FOREACH (nodes, i, values) { v = toString (lilv_nodes_get (values, i)); break; }
        lilv_nodes_free (values);
        return v;
    };
    kf::String version;
    for (auto& part : { firstValue (LV2_CORE__minorVersion), firstValue (LV2_CORE__microVersion) })
        if (part.isNotEmpty()) version += (version.isEmpty() ? "" : ".") + part;
    d.version = version;

    // An instrument when it or a kind it's a kind of is a generator (JUCE's test).
    const auto* kind = lilv_plugin_get_class (plugin);
    bool generator = false;
    Node generatorUri (lilv_new_uri (world, LV2_CORE__GeneratorPlugin));
    for (const auto* c = kind; c != nullptr;)
    {
        if (lilv_node_equals (lilv_plugin_class_get_uri (c), generatorUri.get())) generator = true;
        const auto* parent = lilv_plugin_class_get_parent_uri (c);
        c = parent != nullptr ? lilv_plugin_classes_get_by_uri (lilv_world_get_plugin_classes (world), parent) : nullptr;
    }
    d.category = kind != nullptr ? toString (lilv_plugin_class_get_label (kind)) : kf::String();
    d.isInstrument = generator;
    // Its URI is the world's only one, so a hash of it is too (JUCE's words).
    d.fileOrIdentifier = toString (lilv_plugin_get_uri (plugin));
    d.uniqueId = d.deprecatedUid = (int) ((std::uint32_t) d.fileOrIdentifier.hashCode() % (std::uint32_t) INT_MAX);
    return d;
}

std::shared_ptr<World> newWorld() { return std::make_shared<World>(); }

bool mightBe (const kf::String& id) { return hasUriScheme (id) || id.endsWith (".lv2"); }

std::vector<kf::String> findFiles (World& w)
{
    w.loadAllFromPaths (defaultLocations());
    std::vector<kf::String> out;
    LILV_FOREACH (plugins, i, w.plugins())
        out.push_back (fileOfUri (lilv_node_as_uri (lilv_plugin_get_bundle_uri (lilv_plugins_get (w.plugins(), i)))).getFullPathName());
    return out;
}

std::vector<kf::plugins::Description> describe (World& w, const kf::String& id)
{
    std::vector<const LilvPlugin*> plugins;
    if (auto* p = w.byUri (id)) plugins.push_back (p);
    if (kf::File::isAbsolutePath (id))
    {
        const kf::File bundle { id };
        w.loadBundle (bundle);
        for (auto* p : w.byBundle (bundle)) plugins.push_back (p);
    }
    std::vector<kf::plugins::Description> out;
    for (auto* p : plugins)
        if (auto d = w.describe (p); d.fileOrIdentifier.isNotEmpty()) out.push_back (d);
    return out;
}

bool needsRescanning (const kf::plugins::Description&) { return true; }

bool stillExists (World& w, const kf::plugins::Description& d) { return w.byUri (d.fileOrIdentifier) != nullptr; }
} // namespace kal::lv2
